# Compatibility edits for the pinned SpektraLab checkout.
import pathlib
import subprocess
import sys

root = pathlib.Path(sys.argv[1])
pin = "e1da1b17bffc7e6a07354f354154364a0d6b5470"
assert subprocess.check_output(["git", "-C", str(root), "rev-parse", "HEAD"], text=True).strip() == pin
p = root / "engine/src/pipeline/pipeline.cpp"
s = p.read_text(encoding="utf-8")
assert s.count("#include <chrono>") == 1
p.write_text(s.replace("#include <chrono>", "#include <algorithm>\n#include <chrono>"), encoding="utf-8")
# Declare local size before helpers reference gl_WorkGroupSize.
expected = {
    "spk_lens_cctf_encode.comp",
    "spk_lens_down2.comp",
    "spk_lens_gauss_1d.comp",
    "spk_lens_line.comp",
    "spk_lens_loca_mix.comp",
    "spk_lens_loca_share.comp",
    "spk_lens_mix.comp",
    "spk_lens_pyr_down.comp",
    "spk_lens_pyr_down0.comp",
    "spk_lens_pyr_out.comp",
    "spk_lens_pyr_up.comp",
    "spk_lens_rows_put.comp",
    "spk_lens_splat.comp",
    "spk_lens_tca.comp",
}
matched = set()
edits = []
for p in sorted((root / "engine/src/shaders/vulkan").glob("*.comp")):
    s = p.read_text(encoding="utf-8")
    old = '#include "spk_lens.glsl"\nlayout(local_size_x = 256) in;'
    if old in s:
        assert s.count(old) == 1
        matched.add(p.name)
        edits.append((p, s.replace(old, 'layout(local_size_x = 256) in;\n#include "spk_lens.glsl"')))
if matched != expected:
    raise RuntimeError(f"Lens shader mismatch: missing={sorted(expected - matched)}, unexpected={sorted(matched - expected)}")
for p, updated in edits:
    p.write_text(updated, encoding="utf-8")
    print(f"Patched {p.name}")
print(f"Patched {len(matched)} lens shaders and pipeline include")

# The pinned engine implements spk_trim_pool but omits it from the MSVC DLL exports.
p = root / "engine/windows_exports.def"
s = p.read_text(encoding="utf-8")
assert s.splitlines().count("    spk_memory_report") == 1
assert "spk_trim_pool" not in s
p.write_text(s.replace("    spk_memory_report\n", "    spk_memory_report\n    spk_trim_pool\n"), encoding="utf-8")
print("Exported spk_trim_pool for Windows DLL consumers")
