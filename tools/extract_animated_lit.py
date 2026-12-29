"""Extract the TS12 build 61388 AnimationProgram text from the user's Render3DCore DLL."""
import hashlib
import json
import sys
from pathlib import Path


dll, output = map(Path, sys.argv[1:])
image = dll.read_bytes()
start = image.find(b"\n# animatedLit\r\n")  # RVA 0xd3d90
program = image[start:start + 24970]  # includes the terminating NUL
if hashlib.sha256(program).hexdigest() != "85c0989895ebcf53ee1ebe7e61e422170c46fb7aec2893f80755499a575e2699":
    sys.exit(f"{dll}: missing or unexpected animatedLit program (expected TS12 build 61388)")

# Preserve the mixed line endings. Each literal stays below MSVC's single-token limit.
lines = program[:-1].decode("ascii").splitlines(keepends=True)
output.parent.mkdir(parents=True, exist_ok=True)
output.write_text("".join(json.dumps(line) + "\n" for line in lines), encoding="ascii")
