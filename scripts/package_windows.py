#!/usr/bin/env python3
"""Build the Windows portable zip and per-user installer from a Release build."""
import argparse
import base64
import os
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

if __package__:
    from .windows_connections import build_connections, verify_connections
else:
    from windows_connections import build_connections, verify_connections

ROOT = Path(__file__).resolve().parent.parent

# Loaded by name at run time, so no import table mentions them.
RUNTIME_LOADED = ["libcurl-4.dll", "onnxruntime.dll", "pdfium.dll"]

UNUSED = [
    "D3Dcompiler_47.dll", "opengl32sw.dll", "generic", "styles", "Qt6Widgets.dll", "Qt6PrintSupport.dll",
    "dxcompiler.dll", "dxil.dll", "networkinformation/qglib.dll",
    # TIFF would bring in jbigkit, which is GPL.
    "imageformats/qtiff.dll", "qmltooling", "sqldrivers", "translations",
    # MSYS2's FFmpeg brings in x264 and x265, which are GPL. Windows' own codecs are used instead.
    "multimedia/ffmpegmediaplugin.dll", "av*-*.dll", "sw*-*.dll", "xvidcore.dll",
    "Qt6QuickControls2*.dll", "Qt6QuickDialogs2*.dll", "Qt6QuickTest.dll", "qml/QtQuick/Controls",
    "qml/QtQuick/Dialogs", "qml/QtQuick/NativeStyle", "qml/QtTest",
]

MSVC_RUNTIME = re.compile(r"(msvcp|vcruntime|concrt)140\w*\.dll$", re.IGNORECASE)

LICENSE_OF = {
    r"tdjson$": "",  # TDLib and prebuilt distribution notices staged separately
    r"Qt6(Core|Gui|Network|OpenGL)$|q(windows|modernwindows)|qschannel|qcertonly|qopenssl|qnetworklist": "qt6-base",
    r"Qt6(Qml|Quick|LabsQml)|.*plugin$": "qt6-declarative",
    r"Qt6Svg|qsvg": "qt6-svg",
    r"Qt6Multimedia|windowsmediaplugin|ffmpegmediaplugin": "qt6-multimedia",
    r"Qt6ShaderTools": "qt6-shadertools",
    r"q(gif|icns|ico|jpeg|tga|wbmp|webp)$": "qt6-imageformats",
    r"libstdc\+\+|libgcc": "libstdc++",
    r"libwinpthread": "libwinpthread",
    r"libcrypto|libssl": "openssl",
    r"libcurl": "curl",
    r"libsodium": "libsodium",
    r"zlib|libz": "zlib",
    r"liblzma": "xz",
    r"libzstd": "zstd",
    r"libbrotli": "brotli",
    r"libbz2": "bzip2",
    r"libdouble-conversion": "double-conversion",
    r"libfreetype": "freetype",
    r"libglib|libgthread|libgio|libgobject|libgmodule": "glib2",
    r"libgraphite2": "graphite2",
    r"libharfbuzz": "harfbuzz",
    r"libiconv|libcharset": "libiconv",
    r"libintl": "gettext-runtime",
    r"libpcre2": "pcre2",
    r"libpng": "libpng",
    r"libmd4c": "md4c",
    r"libb2": "libb2",
    r"libicu": "icu",
    r"libjpeg|libturbojpeg": "libjpeg-turbo",
    r"libwebp|libsharpyuv": "libwebp",
    r"libdeflate": "libdeflate",
    # The MSYS2 package ships no licence file; its LGPL text is in licenses/.
    r"libidn2": "",
    r"libunistring": "libunistring",
    r"libpsl": "libpsl",
    r"libnghttp2": "nghttp2",
    r"libnghttp3": "nghttp3",
    r"libngtcp2": "ngtcp2",
    r"libssh2": "libssh2",
    r"onnxruntime": "onnxruntime",
    r"pdfium": "pdfium",
    r"(?i)(msvcp|vcruntime|concrt)140": "",
}


def cmake_value(name):
    text = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    pattern = r"project\(\w+ VERSION ([\d.]+)" if name == "VERSION" else rf'set\({name} "([^"]+)"\)'
    return re.search(pattern, text).group(1)


def signtool():
    found = shutil.which("signtool")
    if found:
        return found
    kits = Path(os.environ.get("ProgramFiles(x86)", "C:/Program Files (x86)")) / "Windows Kits/10/bin"
    candidates = sorted(kits.glob("10.*/x64/signtool.exe"),
                        key=lambda p: [int(n) for n in p.parts[-3].split(".")])
    if not candidates:
        sys.exit("A certificate is set but signtool.exe was not found.")
    return str(candidates[-1])


def sign(files):
    certificate = os.environ.get("WINDOWS_CERTIFICATE")
    if not certificate:
        print("Not signed: no certificate in WINDOWS_CERTIFICATE.")
        return
    stamp = os.environ.get("WINDOWS_TIMESTAMP_URL") or "http://timestamp.digicert.com"
    with tempfile.TemporaryDirectory() as temp:
        pfx = Path(temp) / "certificate.pfx"
        pfx.write_bytes(base64.b64decode(certificate))
        command = [signtool(), "sign", "/fd", "SHA256", "/tr", stamp, "/td", "SHA256", "/f", str(pfx)]
        password = os.environ.get("WINDOWS_CERTIFICATE_PASSWORD")
        if password:
            command += ["/p", password]
        if subprocess.run(command + [str(f) for f in files]).returncode != 0:
            sys.exit("Signing failed.")


def imports(objdump, binary):
    output = subprocess.run([objdump, "-p", str(binary)], capture_output=True, text=True, check=True).stdout
    return re.findall(r"DLL Name: (\S+)", output)


def msvc_runtime(name):
    found = []
    for variable in ("ProgramFiles", "ProgramFiles(x86)"):
        studio = Path(os.environ.get(variable, "C:/Program Files")) / "Microsoft Visual Studio"
        found += studio.glob(f"*/*/VC/Redist/MSVC/*/x64/Microsoft.VC*.CRT/{name}")
    if not found:
        sys.exit(f"{name} was not found. Install the Visual Studio Build Tools, which carry the Visual C++ runtime.")
    return max(found, key=lambda p: [int(n) for n in p.parts[-4].split(".")])


def add_dependencies(stage, toolchain_bin):
    objdump = str(toolchain_bin / "objdump.exe")
    for name in RUNTIME_LOADED:
        shutil.copy2(toolchain_bin / name, stage / name)
    pending = [p for p in stage.rglob("*") if p.suffix.lower() in (".exe", ".dll")]
    present = {p.name.lower() for p in pending}
    while pending:
        for name in imports(objdump, pending.pop()):
            if name.lower() in present:
                continue
            source = msvc_runtime(name) if MSVC_RUNTIME.match(name) else toolchain_bin / name
            if source.is_file():
                shutil.copy2(source, stage / source.name)
                present.add(name.lower())
                pending.append(stage / source.name)


def licenses_for(stage, toolchain):
    owners, unknown = set(), []
    for binary in stage.rglob("*.dll"):
        owner = next((package for pattern, package in LICENSE_OF.items() if re.match(pattern, binary.stem)), None)
        if owner is not None:
            owners.add(owner)
        else:
            unknown.append(binary.name)
    if unknown:
        sys.exit("No licence entry for: " + ", ".join(sorted(unknown)))
    for owner in sorted(owners - {""}):
        source = toolchain / "share/licenses" / owner
        if owner == "icu":
            source = next((toolchain / "share/icu").glob("*/LICENSE")).parent
            (stage / "licenses/icu").mkdir(parents=True)
            shutil.copy2(source / "LICENSE", stage / "licenses/icu/LICENSE")
            continue
        if not source.is_dir():
            sys.exit(f"Licence folder missing: {source}")
        shutil.copytree(source, stage / "licenses" / owner, dirs_exist_ok=True)


def stage_files(build, stage, toolchain):
    slug = cmake_value("APP_SLUG")
    toolchain_bin = toolchain / "bin"
    stage.mkdir(parents=True)
    program = stage / f"{slug}.exe"
    shutil.copy2(build / program.name, program)
    subprocess.run([str(toolchain_bin / "strip.exe"), str(program)], check=True)
    env = dict(os.environ, PATH=str(toolchain_bin) + os.pathsep + os.environ["PATH"])
    subprocess.run([str(toolchain_bin / "windeployqt6.exe"), "--release", "--no-translations",
                    "--no-system-d3d-compiler", "--no-opengl-sw", "--no-compiler-runtime",
                    "--qmldir", str(ROOT / "src/qml"), "--dir", str(stage), str(program)],
                   env=env, check=True, stdout=subprocess.DEVNULL)
    for pattern in UNUSED:
        for path in list(stage.glob(pattern)):
            shutil.rmtree(path) if path.is_dir() else path.unlink()
    for path in list(stage.rglob("*.qmltypes")):
        path.unlink()
    # windeployqt also copies libraries that only the plugins removed above need; the import walk adds back the rest.
    for path in list(stage.glob("lib*.dll")):
        path.unlink()
    # Without this a relocated MSYS2 Qt looks for QML modules next to the folder it was installed to.
    (stage / "qt.conf").write_text("[Paths]\nPrefix=.\nPlugins=.\nQmlImports=qml\n", encoding="utf-8")
    # Stage before the import walk so TDLib's VC runtime is included too.
    build_connections(stage, build / "connection-cache")
    add_dependencies(stage, toolchain_bin)
    licenses_for(stage, toolchain)
    # Loaded dynamically from the executable directory only.
    shutil.copy2(build / "WebView2Loader.dll", stage)
    (stage / "licenses/webview2").mkdir(parents=True, exist_ok=True)
    shutil.copy2(build / "webview2/LICENSE.txt", stage / "licenses/webview2")
    shutil.copytree(ROOT / "licenses", stage / "licenses", dirs_exist_ok=True)
    shutil.copy2(ROOT / "LICENSE", stage / "LICENSE.txt")
    shutil.copy2(ROOT / "THIRD_PARTY_NOTICES.md", stage / "THIRD_PARTY_NOTICES.md")
    shutil.copytree(ROOT / "assets/fonts", stage / "assets/fonts")
    shutil.copytree(ROOT / "assets/ocr", stage / "assets/ocr")
    sign([program, stage / "bridges/noza-whatsapp-bridge.exe", stage / "bridges/noza-line-bridge.exe"])
    verify_connections(stage)


def windows_path(path):
    return str(path).replace("/", "\\")


def write_file_list(stage, path):
    files = sorted(p.relative_to(stage) for p in stage.rglob("*") if p.is_file())
    folders = sorted({parent for f in files for parent in f.parents if parent.parts},
                     key=lambda p: len(p.parts), reverse=True)
    lines = ["!macro InstallFiles"]
    current = None
    for file in files:
        if file.parent != current:
            current = file.parent
            lines.append(f'  SetOutPath "$INSTDIR\\{windows_path(current)}"' if current.parts
                         else '  SetOutPath "$INSTDIR"')
        lines.append(f'  File "{windows_path(stage / file)}"')
    lines += ["!macroend", "!macro RemoveFiles"]
    lines += [f'  Delete "$INSTDIR\\{windows_path(file)}"' for file in files]
    lines += [f'  RMDir "$INSTDIR\\{windows_path(folder)}"' for folder in folders]
    lines.append("!macroend")
    path.write_text("\n".join(lines) + "\n", encoding="utf-8-sig")
    return files


def report(stage, files, outputs):
    sizes = {f: (stage / f).stat().st_size for f in files}
    print(f"Installed: {sum(sizes.values()) / 2**20:.1f} MiB in {len(files)} files")
    for output in outputs:
        print(f"{output.name}: {output.stat().st_size / 2**20:.1f} MiB")
    print("Largest files:")
    for file in sorted(sizes, key=sizes.get, reverse=True)[:5]:
        print(f"  {sizes[file] / 2**20:6.1f} MiB  {file.as_posix()}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, help="Release build directory")
    parser.add_argument("--out", type=Path, help="directory for the zip and the installer")
    parser.add_argument("--toolchain", type=Path, help="UCRT64 prefix; default: where g++ is")
    parser.add_argument("--makensis", help="default: makensis on PATH")
    parser.add_argument("--test-id", help="install under throwaway names, for testing the installer")
    parser.add_argument("--sign", type=Path, nargs="+", help="only sign these files")
    parser.add_argument("--stage-only", action="store_true",
                        help="only stage files into <out>/stage (for external signing such as SignPath)")
    parser.add_argument("--package-only", action="store_true",
                        help="package an already-staged <out>/stage into portable zip and NSIS installer")
    args = parser.parse_args()
    if args.sign:
        sign(args.sign)
        return
    if args.stage_only and args.package_only:
        parser.error("--stage-only and --package-only are mutually exclusive")
    if not args.out or (not args.package_only and not args.build):
        parser.error("--out is required, and --build is required unless --package-only is set")

    compiler = shutil.which("g++")
    toolchain = args.toolchain or (Path(compiler).parent.parent if compiler else None)
    makensis = args.makensis or shutil.which("makensis")
    if not args.package_only and not toolchain:
        sys.exit("Give --toolchain or put g++ on PATH.")
    if not args.stage_only and not makensis:
        sys.exit("Give --makensis or put makensis on PATH.")

    version = cmake_value("VERSION")
    name, ascii_name = cmake_value("APP_NAME"), cmake_value("APP_ASCII_NAME")
    slug, key = cmake_value("APP_SLUG"), cmake_value("APP_ID")
    if args.test_id:
        name = f"{name} Test {args.test_id}"
        ascii_name = key = f"{ascii_name}Test-{args.test_id}"

    out = args.out.resolve()
    stage = out / "stage"
    if not args.package_only:
        if stage.exists():
            shutil.rmtree(stage)
        stage_files(args.build.resolve(), stage, toolchain.resolve())
        if args.stage_only:
            print(f"Staged Windows files in {stage}")
            return
    else:
        if not stage.is_dir():
            sys.exit(f"Stage directory missing for --package-only: {stage}")
        verify_connections(stage)

    base = f"{cmake_value('APP_ASCII_NAME')}-{version}-windows-x86_64"
    archive = out / f"{base}.zip"
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for file in sorted(p for p in stage.rglob("*") if p.is_file()):
            z.write(file, Path(base) / file.relative_to(stage))

    with zipfile.ZipFile(archive) as z:
        if z.testzip() is not None:
            sys.exit("Portable ZIP failed CRC validation")
        archive_files = set(z.namelist())

    setup = out / f"{base}-setup.exe"
    file_list = out / "files.nsh"
    files = write_file_list(stage, file_list)
    if archive_files != {(Path(base) / f).as_posix() for f in files}:
        sys.exit("Portable ZIP and NSIS file lists differ")
    defines = {
        "VERSION": version, "APP_NAME": name, "APP_DIR": ascii_name, "APP_SLUG": slug, "APP_KEY": key,
        "FILES": windows_path(file_list), "OUTFILE": windows_path(setup),
        "ICON": windows_path(ROOT / "assets/icons" / f"{slug}.ico"), "ART": windows_path(ROOT / "packaging/windows"),
        "SIZE_KIB": sum((stage / f).stat().st_size for f in files) // 1024,
    }
    if os.environ.get("WINDOWS_CERTIFICATE"):
        defines["SIGN"] = f'call "{sys.executable}" "{Path(__file__).resolve()}" --sign'
    command = [makensis, "-V2", "-INPUTCHARSET", "UTF8"] + [f"-D{k}={v}" for k, v in defines.items()]
    subprocess.run(command + [str(ROOT / "packaging/windows/installer.nsi")], check=True)
    sign([setup])
    report(stage, files, [archive, setup])


if __name__ == "__main__":
    main()
