# Architecture

Nola is a native Linux client for Zalo, written in C++20 with Qt 6 and QML. A C++ core talks to Zalo's servers and
keeps local data, and QML draws the interface on top of it. Calls run in two helper processes, `nola-call` and
`nola-call-audio`, which start with a call and exit when it ends. This page maps the source tree so a contributor
can find the right place for a change. Build and test steps are in [CONTRIBUTING.md](../CONTRIBUTING.md).

## Source map

| Path | Responsibility |
| :--- | :--- |
| `src/main.cpp` | Start-up: command-line options, QML engine, wiring between the core services and the interface. |
| `src/core/network/` | `ZaloClient`, the facade the interface uses. Sign-in, REST and realtime connections, profile data, and persisted settings. |
| `src/core/call/` | Call sessions. Bridges the UI to the call engine process; camera capture, video decoding and screen sharing for calls. |
| `src/core/crypto/` | Cryptographic helpers used by the network and storage layers. |
| `src/core/fs/` | File helpers shared by downloads, uploads and backups. |
| `src/core/media/` | Media helpers, voice recording and playback, and the software video item. |
| `src/core/models/` | Qt item models exposed to QML (conversations, messages, contacts, search, emoji, My Documents). |
| `src/core/offline/` | Local database and backup/restore of message data. |
| `src/core/pdf/` | Quick PDF view. PDFium is loaded only inside a helper process (`nola --helper pdf`); the app side keeps the page pictures, text selection and search. |
| `src/core/backup/` | Encrypted cloud backup to Google Drive, OneDrive, a folder or S3 storage. See [BACKUP.md](BACKUP.md). |
| `src/core/network/update_*` | Signed update manifest, downloads and the endpoint list. See [UPDATES.md](UPDATES.md). |
| `src/core/platform/policy.*` | Organisation policy read at start. See [DEPLOYMENT.md](DEPLOYMENT.md). |
| `src/core/sync/` | Synchronisation of read state and history between this computer and the account. |
| `src/core/platform/` | Desktop integration: tray icon (StatusNotifierItem), notifications, XDG portals for file dialogs, screen capture and background mode, theme and font detection, printing, and the media-controls bus. |
| `src/core/platform/screen_recorder.*` | Screen recording (Windows only). The interface state lives here; capture and MP4 writing run in `nola --helper record` (`platform/win/record_*`), which finishes the file when the app goes away. |
| `src/core/views/` | View-model objects that QML binds to, including typed per-row views (`map_views.h`) that read one list row each. |
| `src/qml/` | Interface: `auth`, `call`, `chat`, `sidebar`, `settings`, `modals`, and `common` (shared controls and the `I18n` helper). |
| `engines/zcall-cpp/` | Call engine programs `nola-call` (signalling and media transport) and `nola-call-audio` (audio), their tests, and vendored Opus. |
| `packaging/` | Per-format build scripts and images: AppImage, `.deb`, `.rpm`, Nix, Flatpak and Snap. |
| `scripts/` | Release helpers, package test drivers and the version bump script. |
| `tests/` | Qt Test suites for the app. `engines/zcall-cpp/tests/` holds the call engine tests. |
| `docs/` | The project website and this document. |

## Design decisions

- **Native Qt, no embedded browser.** The interface is Qt Quick. Windows draws with Direct3D 11 by default;
  elsewhere the software backend is the default and GPU acceleration is an opt-in setting. Both fall back to software
  when the graphics card fails.
- **Own mouse wheel scrolling.** `platform/wheel_scroll.cpp` replaces the wheel inertia of Qt Quick for every
  `Flickable`: one notch moves a fixed distance (100 px for the three lines Windows uses by default) and stops within
  130 ms, faster turning stops sooner, and touchpad steps are followed directly.
- **Ahead-of-time QML.** QML is compiled into the binary (`ZALOS_QML_AOT`). The test suite checks how much of the
  interface is compiled this way.
- **Bundled runtime.** The AppImage, `.deb` and `.rpm` packages ship their own Qt 6 runtime, so they do not depend on
  the system's Qt packages.
- **Downloads through libcurl.** Pictures, files, and link previews go through libcurl, loaded at
  run time, instead of Qt's HTTPS code, so a server with a broken certificate gives a normal download error instead of
  crashing the app. Requests to Zalo's own API stay on Qt; without libcurl everything falls back to Qt.
- **Freedesktop integration.** Tray, notifications, file dialogs, screen capture and background start use the
  standard D-Bus interfaces and XDG portals, so the app follows the desktop's own look and sandbox rules.
- **Local data only.** Nola has no servers of its own. The session and the message database stay on the user's
  computer. The app connects to Zalo, to map providers for location previews and, in builds that set one, to the
  update manifest address.
- **Honest features.** Features that cannot be verified against a live account are labelled as such in the interface
  and in the documentation.
- **Containerised builds.** Builds and tests run inside Docker or Podman containers, so results do not depend on the
  host distribution.
