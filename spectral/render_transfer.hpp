// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "engine_bridge.hpp"
#include <cstddef>
namespace alcedo::spectral {
// Backend contract matches VulkanBackend packed RGBA32F transfers.
// DownloadTexture2D waits for the recorded GPU work before returning.
// Caller owns both textures and the command context, and submits subsequent work.
template<class Backend, class Texture, class Context>
void render_transfer(Backend& backend, const Texture& source, Texture& destination,
                     Context& context, Engine& engine, const Params& params,
                     OutputCurve curve, uint32_t width, uint32_t height) {
    const uint64_t n=uint64_t(width)*height;
    if (!width || !height || n>std::numeric_limits<size_t>::max()/ (4*sizeof(float)))
        throw std::invalid_argument("invalid transfer dimensions");
    std::vector<float> input(size_t(n)*4);
    backend.DownloadTexture2D(source,std::as_writable_bytes(std::span(input)),context);
    auto output=engine.render(input,width,height,params);
    std::vector<float>().swap(input);
    for(size_t i=0;i<output.rgba.size();i+=4)
        for(size_t k=0;k<3;++k) output.rgba[i+k]=encode_display(output.rgba[i+k],curve);
    backend.UploadTexture2D(destination,std::as_bytes(std::span(output.rgba)),context);
    engine.trim_idle();
}
}
