# Porting to Windows and macOS

Linux is the released platform. Windows builds, links and passes its test suite, but has not been released. macOS
does not build.

## How platform code is chosen

Platform code is selected at build time. Headers are shared and there is no virtual layer. Small differences stay in
the Linux file behind `Q_OS_WIN`; whole backends go in `src/core/platform/win/` and `src/core/platform/mac/` under
the same names, and `CMakeLists.txt` adds them to the matching per-OS source list.

`ZALOS_WITH_CALLS` and `ZALOS_USE_MIMALLOC` default to `ON` only on Linux. With calls off, `engines/zcall-cpp`
(which holds the PulseAudio code) and Wayland screen sharing are not built, call buttons are hidden through
`TextUtils.callsSupported` and an incoming call shows a notice.

## Windows

Toolchain: MSYS2 UCRT64 (GCC 16.2, Qt 6.12.1, OpenSSL 4.1.1), linked with lld, calls and mimalloc off. Every part
must come from one C runtime: the official Qt MinGW package links `msvcrt.dll` and cannot be mixed with a UCRT
compiler. GNU ld needs several gigabytes for each link; lld does not.

The build copies `libcurl-4.dll` and its dependencies next to the program, which loads them only from there. Tests
need the toolchain's `bin` directory on `PATH` for the Qt libraries. Each test process gets its own user profile
(`tests/test_isolation_win.cpp`).

ONNX Runtime (text from pictures) and PDFium (PDF viewer) come from their publishers, not from MSYS2.
`python scripts/fetch_windows_libs.py <ucrt64 folder>` downloads the pinned releases, checks their hashes and puts the
DLLs and their licences into the toolchain. CMake copies the DLLs it finds there next to the program, so configure
again after fetching. Without `onnxruntime.dll` the program still runs and "Chép chữ" is hidden.

`scripts/package_windows.py` builds the installer and the portable zip; see `packaging/windows/README.md`.

The secret store uses DPAPI for the current user, so a saved backup unlocks without a passphrase after a restart.

### Desktop integration

The app does not link QtWidgets. `QSystemTrayIcon`, `QFileDialog` and Qt PrintSupport would add about 8.3 MB of DLLs
(2.7 MB compressed) and, measured on a minimal program with a tray menu, 4.5 MiB of private memory and 10.5 MiB of
working set. The same features use the Windows API directly.

| Part | Windows implementation |
| --- | --- |
| Tray, menu | `Shell_NotifyIconW`; menu state is shared with Linux in `system_tray.cpp` |
| Unread badge | `QGuiApplication::setBadgeNumber` |
| Notifications | Balloon of the tray icon; a click opens the most recent one, without buttons or inline reply |
| File dialogs | `IFileOpenDialog` and `IFileSaveDialog` on their own thread |
| Printing | `PrintDlgW` and GDI on their own thread |
| Region screenshot | `QScreen::grabWindow` with one overlay per monitor; a selection stays on one monitor |
| Start with the system | Registry `Run` key, honouring `StartupApproved` |
| Theme | `QStyleHints::colorScheme`; accent colour from the DWM registry key |
| Custom title bar | Native resize borders, shadow and maximize hit test in `win/window_frame.cpp` |

`media_controls.cpp` stays empty in the first release. `vulkan_probe.cpp` and `browser_session_reader.cpp` do nothing:
Qt picks the renderer and sign-in is by QR only. What only a person can check is listed in `testing-windows.md`.

### Limits

- SQLite databases at paths longer than 260 characters open only where Windows long paths are enabled. The program
  declares itself long path aware in `cmake/win_app.manifest`.
- File permissions cannot restrict other users through Qt; the user profile's access list does.
- Tests of D-Bus, portals, AppImage, XDG autostart and the call engine are compiled out. `cppcheck_core` runs on
  Linux only.

## macOS (from reading, unverified)

Nothing here has been compiled. Expected compile failures:

| File under `src/core/` | Reason | Planned replacement |
| --- | --- | --- |
| `network/secret_store.cpp` (built on Linux only) | QtDBus Secret Service | A macOS file for `secret_store.h` with Keychain |
| `network/session_vault.cpp` | `unistd.h` `fsync` | Keep; POSIX |
| `platform/desktop_notifications.cpp` | QtDBus | `UNUserNotificationCenter` |
| `platform/file_picker.cpp` | QtDBus file chooser portal | `QFileDialog` |
| `platform/screenshot_service.cpp` | QtDBus screenshot portal | `QScreen::grabWindow`, needs the screen recording permission |
| `platform/browser_session_reader.cpp` | QtDBus, reads browser cookies | Removed; sign in with QR only |

Likely to compile but misbehave:

- `call/h264_codec.cpp` and `network/curl_runtime.cpp` load `.so` names; both libraries need `.dylib` names and
  must ship in the bundle.
- `platform/render_profile.cpp` uses `syscall(SYS_gettid)` and reads `/proc`.
- `platform/vulkan_probe.cpp` reads `/proc/self/exe` and loads `libvulkan.so.1`. It should not be built.
- `main.cpp` quits gracefully on `SIGTERM` only on Linux.
- The user agent, image plugin filter and call button points under Windows apply here too.
