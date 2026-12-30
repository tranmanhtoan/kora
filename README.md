<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="media/banners/hero-banner-dark.svg">
  <source media="(prefers-color-scheme: light)" srcset="media/banners/hero-banner-light.svg">
  <img src="media/banners/hero-banner-dark.svg" width="100%" alt="Noza — One fast native app. Five messengers. Built-in Local AI & MCP.">
</picture>

<br>

[![Build](https://img.shields.io/github/actions/workflow/status/tranmanhtoan/noza/ci.yml?branch=main&style=flat-square&logo=githubactions&logoColor=F7EEE7&label=CI&color=2B7A68&labelColor=17323C)](https://github.com/tranmanhtoan/noza/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/tranmanhtoan/noza?include_prereleases&style=flat-square&label=Release&color=F4B79C&labelColor=17323C)](https://github.com/tranmanhtoan/noza/releases)
[![License: MIT](https://img.shields.io/badge/License-MIT-F4B79C?style=flat-square&labelColor=17323C)](LICENSE)
[![Platforms](https://img.shields.io/badge/macOS%20%7C%20Windows-Native-2B7A68?style=flat-square&labelColor=17323C)](#install)
[![Stack](https://img.shields.io/badge/C%2B%2B20-Qt%206%20AOT-17323C?style=flat-square&labelColor=0F2128)](#architecture)
[![MCP](https://img.shields.io/badge/MCP-127.0.0.1%20%2B%20stdio-6366F1?style=flat-square&labelColor=17323C)](#built-in-local-mcp-server)

<p>
  <strong>One fast native app. Five messengers. Built-in Local AI &amp; MCP — Noza.</strong><br>
  <sub>Pronounced <em>"Nô Gia"</em> (your digital messaging butler) · Zero Electron · GPU-accelerated via Metal &amp; Direct3D 11</sub>
</p>

<p>
  <a href="#install"><b>Download</b></a> ·
  <a href="https://tranmanhtoan.github.io/noza/#video"><b>▶ Watch 88s Video</b></a> ·
  <a href="#5-in-1-multi-platform"><b>5-in-1 Platforms</b></a> ·
  <a href="#privacy--zadark-anti-peeking"><b>ZaDark Privacy</b></a> ·
  <a href="#ai-assistant--local-mcp"><b>AI &amp; MCP</b></a> ·
  <a href="#shortcuts"><b>Shortcuts</b></a> ·
  <a href="https://tranmanhtoan.github.io/noza/"><b>Website</b></a> ·
  <a href="BRANDING.md"><b>Brand Kit</b></a> ·
  <a href="README.vi.md"><b>🇻🇳 Tiếng Việt</b></a>
</p>

</div>

---

<div align="center">
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="media/screenshots/noza-dark.png">
  <source media="(prefers-color-scheme: light)" srcset="media/screenshots/noza-light.png">
  <img src="media/screenshots/noza-dark.png" width="100%" alt="Noza native Qt 6 desktop messenger">
</picture>
<sub>Rendered directly by Noza's native Qt 6 Metal engine (<a href="tools/capture_shots.cpp"><code>capture_shots.cpp</code></a>) with synthetic data — automatically adapts to your GitHub theme.</sub>
</div>

<details>
<summary><b>📸 More Screenshots — Command Palette (⌘K) &amp; Light / Dark Modes</b></summary>
<br>
<table>
  <tr>
    <td width="50%">
      <img src="media/screenshots/noza-palette.png" alt="Noza Command Palette (Cmd+K)">
      <div align="center"><sub><b>Command Palette (⌘K / Ctrl+K)</b> — instant platform switch, <code>&gt;</code> actions &amp; <code>?</code> hybrid search</sub></div>
    </td>
    <td width="50%">
      <img src="media/screenshots/noza-light.png" alt="Noza Coastal Warm Light theme">
      <div align="center"><sub><b>Coastal Warm Light</b> — Glassmorphism, custom HEX accents &amp; 1-row / 2-row layouts</sub></div>
    </td>
  </tr>
</table>
</details>

> [!WARNING]
> **Account Safety Notice:** Noza connects to Zalo using an unofficial protocol. Zalo does not endorse third-party clients and may restrict accounts that use them. Please test with a secondary account first.

---

## Why Noza?

Most desktop messengers bundle an entire Chromium browser per app — open five of them on a 16 GB laptop and your fans sound like a jet engine. **Noza** is compiled natively in **C++20 and Qt 6 (QML AOT)**, rendering directly on **Metal** (macOS) and **Direct3D 11** (Windows). Heavy tasks like offline OCR and PDF viewing run in isolated helper processes so the UI stays crisp at 60+ FPS.

| Capability | Typical Electron Chat Apps (×5) | **Noza (Native C++20 / Qt 6)** |
| :--- | :--- | :--- |
| **Memory Footprint** | `1.5 – 3.0 GB` across separate Chromium runtimes | **`~101–105 MB`** private working set ([measurements](docs/measurements.md)) · `~80 MB` `.dmg` |
| **Multi-Platform** | 5 separate windows, 5 notification systems | **5-in-1 single window** (Zalo · Telegram · WhatsApp · LINE · MS Teams) + **1-click Teams Hibernate** |
| **Office Privacy** | Exposed screen previews & read receipts | **ZaDark Anti-Peeking (`Ctrl+Shift+H`)** hover-to-reveal blur + **Stealth Mode** + **Passcode / Hidden PIN** |
| **Pop-up Notifications** | Rigid OS banners, no burst grouping | **Controllable Floating Pop-ups** (4 corners, auto-dismiss, burst coalescing, inline quick reply) |
| **AI & Agent Control** | Cloud-only lock-in or manual copy-paste | **BYOK / Ollama Local AI** (draft-only) + **Local MCP Server (`127.0.0.1`)** with mandatory in-app approval |
| **Data Longevity** | Expired links, zero local search | **Auto-save Media + H.265 Background Shrink** · **FTS5 + Vector Search** · **E2E Encrypted Backups** |

---

## 5-in-1 Multi-Platform

Switch workspaces instantaneously from the left Navigation Rail or **`Cmd/Ctrl+K`** — every session and token is stored locally in your OS Keychain / Credential Manager.

| Platform | Engine / Architecture | Highlights |
| :--- | :--- | :--- |
| **Zalo** | Native C++ Core (Built-in) | Full chat, reactions, polls, multi-account, offline OCR, PDF viewer, Zalo PC backup import |
| **Telegram** | Bundled **`libtdjson` (TDLib C++)** | QR / Phone + OTP / 2FA auth, auto-downloaded photos & avatars, replies, read receipts, history pagination |
| **WhatsApp** | Pure-Go **`whatsmeow`** sidecar | QR pairing, persistent SQLite history cache, media upload/download, replies, typing & read receipts |
| **LINE** | Bundled **`noza-line-bridge`** sidecar | QR + 6-digit PIN auth, real-time sync, groups/contacts, replies & attachments |
| **Microsoft Teams** | **Native OS WebView** *or* **Graph API v1.0** | Zero Chromium bloat (`WKWebView` / `WebView2`), lazy-loaded, plus **1-Click Hibernate** to reclaim RAM anytime |

---

## Standout Features & Power Settings

<table>
<tr>
<td width="50%" valign="top">

### 🔒 Privacy & ZaDark Anti-Peeking
- **ZaDark Anti-Peeking (`Ctrl+Shift+H`):** Blur message previews, names, avatars, and the entire chat thread — **hover to smoothly reveal**. Fine-tune blur radius (`0–24 px`) and soft cover veil (`0–85%`).
- **Stealth Mode:** Hide *typing*, *delivered*, and *seen* status locally.
- **App Passcode Lock (`Ctrl+L`):** Lock on launch, shortcut, or idle timeout (`1–60 min`) and hide notification previews.
- **Hidden Conversations:** Protect sensitive chats behind a custom **PIN** — reopen only via Search.
- **Zero Telemetry:** No analytics, crash pings, or tracking beacons ([PRIVACY.md](PRIVACY.md)).

</td>
<td width="50%" valign="top">

### 🔔 Controllable Floating Pop-ups
- Cross-platform native floating pop-ups on **macOS & Windows**.
- Pick any of **4 screen corners**, auto-dismiss timer (`3s / 6s / 10s / Sticky`), and max visible count (`1–5`).
- **Burst Coalescing:** Group rapid incoming messages from the same chat into a single clean card.
- **Inline Quick Reply:** Reply directly inside the pop-up without switching windows.
- **Quiet Hours & Custom Sounds:** Built-in chimes, system sounds, or custom audio files + 1-click **Test Pop-up**.

</td>
</tr>
<tr>
<td width="50%" valign="top">

### ✨ Power Messaging & Deep UI
- **Undo Send (`5s / 10s / 30s`):** Hold outgoing messages briefly so mistakes never leave your machine.
- **Right-Click Translate (13 Languages):** Instant translation across VI, EN, ZH, JA, KO, TH, FR, DE, RU, and more.
- **Deep Customization:** Light / Dark / Auto themes, **Glassmorphism**, 6 accent presets + **Custom HEX**, **1-row / 2-row** bubble layouts, **Compact / Classic** composer, custom/avatar chat backgrounds, and **Remember Scroll Position**.

</td>
<td width="50%" valign="top">

### 📦 Offline Utilities & Local-First Data Vault
- **Offline OCR & Table Extraction:** Copy Vietnamese/English text and tables from chat images via bundled **PaddleOCR v5 ONNX** in a separate helper process.
- **In-App PDF Viewer:** Fast preview via isolated **PDFium** helper.
- **Auto-Save Media + H.265 Shrink:** Keep photos, videos, files, and voice notes before links expire; automatically shrink saved videos with **H.265** while plugged in.
- **E2E Encrypted Backups:** Local **`XChaCha20-Poly1305` + `Argon2id`** encryption to Folder, S3, Google Drive, or OneDrive ([docs/BACKUP.md](docs/BACKUP.md)), plus **Zalo PC backup import**.

</td>
</tr>
</table>

---

## AI Assistant & Local MCP

### Built-in AI Assistant (BYOK · Local · OpenCode)
Configure in **Settings → AI & MCP** using **ChatGPT (OpenAI)**, **Claude**, **Gemini**, **Ollama / LM Studio (100% local)**, or **OpenCode** with 1-click **Scan Available Models**.
- **Smart reply suggestions**, **draft rewriting**, and **conversation catch-up summaries** with your own custom brand voice/tone.
- **Draft-only guarantee:** AI only fills suggestions into the composer — it **never** auto-sends. API keys are encrypted in OS Keychain / Credential Manager.

### Built-in Local MCP Server
Connect **Claude Desktop**, **Cursor**, **Antigravity**, or any MCP client directly to your local Noza workspace:

- **Strict local boundary:** Streamable HTTP listens exclusively on `127.0.0.1:<port>` with a Keychain-stored Bearer Token, paired with a native CLI stdio bridge (`noza --mcp`).
- **Mandatory Human-in-the-Loop:** Read, search, and draft tools work immediately; **`send_message` always opens an in-app approval dialog** displaying caller, recipient, and exact content. Reject or timeout returns `denied`.

| MCP Tool | Access | Behavior |
| :--- | :--- | :--- |
| `list_conversations` | Read | List recent conversations and unread status |
| `get_messages` | Read | Read message history from a specific conversation |
| `search_messages` | Read | Query Noza's **Local Hybrid Semantic Search** (`FTS5` + Vector RRF) |
| `create_draft` | Local write | Place a prepared draft into the composer without sending |
| `send_message` | **Approval required** | Opens in-app confirmation modal; transmits only after your click |

<details>
<summary><b>⚡ Quick MCP Setup (Claude Desktop / Cursor / Antigravity)</b></summary>

1. Enable **Local MCP Server** in **Settings → AI & MCP** and click **Copy MCP Config JSON** (or add manually):

```json
{
  "mcpServers": {
    "noza": {
      "command": "/Applications/Noza.app/Contents/MacOS/noza",
      "args": ["--mcp"]
    }
  }
}
```
<sub>On Windows, point <code>command</code> to your installed <code>noza.exe</code>.</sub>

</details>

---

## Architecture

```mermaid
flowchart LR
    UI["Qt 6 / QML AOT UI<br/>(Metal · Direct3D 11)"] --> CORE["Noza C++20 Core"]
    CORE --> PLAT["5 Platform Adapters<br/>Zalo · Telegram TDLib · WhatsApp · LINE · Teams"]
    CORE --> DB["Local SQLite Vault<br/>FTS5 + Vector RRF · XChaCha20 Backup"]
    CORE --> HELP["Isolated Helpers<br/>PaddleOCR v5 · PDFium · H.265 Shrink"]
    CORE --> AI["AI Assistant<br/>BYOK · Ollama · OpenCode"]
    MCP["Claude / Cursor / Antigravity"] -- "127.0.0.1 + Keychain Token<br/>or noza --mcp" --> GATE["Human-in-the-Loop<br/>Approval Dialog"]
    GATE --> CORE
```

---

## Shortcuts

| macOS | Windows | Action |
| :--- | :--- | :--- |
| `Cmd+K` | `Ctrl+K` | Open **Command Palette** (fuzzy jump, `>` quick actions, `?` hybrid semantic search) |
| `Ctrl+Shift+H` | `Ctrl+Shift+H` | Toggle **ZaDark Anti-Peeking** blur mode |
| `Cmd+L` / `Ctrl+L` | `Ctrl+L` | Lock app immediately with passcode |
| `Cmd+,` | `Ctrl+,` | Open Settings |
| `Cmd+F` | `Ctrl+F` | Search inside current conversation |
| `Esc` | `Esc` | Close active modal / Command Palette |

---

## Install

Download prebuilt installers from **[GitHub Releases](https://github.com/tranmanhtoan/noza/releases)** (or latest CI artifacts in **[Actions](https://github.com/tranmanhtoan/noza/actions)**):

- **macOS (Apple Silicon):** Open `Noza-*-macos-arm64.dmg` and drag **Noza.app** into **Applications**.
  - Builds use ad-hoc signing; verify the release SHA-256 checksum first, then remove Gatekeeper quarantine if prompted:
    ```bash
    xattr -dr com.apple.quarantine /Applications/Noza.app
    ```
- **Windows (x86_64):** Run `*-setup.exe` (NSIS installer), extract the portable `*.zip`, or install via Winget once published (`winget install Noza` — see [packaging/winget/README.md](packaging/winget/README.md)).

<details>
<summary><b>🛠️ Build from Source (macOS Apple Silicon &amp; Windows MSYS2 UCRT64)</b></summary>

### macOS (Apple Silicon)
Install dependencies via Homebrew (`qt`, `openssl@3`, `ninja`, `cmake`, `pkg-config`, `zstd`, `libsodium`, `xz`, `jpeg-turbo`), then:

```bash
git clone https://github.com/tranmanhtoan/noza.git
cd noza
bash scripts/build-mac.sh
# Outputs: dist/Noza.app and dist/Noza-*-macos-arm64.dmg
```

### Windows (MSYS2 UCRT64)
```powershell
git clone https://github.com/tranmanhtoan/noza.git
cd noza
powershell -ExecutionPolicy Bypass -File .\scripts\build-win.ps1
# Outputs: dist-win/*-setup.exe and dist-win/*.zip
```

</details>

---

## Roadmap

- **v1.0 – v1.1 (Shipped):** Independent Noza identity (`dev.trantoan.noza`), macOS `.dmg` & Windows `.exe`/`.zip` CI/CD, **5-in-1 Platforms** (Zalo · Telegram TDLib · WhatsApp `whatsmeow` · LINE · MS Teams + Hibernate), **ZaDark Anti-Peeking**, Controllable Floating Pop-ups, Command Palette (`Cmd/Ctrl+K`), Local Hybrid Semantic Search (`FTS5` + Vector), **Built-in AI Assistant (BYOK/Ollama/OpenCode)**, and **Local MCP Server (Human-in-the-Loop)**.
- **v1.2 (Next):** Unified Cross-Platform Inbox & Split Triage, Personal Local CRM panel, Visual Automation Builder (Trigger → Condition → Action + Dry-run).
- **v2.0 (Optional):** Self-hostable Noza Team Server (shared CRM handover, RBAC, 24/7 webhook hub).

See [CHANGELOG.md](CHANGELOG.md), [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md), and [KORA_HANDOFF.md](KORA_HANDOFF.md) for technical details.

---

## Contributing, Code Signing & License

Issues, bug reports, and PRs are welcome in English or Vietnamese — see [CONTRIBUTING.md](CONTRIBUTING.md), [SECURITY.md](SECURITY.md), and [PRIVACY.md](PRIVACY.md).

**Code Signing:** Windows release binaries are currently **unsigned** (built transparently in GitHub Actions with published `SHA256SUMS.txt`). See our [Code Signing Policy](docs/CODE_SIGNING_POLICY.md) for our CI provenance pipeline and roadmap toward SignPath Foundation code signing.

Released under the **[MIT License](LICENSE)**. Built upon the open-source work of [Nola](https://github.com/chocodev11/nola) (`v1.9.0`) and [Zalos](https://github.com/cpfriend1721994/zalos) (`v1.7.1`). Bundled libraries are listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). All third-party product names belong to their respective owners and imply no affiliation or endorsement.

<div align="center">
  <br>
  <sub><b>One fast native app. Five messengers. Built-in Local AI &amp; MCP — Noza.</b><br>If Noza saves your RAM, consider giving the repo a ⭐!</sub>
</div>
