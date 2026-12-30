# Third-Party Notices

Nola is released under the MIT License (see `LICENSE`). The packages (`.deb`, `.rpm`, AppImage, Snap, Flatpak, Nix) also ship the third-party components below. Each component keeps its own license. Full license texts are installed with the package in `/usr/share/licenses/nola/` (the `licenses/` folder of this repository).

## Components shipped in the packages

| Component | Version | License | Shipped as | Copyright / source |
| :--- | :--- | :--- | :--- | :--- |
| Qt (QtBase, QtDeclarative, QtMultimedia, QtImageFormats, QtSvg, QtWayland, QtShaderTools) | 6.12.1 | LGPL-3.0-only | `usr/lib/nola/qt6/` (`LICENSE.Qt-LGPLv3`) | Copyright (C) The Qt Company Ltd. and other contributors. Source: https://download.qt.io/official_releases/qt/6.12/6.12.1/submodules/ |
| FFmpeg (libavcodec, libavformat, libavutil, libswresample, libswscale; slim LGPL build) | 9.1 | LGPL-2.1-or-later | `usr/lib/nola/qt6/lib/` | Copyright (c) the FFmpeg developers. Source: https://ffmpeg.org/releases/ffmpeg-9.1.tar.xz |
| ICU (libicuuc, libicui18n, libicudata) | 73 (as shipped in Qt 6.12.1) | ICU License / Unicode-3.0 | `usr/lib/nola/qt6/lib/` | Copyright (c) 2016 and later Unicode, Inc. and others |
| libsodium (`libsodium.so`) | 1.0.18 (Ubuntu 24.04 builder); 1.0.20 in the Flatpak | ISC | `usr/lib/nola/qt6/lib/` | Copyright (c) 2013-2024 Frank Denis. Source: https://github.com/jedisct1/libsodium |
| libva, libva-drm | 2.20.0 | MIT | `usr/lib/nola/qt6/lib/` | Copyright (c) the libva project authors |
| libxcb, xcb-util modules (cursor, icccm, image, keysyms, randr, render, render-util, shape, shm, sync, util, xfixes) and libXext | 1.15 (Ubuntu 24.04 builder) | MIT | `usr/lib/nola/qt6/lib/` | Copyright (C) the X Consortium and the XCB project authors |
| GLib 2.90.3 (libglib-2.0, libgobject-2.0, libgio-2.0, libgmodule-2.0, libgthread-2.0; x86_64 packages only) | 2.90.3 | LGPL-2.1-or-later | `usr/lib/nola/qt6/lib/` | Copyright (C) the GLib team and contributors. Source: https://download.gnome.org/sources/glib/2.90/glib-2.90.3.tar.xz |
| SQLite (amalgamation in `third_party/sqlite/`, pinned by `VERSION.txt`) | 3.55.0 | Public domain | `usr/bin/nola` (static) | https://www.sqlite.org/copyright.html |
| PCRE2 (inside Qt Core, Qt-bundled) | 10.49 | BSD-3-Clause with PCRE2 exception; BSD-2-Clause (JIT) | `usr/lib/nola/qt6/lib/libQt6Core.so.6` | Copyright (c) 1997-2024 University of Cambridge and contributors |
| libwebp (inside `libqwebp.so`, Qt-bundled) | Qt 6.12.1 build | BSD-3-Clause | `usr/lib/nola/qt6/plugins/imageformats/` | Copyright (c) Google Inc. |
| KDE kimageformats JPEG XL plugin (`kimg_jxl.so`, decode only) | 6.33.0 | BSD-2-Clause | `usr/lib/nola/qt6/plugins/imageformats/` | Copyright (c) KDE contributors. Source: https://download.kde.org/stable/frameworks/6.33/kimageformats-6.33.0.tar.xz |
| fcitx5-qt (`libfcitx5platforminputcontextplugin.so`, Qt input-method plugin) | 5.1.17 | BSD-3-Clause | `usr/lib/nola/qt6/plugins/platforminputcontexts/` | Copyright (c) the fcitx5-qt authors. Source: https://github.com/fcitx/fcitx5-qt |
| libjxl (JPEG XL, static in `kimg_jxl.so`) | 0.13.0 | BSD-3-Clause | `kimg_jxl.so` | Copyright (c) the JPEG XL Project Authors |
| Highway (static in `kimg_jxl.so`) | 1.4.0 | Apache-2.0 | `kimg_jxl.so` | Copyright (c) the Highway Project Authors |
| Brotli (static in `kimg_jxl.so`) | 1.2.1 | MIT | `kimg_jxl.so` | Copyright (c) the Brotli Authors |
| skcms (static in `kimg_jxl.so`) | commit pinned in `packaging/common/build-libjxl.sh` | BSD-3-Clause | `kimg_jxl.so` | Copyright (c) Google Inc. |
| Opus (static in `nola-call-audio`) | 1.6.1 | BSD-3-Clause | `usr/libexec/nola/nola-call-audio` | Copyright 2001-2023 Xiph.Org, Skype Limited, Octasic, Jean-Marc Valin, Timothy B. Terriberry, and others (`licenses/opus-COPYING.txt`) |
| Nola call engine (`zcall-cpp`) | in this repository | BSD-3-Clause | `usr/libexec/nola/nola-call`, `nola-call-audio` | Copyright (c) 2024-now doandat943 and Việt Nam Linux Family (`zcall-cpp.LICENSE`) |
| Be Vietnam Pro (Regular, Italic, Medium, SemiBold, Bold; vertical metrics changed for stacked Vietnamese marks, family name changed to "Nola Sans") | 1.002 | OFL-1.1 | `usr/share/nola/fonts/BeVietnamPro-*.ttf`, `usr/share/nola/fonts/BeVietnamPro-OFL.txt` | Copyright 2021 The Be Vietnam Pro Project Authors (https://github.com/bettergui/BeVietnamPro) |
| Noto Sans, Noto Sans CJK, Noto Sans Thai, Noto Sans Lao, Noto Sans Khmer (letter outlines of the language icons) | — | OFL-1.1 | `usr/bin/nola` (in `ZIcon.qml`) | Copyright 2022 The Noto Project Authors; Copyright 2014-2021 Adobe (Noto Sans CJK) |
| Twemoji Mozilla (COLR v0 emoji font, Twemoji emoji art) | Twemoji 17.0.3 (`jdecked/twemoji`), COLR built with `mozilla/twemoji-colr` 0.7.0 tooling, base glyphs given an invisible outline of the size of their emoji so that DirectWrite draws them, joined emoji also match without U+FE0F (the join table of Zalos `6138c1b2`) | CC-BY-4.0 (art); Apache-2.0 (font build code) | `usr/share/nola/fonts/TwemojiMozilla.ttf`, `usr/share/nola/fonts/TwemojiMozilla-CC-BY-4.0.txt` | Copyright 2014–2021 Twitter; 2022–present Jason Sofonia & Justine De Caires (`jdecked/twemoji` LICENSE) |
| mimalloc | 3.7.2 | MIT | `usr/bin/nola` (static, bundled in `third_party/mimalloc/`) | Copyright (c) 2018-2026 Microsoft Corporation, Daan Leijen (`third_party/mimalloc/LICENSE`) |
| yyjson | 0.13.0 | MIT | `usr/bin/nola` (static, bundled in `third_party/yyjson/`) | Copyright (c) 2020 YaoYuan `<ibireme@gmail.com>` (`third_party/yyjson/LICENSE`) |
| ankerl::unordered_dense | 5.4.0 | MIT | `usr/bin/nola` (header-only, bundled in `third_party/unordered_dense/`) | Copyright (c) 2022 Martin Leitner-Ankerl (`third_party/unordered_dense/LICENSE`) |
| PP-OCRv5 mobile models: text detection and Vietnamese recognition, with the character list (read text from pictures) | revision `6bf8e49a` | Apache-2.0 | `usr/share/nola/ocr/` (`assets/ocr/`) | PP-OCRv5 by the PaddleOCR authors, ONNX files published by `dekthedev`. Source: https://huggingface.co/dekthedev/PP-OCRv5-mobile-rec-vi-synth-RK3588 (see "Text recognition models") |
| ONNX Runtime C API headers | 1.32.0 | MIT | build only (`third_party/onnxruntime/`) | Copyright (c) Microsoft Corporation (`third_party/onnxruntime/LICENSE`) |

Qt also bundles further third-party code inside its own libraries. Their licenses are listed in Qt's `qt_attribution.json` files, in `src/3rdparty/` of the Qt 6.12.1 source (https://download.qt.io/official_releases/qt/6.12/6.12.1/submodules/qtbase-everywhere-src-6.12.1.tar.xz).

## Text recognition models

Taken from https://huggingface.co/dekthedev/PP-OCRv5-mobile-rec-vi-synth-RK3588 at revision
`6bf8e49a3e20eefc3b1f719b49038d22cba57706`. The detector and the character list are unchanged. The recognition model is
changed: its weights are stored as 16-bit floats; inputs and outputs stay 32-bit.

| File in `assets/ocr/` | SHA-256 |
| :--- | :--- |
| `ppocrv5_det.onnx` | `a431985659dc921974177a95adcfbb90fd9e51989a5e04d70d0b75f597b6e61d` |
| `vi_dict.txt` | `0081e7f08724242c40ca7be750260c158c2431a120db5f7e1bdff8a5afaba76d` |
| `ppocrv5_vi_rec.onnx` | `54e02ffa1e73925e55e1f205dee6085f3284d0496c66ec0fb2ddd9a133bd502c` |
| `ppocrv5_vi_rec.onnx` before the change | `7b024adc9b764447ed81704bf845c84ceb493bdf69b2f0053af2d29c184b84a3` |

## Windows installer and zip

Everything in this section is a separate file next to `noza.exe` and can be replaced with a compatible build. License texts are in `licenses/` in the install folder, one folder per component. The first table is taken unchanged from MSYS2 (UCRT64); package sources: https://repo.msys2.org/mingw/sources/.

| Component | License | Files |
| :--- | :--- | :--- |
| Qt 6.12.1 (QtBase, QtDeclarative, QtMultimedia, QtImageFormats, QtSvg) | LGPL-3.0-only | `Qt6*.dll`, plugin and `qml` folders |
| ICU | Unicode-3.0 | `libicu*.dll` |
| GCC runtime | GPL-3.0 with the GCC Runtime Library Exception | `libstdc++-6.dll`, `libgcc_s_seh-1.dll` |
| winpthreads | MIT and BSD | `libwinpthread-1.dll` |
| OpenSSL | Apache-2.0 | `libssl-*.dll`, `libcrypto-*.dll` |
| curl | curl (MIT-style) | `libcurl-4.dll` |
| nghttp2, nghttp3, ngtcp2 | MIT | `libnghttp*.dll`, `libngtcp2*.dll` |
| libssh2 | BSD-3-Clause | `libssh2-1.dll` |
| libpsl | MIT | `libpsl-5.dll` |
| libidn2, libunistring | LGPL-3.0-or-later or GPL-2.0-or-later | `libidn2-0.dll`, `libunistring-5.dll` |
| GLib, gettext runtime, libiconv | LGPL-2.1-or-later | `libglib-2.0-0.dll`, `libintl-8.dll`, `libiconv-2.dll` |
| libsodium | ISC | `libsodium-*.dll` |
| zlib | Zlib | `zlib1.dll`, `libz-1.dll` |
| xz (liblzma) | 0BSD | `liblzma-5.dll` |
| Zstandard | BSD-3-Clause | `libzstd.dll` |
| Brotli, bzip2, libdeflate | MIT, bzip2, MIT | `libbrotli*.dll`, `libbz2-1.dll`, `libdeflate.dll` |
| FreeType | FTL or GPL-2.0-only | `libfreetype-6.dll` |
| HarfBuzz, Graphite2 | MIT; LGPL-2.1-or-later | `libharfbuzz-0.dll`, `libgraphite2.dll` |
| PCRE2 | BSD-3-Clause with PCRE2 exception | `libpcre2-*.dll` |
| double-conversion, md4c, libb2 | BSD-3-Clause, MIT, CC0-1.0 | `libdouble-conversion.dll`, `libmd4c.dll`, `libb2-1.dll` |
| libpng, libjpeg-turbo, libwebp | libpng, IJG and BSD-3-Clause, BSD-3-Clause | `libpng16-16.dll`, `libjpeg-8.dll`, `libturbojpeg.dll`, `libwebp*.dll`, `libsharpyuv-0.dll` |

These come from their own publishers, unchanged. `scripts/fetch_windows_libs.py` downloads the first two and checks their SHA-256.

| Component | License | Files |
| :--- | :--- | :--- |
| ONNX Runtime 1.32.0 (https://github.com/microsoft/onnxruntime/releases/tag/v1.32.0) | MIT; its `ThirdPartyNotices.txt` is shipped with it | `onnxruntime.dll` |
| PDFium chromium/8230, built by https://github.com/bblanchon/pdfium-binaries | BSD-3-Clause and Apache-2.0, with the libraries built into it | `pdfium.dll` |
| Microsoft Visual C++ runtime, from the Visual Studio redistributable folder | Microsoft Software License Terms for Visual Studio (redistributable code) | `msvcp140*.dll`, `vcruntime140*.dll` |

Windows connections are included separately in the Noza distribution.

- WhatsApp uses [whatsmeow](https://github.com/tulir/whatsmeow/tree/64f7de68a738) (MPL-2.0) and the modules pinned in `bridges/whatsapp/go.mod`. See `licenses/whatsapp` for the Go and dependency notices.
- LINE uses [Node.js 24.24.0](https://nodejs.org/dist/v24.24.0/) and [@evex-dev/linejs 3.6.14](https://www.npmjs.com/package/@evex-dev/linejs/v/3.6.14) (MIT). Node and module notices are under `bridges/line`.
- Telegram uses [TDLib 1.8.73](https://github.com/tdlib/td/tree/61f2c63ee8aa0020f00d1d937b3eefb47a466767) (Boost Software License 1.0) from @prebuilt-tdlib/win32-x64 0.1008073.0 (0BSD). See `licenses/tdlib`.
- Teams uses Microsoft.Web.WebView2 1.0.2903.40 (loader notice in `licenses/webview2`). The Edge WebView2 Runtime is supplied separately by Microsoft.

The components compiled into the program (SQLite, yyjson, unordered_dense), the bundled fonts and the text recognition models are the ones listed above. The call engine, mimalloc, FFmpeg and OpenH264 are not shipped on Windows.

## Libraries required from the system (not shipped)

These libraries are loaded from the host at run time. They are not in the packages:

- FreeType (`libfreetype.so.6`; FTL or GPL-2.0-only, at your option)
- zlib (`libz.so.1`; zlib license)
- bzip2 (`libbz2.so.1`) and libdrm (`libdrm.so.2`) for the FFmpeg and Multimedia libraries
- OpenSSL (`libssl`, `libcrypto`; Apache-2.0), used by the TLS backend and the FFmpeg stubs
- libcurl (`libcurl.so.4`; curl license, MIT-style), loaded at run time to download pictures, files and link previews; the Snap ships Ubuntu's `libcurl4t64`
- GLib (`libglib-2.0.so.0`; LGPL-2.1-or-later; aarch64 packages only, x86_64 packages ship GLib 2.90.3), Mesa / libGL / libEGL, libxkbcommon, PulseAudio, fontconfig, D-Bus, Wayland client libraries
- OpenH264 (`libopenh264`; Cisco BSD-2-Clause binary, loaded only when the user installs it)
- ONNX Runtime (`libonnxruntime.so.1`; MIT), loaded to read text from pictures; without it that feature is hidden

## LGPL components: source and replacement

Qt 6.12.1, FFmpeg 9.1 and GLib are used under the GNU Lesser General Public License. The shared libraries are separate files in the package, so you can replace them with your own builds that use the same ABI:

- Source code of Qt 6.12.1: https://download.qt.io/official_releases/qt/6.12/6.12.1/submodules/
- Source code of FFmpeg 9.1: https://ffmpeg.org/releases/ffmpeg-9.1.tar.xz
- Source code of Nola: the repository this package was built from. It is a fork of Zalos (https://github.com/cpfriend1721994/zalos).

Full texts: `licenses/LGPL-3.0-only.txt` and `licenses/LGPL-2.1-or-later.txt`. How to replace a library is described in `docs/REPLACING_LIBRARIES.md` in the source repository.

## License texts

The license texts used above are installed in `/usr/share/licenses/nola/licenses/`:

- `LGPL-3.0-only.txt`, `LGPL-2.1-or-later.txt`
- `Apache-2.0.txt`, `MIT.txt`, `BSD-2-Clause.txt`, `BSD-3-Clause.txt`
- `ISC.txt`, `OFL-1.1.txt`, `Unicode-3.0.txt`, `PCRE2-exception.txt`, `opus-COPYING.txt`

The copyright lines in the tables above come from each upstream project. Refer to the license file in each upstream source tree for the complete notice.
