"""Query Jet C++ with clangd on PATH and the local Win32 src/jet/.clangd.
From the repository root:

  python -I tools/jet_lsp.py definition src/jet/graphics/WaterSystem_7c/WaterTiled.cpp 93 GetCamera

To generate the database in an x86 VS developer shell (local paths per README):
  cmake -S src/jet -B build32-clangd -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON

Definition and references wait for clangd's background index. The first run
can take minutes. Definitions can fall back to declarations; references
include declarations and may miss files with errors or missing build inputs.
"""
import argparse
import io
import json
import subprocess
import sys
from pathlib import Path
from urllib.parse import urlsplit
from urllib.request import url2pathname

ROOT = Path(__file__).resolve().parents[1]
JET = ROOT / "src/jet"
CONFIG = JET / ".clangd"
DATABASE = ROOT / "build32-clangd/compile_commands.json"
TARGET = "--target=i686-pc-windows-msvc"


def frame(method, params, request_id=None):
    message = {"jsonrpc": "2.0", "method": method, "params": params}
    if request_id is not None:
        message["id"] = request_id
    data = json.dumps(message).encode()
    return f"Content-Length: {len(data)}\r\n\r\n".encode() + data


def query(action, path, source, position):
    """Use clangd's sync request to drain indexing before lookup and work before shutdown."""
    doc = {"uri": path.as_uri()}
    params = {"textDocument": doc, "position": position}
    if action == "references":
        params["context"] = {"includeDeclaration": True}
    initialize = {"processId": None, "rootUri": ROOT.as_uri(), "capabilities": {}}
    opened = {**doc, "languageId": "cpp", "version": 1, "text": source}
    requests = b"".join([
        frame("initialize", initialize, 1),
        frame("initialized", {}),
        frame("textDocument/didOpen", {"textDocument": opened}),
        frame("sync", {}, 2),
        frame("textDocument/" + action, params, 3),
        frame("sync", {}, 4),
        frame("shutdown", None, 5),
        frame("exit", None),
    ])
    command = ["clangd", "--enable-config", f"--compile-commands-dir={DATABASE.parent}", "--log=error",
               "--offset-encoding=utf-32", "--limit-references=0", "-j=4",
               "--background-index=0" if action == "hover" else "--background-index"]
    proc = subprocess.run(command, input=requests, stdout=subprocess.PIPE, timeout=180, check=True)
    stream = io.BytesIO(proc.stdout)
    while header := stream.readline():
        length = int(header.split(b":")[1])
        stream.readline()
        message = json.loads(stream.read(length))
        if "error" in message:
            raise RuntimeError(message["error"]["message"])
        if message.get("id") == 3:
            return message["result"]
    raise RuntimeError("clangd did not return a result")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("action", choices=("definition", "hover", "references"))
    parser.add_argument("file", type=Path)
    parser.add_argument("line", type=int, help="1-based line number")
    parser.add_argument("at", help="unique text on that line or 1-based column")
    args = parser.parse_args()
    if not CONFIG.is_file() or not any(
        TARGET in line.partition("#")[0] for line in CONFIG.read_text(encoding="utf-8").splitlines()
    ):
        parser.error(f"Win32 requires src/jet/.clangd with CompileFlags.Add: [{TARGET}]")
    if not DATABASE.is_file():
        parser.error(f"Missing {DATABASE}. See --help for the configure command.")
    path = args.file.resolve()
    if not path.is_relative_to(JET):
        parser.error("file must be under src/jet for the Win32 configuration to apply")
    source = path.read_text(encoding="utf-8-sig")
    lines = source.splitlines()
    if not 1 <= args.line <= len(lines):
        parser.error("line outside file")
    line = lines[args.line - 1]
    if args.at.isdecimal():
        column = int(args.at) - 1
        if not 0 <= column < len(line):
            parser.error("column outside line")
    else:
        if not args.at or line.count(args.at) != 1:
            parser.error("text missing or ambiguous; specify a column instead")
        column = line.index(args.at)
    result = query(args.action, path, source, {"line": args.line - 1, "character": column})
    if not result:
        sys.exit("No result from clangd.")
    if args.action == "hover":
        print(result["contents"]["value"])
    else:
        for location in result:
            target = Path(url2pathname(urlsplit(location["uri"]).path))
            if target.is_relative_to(ROOT):
                target = target.relative_to(ROOT)
            start = location["range"]["start"]
            print(f"{target.as_posix()}:{start['line'] + 1}:{start['character'] + 1}")


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    try:
        main()
    except subprocess.TimeoutExpired:
        sys.exit("clangd timed out. Retry to resume indexing from its cache.")
    except (OSError, ValueError, RuntimeError, subprocess.CalledProcessError) as error:
        sys.exit(str(error))
