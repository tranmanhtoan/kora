<div align="center">

<img src="assets/icons/kora.svg" width="96" alt="Kora logo">

# Kora

**A fast, local-first native desktop messenger for macOS and Windows.<br>Zero Electron. Built for everyday chat, with AI &amp; MCP power tools when you need them.**

[![Build](https://github.com/tranmanhtoan/kora/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/tranmanhtoan/kora/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-e09a78)](LICENSE)
![Platforms](https://img.shields.io/badge/macOS%20%7C%20Windows-native-17323c)
![Stack](https://img.shields.io/badge/C%2B%2B20-Qt%206-17323c)
![MCP](https://img.shields.io/badge/MCP-127.0.0.1%20%2B%20stdio-2b7a68)

[Install](#install) · [Features](#features) · [AI &amp; MCP](#ai-and-power-tools) · [Shortcuts](#shortcuts) · [Privacy](PRIVACY.md) · [Contribute](CONTRIBUTING.md) · [Tiếng Việt](README.vi.md)

</div>

<img src="docs/media/kora-dark.png" width="100%" alt="Kora native desktop messenger in Coastal Warm Dark theme">

<div align="center"><sub>Captured directly from Kora's native Qt 6 Metal renderer — see <a href="#command-palette">Command Palette</a> and <a href="#native-macos-and-windows-polish">Light Mode</a> below.</sub></div>

> [!WARNING]
> **Account safety notice:** Kora connects to Zalo using an unofficial protocol. Zalo does not endorse third-party clients and may restrict accounts that use them. Test with a secondary account first.

## Why

Most desktop messengers ship an entire Chromium browser per app. Kora is native **C++20 and Qt 6 (QML AOT)**, rendering directly through **Metal** on macOS and **Direct3D 11** on Windows — no Electron and no web view. Heavy work like OCR and PDF rendering runs in isolated helper processes so the main window stays responsive.

- **Lightweight footprint:** A self-contained macOS `.dmg` is ~80 MB; measured Windows Debug `ram_probe` sits around **101–105 MB** private working set while idle and scrolling 3,000 messages ([methodology](docs/measurements.md)).
- **Local-first & isolated:** Kora keeps its own app identity (`dev.trantoan.kora`), local SQLite database, Keychain/Credential Manager entries, and backup folders — completely separate from Nola or Zalos.
- **AI-ready without giving up control:** Local hybrid search and a built-in `127.0.0.1` MCP server let your AI tools read, search, and draft safely, while every outgoing message requires your explicit click inside the app.

## Features

Everything extra stays out of your way until you turn it on in Settings.

|  |  |
|---|---|
| **Every day** | [Controllable floating pop-ups](#controllable-floating-pop-ups) · [Multi-account &amp; quiet hours](#multi-account-and-quiet-hours) · [Native macOS &amp; Windows polish](#native-macos-and-windows-polish) |
| **AI &amp; power tools** | [Command Palette (`Cmd/Ctrl+K`)](#command-palette) · [Local Hybrid Semantic Search](#local-hybrid-semantic-search) · [Built-in Local MCP Server](#built-in-local-mcp-server) |
| **Backup, OCR &amp; media** | [End-to-end encrypted backups](#end-to-end-encrypted-backups) · [Offline OCR &amp; table extraction](#offline-ocr-and-table-extraction) · [In-app PDF viewer](#in-app-pdf-viewer) |
| **Shortcuts, privacy &amp; safety** | [Shortcuts](#shortcuts) · [Privacy &amp; security](#privacy-and-security) |

### Every day

#### Controllable floating pop-ups

- Custom cross-platform floating notification pop-ups on both macOS and Windows.
- Choose screen corner, auto-hide timeout, max visible pop-ups, and message coalescing.
- Reply inline right from the pop-up without switching windows, or preview your layout with a one-click **Test Pop-up** button in Settings.

#### Multi-account and quiet hours

- Switch cleanly between multiple accounts with isolated profiles.
- **Quiet Hours** silences distractions on your schedule; **Scheduled Send** and **Undo Send** keep outgoing messages under control.
- **Anti-peeking** mode hides message previews when sharing your screen.

#### Native macOS and Windows polish

<img src="docs/media/kora-light.png" width="100%" alt="Kora in Coastal Warm Light mode">

- **macOS (Apple Silicon):** Native Metal rendering, macOS Keychain secret storage, Menu Bar `NSStatusItem` with unread badge, native `NSOpenPanel`/`NSSavePanel`, LaunchAgent login item, and standard macOS shortcuts (`Cmd+K`, `Cmd+,`).
- **Windows (x86_64):** Direct3D 11 rendering, Windows Credential Manager, NSIS installer and portable `.zip` builds.

### AI and power tools

#### Command Palette

<img src="docs/media/kora-palette.png" width="100%" alt="Kora Command Palette overlay">

Press **`Cmd+K`** (macOS) or **`Ctrl+K`** (Windows) from anywhere in Kora:

- **Fuzzy jump** to any conversation in milliseconds.
- Prefix with **`>`** to run quick actions (toggle Dark/Light mode, Floating Pop-ups, Test Pop-up, Quiet Hours, Anti-peeking, Settings, AI &amp; MCP).
- Prefix with **`?`** to run inline **Local Hybrid Semantic Search** across your chat history.

#### Local Hybrid Semantic Search

- Combines bundled SQLite **`FTS5`** (instant, accent-tolerant Vietnamese and English keyword search) with a **local vector index** using **Reciprocal Rank Fusion (RRF)**.
- Works out of the box in `fts_only` mode with zero setup, or connect a local **Ollama** or **OpenAI-compatible** embedding endpoint in **Settings → AI &amp; MCP** for semantic recall.
- Background indexing runs off the UI thread so scrolling and typing never stutter.

#### Built-in Local MCP Server

Connect **Claude Desktop**, **Cursor**, **Antigravity**, or any MCP client directly to your local chat workspace:

- **Dual transport:** Streamable HTTP bound strictly to `127.0.0.1:<port>` (authenticated with a Keychain-stored Bearer Token) **plus** a CLI stdio bridge (`kora --mcp`) that forwards to the running Kora instance.
- **Human-in-the-Loop by design:** Read, search, and draft tools work immediately; **`send_message` always opens an in-app approval dialog** showing the caller, recipient, and exact message text. Nothing is ever sent without your click.

| MCP Tool | Access | Behavior |
|---|---|---|
| `list_conversations` | Read | Lists recent conversations and unread state |
| `get_messages` | Read | Reads messages from a specific conversation |
| `search_messages` | Read | Queries Kora's local Hybrid Search (`FTS5` + Vector) |
| `create_draft` | Write (local) | Prepares a reply draft in the composer without sending |
| `send_message` | **Approval required** | Opens in-app confirmation modal; returns `denied` on reject/timeout |

### Backup, OCR and media

#### End-to-end encrypted backups

- Encrypt chat history locally with **`XChaCha20-Poly1305`** and **`Argon2id`** key derivation before anything leaves your machine.
- Sync encrypted archives to a local folder, S3-compatible storage, Google Drive, or OneDrive ([details](docs/BACKUP.md)).

#### Offline OCR and table extraction

- Extract Vietnamese and English text — including structured tables — directly from chat images using an isolated helper process.
- Runs 100% offline with bundled PaddleOCR v5 ONNX models.

#### In-app PDF viewer

- Inspect PDF attachments directly inside Kora via an isolated PDFium helper process without launching an external reader.

### Shortcuts, privacy and safety

#### Shortcuts

| macOS | Windows | Action |
|---|---|---|
| `Cmd+K` | `Ctrl+K` | Open Command Palette (jump, `>` actions, `?` hybrid search) |
| `Cmd+,` | `Ctrl+,` | Open Settings |
| `Cmd+F` | `Ctrl+F` | Search in current conversation |
| `Esc` | `Esc` | Close active modal / Command Palette |

#### Privacy and security

- **Zero telemetry:** Kora sends no analytics, crash pings, or tracking beacons. Full connection breakdown in [PRIVACY.md](PRIVACY.md).
- **OS-native secret storage:** Backup keys and MCP Bearer Tokens are stored in macOS Keychain / Windows Credential Manager.
- **Local-only MCP:** The MCP server never binds to `0.0.0.0` and never bypasses in-app approval for `send_message`. See [SECURITY.md](SECURITY.md) for reporting vulnerabilities.

### About these images

Every screenshot above is rendered directly by Kora's own Qt 6 Metal renderer using [`tools/capture_shots.cpp`](tools/capture_shots.cpp) with sample conversations — no mockups or external graphic editors.

## Install

Download the latest build from [Releases](https://github.com/tranmanhtoan/kora/releases) (or CI artifacts on [Actions](https://github.com/tranmanhtoan/kora/actions)):

- **macOS (Apple Silicon):** Open `Kora-*-macos-arm64.dmg` and drag **Kora.app** to **Applications**.
  - Builds are ad-hoc signed, so macOS Gatekeeper may warn on first launch. Compare the SHA-256 checksum first, then remove the quarantine flag if needed:
    ```bash
    xattr -dr com.apple.quarantine /Applications/Kora.app
    ```
- **Windows (x86_64):** Run `*-setup.exe` (NSIS installer) or extract the portable `*.zip` — or install via Winget once published (`winget install TranManhToan.Kora`; see [packaging/winget/README.md](packaging/winget/README.md)).
  - The installer is not code-signed yet, so Windows SmartScreen may show an unknown publisher prompt. Verify the SHA-256 checksum on the release page before running.

## Build from source

### macOS (Apple Silicon)

Install dependencies via Homebrew (`qt`, `openssl@3`, `ninja`, `cmake`, `pkg-config`, `zstd`, `libsodium`, `xz`, `jpeg-turbo`), then:

```bash
git clone https://github.com/tranmanhtoan/kora.git
cd kora
bash scripts/build-mac.sh
# Outputs: dist/Kora.app and dist/Kora-1.0.0-macos-arm64.dmg
```

### Windows (MSYS2 UCRT64)

```powershell
git clone https://github.com/tranmanhtoan/kora.git
cd kora
powershell -ExecutionPolicy Bypass -File .\scripts\build-win.ps1
# Or with PowerShell 7: pwsh scripts/build-win.ps1
# Outputs: dist-win/*-setup.exe and dist-win/*.zip
```

## Contributing

Bug reports from different macOS and Windows setups are especially helpful. Read [CONTRIBUTING.md](CONTRIBUTING.md) and [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) before opening a pull request. Issues and PRs are welcome in English or Vietnamese.

### Roadmap

- **v1.0 (Current):** Independent Kora identity, macOS `.dmg` & Windows `.exe`/`.zip` CI/CD, Controllable Floating Pop-ups, Command Palette (`Cmd/Ctrl+K`), Local Hybrid Semantic Search, Built-in Local MCP Server (Human-in-the-Loop)
- **v1.1+:** Decoupled `IMessengerAdapter` interface, native Telegram (`TDLib`) support, Unified Inbox & Split Triage
- **v2.0:** Local AI Catch-up Summary, Personal Mini-CRM & Contact Merge, Workflow Hooks (Notion / Sheets export)

See [CHANGELOG.md](CHANGELOG.md) for detailed release history and [KORA_HANDOFF.md](KORA_HANDOFF.md) for the v1.0 architecture specification.

## License and credits

Kora is released under the [MIT License](LICENSE).

Kora builds upon the open-source work of [Nola](https://github.com/chocodev11/nola) (`v1.9.0`) and [Zalos](https://github.com/cpfriend1721994/zalos) (`v1.7.1`). Bundled libraries and their licenses are listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Product names belong to their respective owners and imply no affiliation or endorsement.
