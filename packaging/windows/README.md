# Windows package

`scripts/package_windows.py` turns a Release build into a portable zip and a per-user installer. It needs the UCRT64
toolchain the app was built with, NSIS (`mingw-w64-ucrt-x86_64-nsis`), Go as specified in
`bridges/whatsapp/go.mod`, Node.js 24 with npm and the x64 Visual C++ redistributable files from Visual Studio Build Tools.
Use `pwsh scripts/build-win.ps1` in UCRT64 or run the individual commands below.

    python scripts/fetch_windows_libs.py "$MINGW_PREFIX"

    cmake -S . -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DZALOS_USE_MIMALLOC=OFF
    cmake --build build-release
    python3 scripts/package_windows.py --build build-release --out dist

## What goes in

The program, Qt and its plugins and QML modules (collected by `windeployqt`), every DLL those import, libcurl, ONNX
Runtime, PDFium, the text recognition models, the bundled fonts and the licence texts. Run
`scripts/fetch_windows_libs.py` once on the toolchain first. ONNX Runtime needs the Visual C++ runtime, which the script
takes from an installed Visual Studio or Build Tools. The script fails if a DLL has no licence entry. OpenH264 is not
shipped.

## Connection checks

The installer and portable ZIP share the same staging tree. `scripts/windows_connections.py` builds the two
Go executables in `bridges/`, installs LINE dependencies from the lockfile with install scripts disabled,
and verifies the hashes of the Windows Node runtime and Telegram DLL. End users need no Go, npm or Node install.
A Windows package must pass both offline JSON-RPC pings and load the required TDLib and WebView2 loader exports.
Run a clean-machine smoke test with empty bridge path overrides. Check QR display for WhatsApp and LINE,
Telegram configuration and Teams startup. Real account sign-in and Edge WebView2 Runtime availability are separate checks.

## Installer

NSIS was chosen over Inno Setup: it is an ordinary MSYS2 package that runs from any folder, so the build fetches it with
the rest of the toolchain and installs nothing on the machine, and it ships a Vietnamese translation.

It installs to `%LOCALAPPDATA%\Programs\Noza` without administrator rights. Opening `zalo://` links is a choice that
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
