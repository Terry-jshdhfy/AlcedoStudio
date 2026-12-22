# Run the existing ABI fixture with adapter-generated scene-linear pixels.
import json
import pathlib
import subprocess
import sys
build = pathlib.Path(sys.argv[1]).resolve()
config = sys.argv[2] if len(sys.argv)>2 else "Release"
data = json.loads(subprocess.check_output(["ctest","--test-dir",str(build),"-C",config,"--show-only=json-v1"],text=True))
test = next(t for t in data["tests"] if t["name"]=="spk_windows_c_abi")
cmd = test["command"]
out = build / "adapter-probe"
subprocess.run([cmd[0],cmd[1],str(out/"input.f32"),"3","2",str(out/"params.json"),str(out/"output.rgba16"),str(out/"report.json")],check=True)
assert (out/"output.rgba16").stat().st_size == 48
