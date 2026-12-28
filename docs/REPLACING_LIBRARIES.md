# Replacing Qt and FFmpeg

Qt 6.12.1 and FFmpeg 9.1 are LGPL libraries. They are separate shared-library files, so you can replace them with your
own builds of the same versions (Qt 6.12.x, FFmpeg 9 ABI). QML AOT code depends on the Qt minor version, so a
replacement must be Qt 6.12.x.

| Package | Where the libraries are |
| --- | --- |
| Windows installer | `%LOCALAPPDATA%\Programs\Nola`, next to `nola.exe` |
| Windows zip | The folder you extracted, next to `nola.exe` |
| `.deb` | `/usr/lib/nola/qt6/lib/`, plugins in `/usr/lib/nola/qt6/plugins/` (root needed to write) |
| `.rpm` | `/usr/lib64/nola/qt6/lib/` |
| `.pkg.tar.zst` (Arch) | `/usr/lib/nola/qt6/lib/` |
| AppImage | Run `./Nola-<version>-x86_64.AppImage --appimage-extract`, replace the files in `squashfs-root/usr/lib/qt6-fallback/lib/`, then start the app with `squashfs-root/AppRun` |

Sources: [Qt 6.12.1](https://download.qt.io/official_releases/qt/6.12/6.12.1/submodules/) and
[FFmpeg 9.1](https://ffmpeg.org/releases/ffmpeg-9.1.tar.xz).
