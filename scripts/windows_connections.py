"""Build and check the Windows x64 connection engines, without logging in."""
import ctypes
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tarfile
import tempfile
import zipfile

if __package__:
    from .fetch_windows_libs import fetch
else:
    from fetch_windows_libs import fetch

ROOT = Path(__file__).resolve().parents[1]
NODE = "node-v24.24.0-win-x64"
NODE_SHA = "97cde0e6f2bfc44422cdb37ea507ca06f257b8bd70852ee532d44684e46561fc"
TDLIB_URL = "https://registry.npmjs.org/@prebuilt-tdlib/win32-x64/-/win32-x64-0.1008073.0.tgz"
TDLIB_SHA = "99a09a31585aea081f8f98385497ce9aa27066582899d80ca5850eefef8b8c02"
ENGINES = {"whatsapp": "whatsmeow", "line": "@evex-dev/linejs"}


def build_bridges(stage, cache):
    cache.mkdir(parents=True, exist_ok=True)
    bridges = stage / "bridges"
    line = bridges / "line"
    line.mkdir(parents=True)
    env = dict(os.environ, GOOS="windows", GOARCH="amd64", CGO_ENABLED="0", GOWORK="off")
    for name in ENGINES:
        source = ROOT / "bridges" / name
        target = bridges / f"noza-{name}-bridge.exe"
        subprocess.run(["go", "build", "-mod=readonly", "-buildvcs=false", "-trimpath",
                        "-ldflags=-s -w", "-o", str(target),
                        "." if name == "whatsapp" else "launcher_windows.go"],
                       cwd=source, env=env, check=True)

    # Collect the licences of the modules actually linked for Windows.
    wa = ROOT / "bridges/whatsapp"
    modules = subprocess.check_output(
        ["go", "list", "-mod=readonly", "-deps", "-f",
         "{{if .Module}}{{if not .Module.Main}}{{.Module.Path}}|{{.Module.Dir}}{{end}}{{end}}", "."],
        cwd=wa, env=env, text=True)
    notices = stage / "licenses/whatsapp"
    notices.mkdir(parents=True)
    for module in sorted(set(modules.splitlines()) - {""}):
        name, folder = module.split("|", 1)
        for f in Path(folder).iterdir():
            if f.is_file() and f.name.upper().startswith(("LICENSE", "COPYING", "NOTICE")):
                shutil.copyfile(f, notices / (name.replace("/", "_") + "-" + f.name))
    goroot = subprocess.check_output(["go", "env", "GOROOT"], text=True, env=env, cwd=wa).strip()
    go_license = Path(goroot) / "LICENSE"
    if not go_license.is_file():  # Homebrew keeps it one directory higher.
        go_license = Path(goroot).parent / "LICENSE"
    shutil.copyfile(go_license, notices / "Go-LICENSE")

    archive = fetch(f"https://nodejs.org/dist/v24.24.0/{NODE}.zip", NODE_SHA, cache)
    with zipfile.ZipFile(archive) as z:
        for filename in ("node.exe", "LICENSE"):
            with z.open(f"{NODE}/{filename}") as src, (line / filename).open("wb") as dst:
                shutil.copyfileobj(src, dst)
    for filename in ("package.json", "package-lock.json", "bridge.mjs"):
        shutil.copyfile(ROOT / "bridges/line" / filename, line / filename)
    npm = shutil.which("npm.cmd" if os.name == "nt" else "npm")
    if not npm:
        raise SystemExit("Missing npm on the build machine. Install Node.js with npm.")
    subprocess.run([npm, "ci", "--ignore-scripts", "--omit=dev", "--no-audit", "--no-fund",
                    "--no-bin-links"], cwd=line, check=True)


def build_connections(stage, cache):
    build_bridges(stage, cache)
    with tarfile.open(fetch(TDLIB_URL, TDLIB_SHA, cache)) as archive:
        for filename, dest in [("tdjson.dll", stage / "tdjson.dll"),
                               ("LICENSE", stage / "licenses/tdlib/prebuilt-LICENSE")]:
            dest.parent.mkdir(parents=True, exist_ok=True)
            with archive.extractfile("package/" + filename) as src, dest.open("wb") as dst:
                shutil.copyfileobj(src, dst)


def check_x64(path):
    with path.open("rb") as f:
        if f.read(2) != b"MZ":
            raise ValueError(f"Not a Windows binary: {path}")
        f.seek(60)
        f.seek(struct.unpack("<I", f.read(4))[0])
        if f.read(6) != b"PE\0\0\x64\x86":
            raise ValueError(f"Expected Windows x64: {path}")


def ping(command, engine):
    # Exercise the actual stdin/stdout protocol in an unrelated working directory.
    with tempfile.TemporaryDirectory(prefix="Noza thử ") as tmp:
        proc = subprocess.run([*command, "--data-dir", tmp], cwd=tmp, timeout=20,
                              input=b'{"jsonrpc":"2.0","id":1,"method":"ping","params":{}}\n',
                              capture_output=True, check=True)
        replies = [json.loads(line) for line in proc.stdout.splitlines() if line.strip()]
        if not any(r.get("id") == 1 and r.get("result") == {"pong": True, "engine": engine}
                   for r in replies):
            raise RuntimeError(f"{engine} did not answer JSON-RPC ping")


def verify_connections(stage):
    for rel in ("tdjson.dll", "WebView2Loader.dll", "bridges/line/node.exe",
                "bridges/noza-whatsapp-bridge.exe", "bridges/noza-line-bridge.exe"):
        check_x64(stage / rel)
    for rel in ("bridge.mjs", "node_modules/@evex-dev/linejs/package.json"):
        if not (stage / "bridges/line" / rel).is_file():
            raise FileNotFoundError(rel)
    if os.name != "nt":
        return
    for name, engine in ENGINES.items():
        ping([stage / "bridges" / f"noza-{name}-bridge.exe"], engine)
    for dll, exports in {
        "tdjson.dll": ["td_json_client_" + op for op in ("create", "send", "receive", "destroy")],
        "WebView2Loader.dll": ["CreateCoreWebView2EnvironmentWithOptions",
                               "GetAvailableCoreWebView2BrowserVersionString"],
    }.items():
        lib = ctypes.WinDLL(str(stage / dll))
        for symbol in exports:
            getattr(lib, symbol)
