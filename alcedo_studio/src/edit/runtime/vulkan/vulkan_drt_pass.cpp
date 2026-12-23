//  Copyright 2026 Yurun Zi
//  SPDX-License-Identifier: Apache-2.0

#ifdef HAVE_VULKAN

#include "edit/runtime/vulkan/vulkan_drt_pass.hpp"

#include <array>
#ifdef ALCEDO_ENABLE_SPECTRAL_DRT
#include "engine_bridge.hpp"
#include <cstdlib>
#endif
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>

#include "edit/graph/drt_node_model.hpp"
#include "edit/operators/models/i_operator_model.hpp"
#include "edit/runtime/adjustment_runtime.hpp"
#include "edit/runtime/drt/drt_output_resolver.hpp"
#include "edit/runtime/drt_post_executor.hpp"
#include "edit/runtime/drt_post_film_grain.hpp"
#include "edit/runtime/film_grain_plan.hpp"
#include "edit/runtime/parameter_arena.hpp"
#include "edit/runtime/parameter_binding.hpp"
#include "edit/runtime/texture_format.hpp"
#include "edit/runtime/vulkan/vulkan_drt_params.hpp"
#include "edit/runtime/vulkan/vulkan_film_grain_pass.hpp"
#include "edit/runtime/vulkan/vulkan_film_print_pass.hpp"
#include "edit/runtime/vulkan/vulkan_kernel_dispatch.hpp"
#include "edit/runtime/vulkan/vulkan_neighbor_dispatch.hpp"
#include "edit/runtime/vulkan/vulkan_parameter_address.hpp"
#include "edit/runtime/vulkan/vulkan_scene_view.hpp"
#include "vulkan/vulkan_drt_kernels.hpp"

namespace alcedo {
namespace {

namespace kernels                     = vulkan::drt_kernels;

constexpr const char*   kErrorPrefix  = "ExecuteVulkanDrt";
constexpr std::uint32_t kDrtDirtyBits = static_cast<std::uint32_t>(DrtDirty::All);

[[noreturn]] void       Fail(const std::string& message) {
  throw std::runtime_error(std::string(kErrorPrefix) + ": " + message);
}

auto DisplayParamsKey(const NodeId& drt_id) -> ParameterSlotKey {
  return ParameterSlotKey{drt_id, AdjustmentInstanceId{"drt.output"}};
}

/**
 * The display transform of @p scene into @p display: `drt_display_scene_rgba32f` with the
 * parameter slot of the DRT. Each side is an RGBA32F image or a scene-work buffer.
 */
void DispatchDisplay(VulkanRenderDevice& device, const FrameSceneBinding& scene,
                     const FrameSceneBinding& display, const NodeId& drt_id, std::uint32_t width,
                     std::uint32_t height) {
  static const auto kKernel     = kernels::DisplaySceneDescriptor();
  auto&             backend     = device.Workspace().Device();
  const auto        source      = VulkanBindScene(device, scene);
  const auto        destination = VulkanBindScene(device, display);
  if (source.width != width || source.height != height || destination.width != width ||
      destination.height != height) {
    Fail("the display transform images differ in size");
  }
  kernels::DisplayPushConstants push;
  push.source      = source.buffer;
  push.destination = destination.buffer;
  push.parameters  = ParameterSlotAddress(device.Workspace().Parameters(), DisplayParamsKey(drt_id),
                                          sizeof(VulkanDrtParamBlock), kErrorPrefix);
  push.width       = width;
  push.height      = height;
  const std::array<VulkanImageBinding, 2> images = {
      VulkanImageBinding{kernels::kSourceBinding, VulkanSceneImageBinding(backend, source)},
      VulkanImageBinding{kernels::kDestinationBinding,
                         VulkanSceneImageBinding(backend, destination)}};
  RecordKernelDispatch(backend, device.CommandContext(), kKernel, images, PushConstantBytes(push),
                       WorkgroupsCovering(width, height, kernels::kGroupSize, kernels::kGroupSize));
}

/// The Vulkan operations of `DrtPostExecutor`: the form of `OpenClDrtOps`. The neighborhood
/// operations (Clarity, Sharpen, Halation) come from `VulkanNeighborOps` (phase VK9).
struct VulkanDrtOps : VulkanNeighborOps {
  using Texture                                     = VulkanBackend::Texture2D;

  static constexpr const char* kErrorPrefix         = "ExecuteVulkanDrt";
  /// The film print of a print and a light table (phase VK13), Negative Scan and the grain of the
  /// negative (phase VK14).
  static constexpr bool        kImplementsFilmPrint = true;
  /// ALDRT has a Vulkan implementation only (aldrt_display_transform_plan.md, phase AL1).
  static constexpr bool        kImplementsAldrt     = true;
  static constexpr const char* kBackendName         = "Vulkan";

  /// The DRT/Post Film Grain of ACES 2.0 and ALDRT (phase VK14).
  static void DispatchFilmGrain(VulkanRenderDevice& device, const FrameSceneBinding& src,
                                const FrameSceneBinding& dst, const FilmGrainPlan& grain,
                                FilmGrainDisplayEncoding      encoding,
                                const ResolvedRenderGeometry& geometry, std::uint32_t width,
                                std::uint32_t height) {
    RecordVulkanFilmGrainPost(device, grain, geometry, encoding, VulkanBindScene(device, src),
                              VulkanBindScene(device, dst), width, height);
  }

  /// The neighborhood parameters travel in the node value buffer of each command
  /// (`VulkanNeighborOps::DispatchHorizontal`), not in an arena slot.
  static void RefreshNeighborhoodAdjustment(VulkanRenderDevice&, const IOperatorModel&,
                                            const ParameterSlotKey&, AdjustmentBehavior) {}

  static void PrepareNeighborCommands(VulkanRenderDevice&, const NodeId&,
                                      std::span<const std::uint32_t>) {}

  static auto NeighborLut(VulkanRenderDevice& device) -> LutBinding {
    return device.Workspace().Device().DummyLut();
  }

  static auto BindingWidth(VulkanRenderDevice& device, const FrameSceneBinding& binding)
      -> std::uint32_t {
    return VulkanBindScene(device, binding).width;
  }

  static auto BindingHeight(VulkanRenderDevice& device, const FrameSceneBinding& binding)
      -> std::uint32_t {
    return VulkanBindScene(device, binding).height;
  }

  static void AcquireDisplayOutput(VulkanRenderDevice& device, const GraphValueId& id,
                                   std::uint32_t width, std::uint32_t height) {
    (void)device.Workspace().AcquireImageForWrite(id, {width, height, TextureFormat::Rgba32f});
  }

  /**
   * Pack the display transform when the slot is missing, the DRT revision changed, or this frame
   * overrides the output color. An override is recorded without a revision, so the next plain
   * frame packs again.
   */
  static void BindDisplayParams(VulkanRenderDevice& device, const ExecutionPlan& plan,
                                const DrtNodeModel& drt) {
    auto&      arena      = device.Workspace().Parameters();
    const auto key        = DisplayParamsKey(drt.Id());
    const bool overridden = plan.output_color_override.has_value();
    const auto revision   = drt.Params().Revision();
    if (!overridden && arena.Contains(key) && arena.AppliedRevision(key) == revision) {
      return;
    }
    const auto block = PackVulkanDrtParams(
        DrtOutputResolver::ResolveNode(drt, plan.output_color_override, kErrorPrefix));
    arena.BindOrWritePackedSlot(key, DirtyFieldMask{kDrtDirtyBits}, block,
                                overridden ? kNoParameterRevision : revision);
  }

  static void DispatchDisplayTransform(VulkanRenderDevice& device, const FrameSceneBinding& scene,
                                       const FrameSceneBinding& display, const NodeId& drt_id,
                                       std::uint32_t width, std::uint32_t height) {
    DispatchDisplay(device, scene, display, drt_id, width, height);
  }

  static void DispatchFilmPrint(VulkanRenderDevice& device, const ExecutionPlan& plan,
                                const DrtNodeModel& drt, std::optional<FilmRawWhite> raw_white,
                                const FrameSceneBinding& scene, const FrameSceneBinding& display,
                                std::uint32_t width, std::uint32_t height, float grain_strength) {
    RecordVulkanFilmPrint(device, plan, drt, raw_white, scene, display, width, height,
                          grain_strength);
  }

#ifdef ALCEDO_ENABLE_SPECTRAL_DRT
  static void DispatchSpectral(VulkanRenderDevice& device, const ExecutionPlan& plan,
                               const DrtNodeModel& drt, const FrameSceneBinding& scene,
                               const FrameSceneBinding& display, std::uint32_t width,
                               std::uint32_t height) {
    using namespace spectral;
    const auto payload = drt.Params().Params();
    const auto curve = DrtOutputResolver::ResolveNodeEotf(drt, plan.output_color_override, kErrorPrefix);
    const auto space = plan.output_color_override
        ? plan.output_color_override->encoding_space : ColorUtils::ColorSpace::REC709;
    if (space != ColorUtils::ColorSpace::REC709 ||
        (!plan.output_color_override && payload.encoding_space != DrtColorSpace::Rec709))
      Fail("spectral output requires Rec.709");
    OutputCurve encoding;
    if (curve == ColorUtils::EOTF::GAMMA_2_2) encoding = OutputCurve::Gamma22;
    else if (curve == ColorUtils::EOTF::SRGB_PIECEWISE) encoding = OutputCurve::Srgb;
    else Fail("spectral output requires sRGB or gamma 2.2");
    const char* resources = std::getenv("ALCEDO_SPECTRAL_RESOURCES");
    if (!resources || !*resources) Fail("ALCEDO_SPECTRAL_RESOURCES is not set");
    const auto source = VulkanBindScene(device, scene);
    const uint64_t count = uint64_t(width)*height;
    if (!width || !height || count > std::numeric_limits<size_t>::max()/(4*sizeof(float)))
      Fail("invalid spectral image dimensions");
    std::vector<float> input(size_t(count)*4);
    auto& workspace = device.Workspace();
    auto& backend = workspace.Device();
    auto& context = device.CommandContext();
    auto bytes = std::as_writable_bytes(std::span(input));
    if (scene.IsWorkImage()) {
      backend.DownloadBufferRange(workspace.SceneWork().Member(scene.member).Storage(), 0, bytes, context);
    } else {
      backend.DownloadTexture2D(*source.image, bytes, context);
    }
    Frame output;
    {
      // Per-render ownership: no retained second Vulkan device between requests.
      Engine engine(resources);
      output = engine.render(input, width, height,
          Params{payload.spectral.film, payload.spectral.paper,
                 payload.spectral.film_ev, payload.spectral.print_ev});
    }
    std::vector<float>().swap(input);
    for (size_t i=0; i<output.rgba.size(); i+=4)
      for (size_t k=0; k<3; ++k) output.rgba[i+k]=encode_display(output.rgba[i+k],encoding);
    auto& lease = workspace.AcquireImageForWrite(display.graph_id, {width,height,TextureFormat::Rgba32f});
    backend.UploadTexture2D(lease.Texture(), std::as_bytes(std::span(output.rgba)), context);
  }
#endif

  static void CheckAfterEncode(VulkanRenderDevice&) {}
};

}  // namespace

auto ExecuteVulkanDrt(VulkanRenderDevice& device, const ExecutionPlan& plan,
                      const PipelineDocument& document, const FrameSceneBinding& scene)
    -> VulkanDrtResult {
  if (!device.Workspace().IsRendering()) {
    Fail("BeginRender has not been called");
  }
  const auto* drt = document.Drt();
  if (drt == nullptr) {
    Fail("missing DRT endpoint");
  }
  const auto executed = DrtPostExecutor<VulkanDrtOps>::Execute(device, plan, document, scene);
  return {executed.output, executed.display_post, executed.post_neighborhood_count, executed.trace};
}

}  // namespace alcedo

#endif  // HAVE_VULKAN
