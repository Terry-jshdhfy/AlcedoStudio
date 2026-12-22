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
count = 0
for p in sorted((root / "engine/src/shaders/vulkan").glob("*.comp")):
    s = p.read_text(encoding="utf-8")
    old = '#include "spk_lens.glsl"\nlayout(local_size_x = 256) in;'
    if old in s:
        assert s.count(old) == 1
        p.write_text(s.replace(old, 'layout(local_size_x = 256) in;\n#include "spk_lens.glsl"'), encoding="utf-8")
        count += 1
assert count == 13, f"Unexpected lens shader count: {count}"
print(f"Patched {count} lens shaders and pipeline include")
