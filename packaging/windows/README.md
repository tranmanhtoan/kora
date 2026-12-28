# Windows package

`scripts/package_windows.py` turns a Release build into a portable zip and a per-user installer. It needs the UCRT64
toolchain the app was built with and NSIS (`mingw-w64-ucrt-x86_64-nsis`).

    cmake -S . -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DZALOS_USE_MIMALLOC=OFF
    cmake --build build-release
    python3 scripts/package_windows.py --build build-release --out dist

## What goes in

The program, Qt and its plugins and QML modules (collected by `windeployqt`), every DLL those import, libcurl, ONNX
Runtime, PDFium, the text recognition models, the bundled fonts and the licence texts. Run
`scripts/fetch_windows_libs.py` once on the toolchain first. ONNX Runtime needs the Visual C++ runtime, which the script
takes from an installed Visual Studio or Build Tools. The script fails if a DLL has no licence entry. OpenH264 is not
shipped.

## Installer

NSIS was chosen over Inno Setup: it is an ordinary MSYS2 package that runs from any folder, so the build fetches it with
the rest of the toolchain and installs nothing on the machine, and it ships a Vietnamese translation.

It installs to `%LOCALAPPDATA%\Programs\Nola` without administrator rights. Opening `zalo://` links is a choice that
is off by default; the previous handler of the current user is put back on uninstall. Uninstalling keeps messages and
settings unless the person ticks the box. It removes the app's start-with-Windows entry. Neither installing nor uninstalling closes a running app: they ask the person
to quit it.

| Switch | Effect |
| :--- | :--- |
| `/S` | No windows |
| `/D=<folder>` | Install folder; last on the line, never quoted |
| `/NOSHORTCUTS` | No Start menu or desktop shortcut |
| `/UPDATE` | Used by the app: no questions, keeps shortcuts, opens the app afterwards |
| `/WAITPID=<id>` | Wait for that process to exit first |
| `uninstall.exe /DELETEDATA` | Also delete messages and settings |

The zip has no installer and does not update itself. It keeps its data in the same place as the installed app.

## Signing

Set `WINDOWS_CERTIFICATE` (base64 `.pfx`) and `WINDOWS_CERTIFICATE_PASSWORD`; `WINDOWS_TIMESTAMP_URL` overrides the
timestamp server. Without a certificate the files are left unsigned.

## Testing the installer

Build with `--test-id <word>` so that the install folder, registry entry and data folder have names of their own.
