# Noza v1.0 — Master Specification & Multi-Agent Handoff

> **Purpose:** Single source of truth for **any AI agent** (Antigravity, Claude Code, Cursor, Codex, etc.) or human engineer picking up this repository in any environment. Contains every locked-in `/grill-me` product/architecture decision, the exact delta vs. upstream Nola, current workspace state, and the step-by-step execution blueprint for **Noza v1.0**.
> **Last updated:** 2026-12-28
> **Workspace path:** `/Users/trantoan/dev/Chat`

---

## 1. Project Lineage & Current Baseline

- **Origin:** Forked from `chocodev11/nola` (`v1.9.0`, itself a hardfork of `cpfriend1721994/zalos` `v1.7.1`).
- **License & Attribution:** MIT License. Must preserve MIT attribution to **Nola** and **Zalos** in `LICENSE`, `THIRD_PARTY_NOTICES.md`, and `README.md` / `README.vi.md`.
- **Tech Stack:** C++20, Qt 6 (Qt Quick / QML with AOT compilation `ZALOS_QML_AOT`), bundled SQLite 3.55.0 (`SQLITE_ENABLE_FTS5` already enabled), vendored ONNX Runtime (`third_party/onnxruntime`) & PDFium (`third_party/pdfium`) headers, `libsodium`, `zstd`, `libcurl`.
- **Codebase Size:** ~160,275 LOC across `src/`.

### Already Completed Before This Handoff (Delta vs. Upstream Nola v1.9.0)
1. **Native macOS Platform Backend (`src/core/platform/mac/`):**
   - `secret_store.cpp` — macOS Keychain integration for E2E backup keys/tokens.
   - `system_tray.mm` — Menu Bar `NSStatusItem` + unread badge + quick menu (**compiled with `-fobjc-arc` and `SKIP_PRECOMPILE_HEADERS ON`** in `CMakeLists.txt`).
   - `file_picker.mm` — Native `NSOpenPanel` / `NSSavePanel` (**also `-fobjc-arc` + `SKIP_PRECOMPILE_HEADERS ON`**).
   - `theme_system.cpp`, `print_portal.cpp`, `background_portal.cpp`, `media_controls.cpp`, `browser_session_reader.cpp`, `vulkan_probe.cpp`.
   - Default renderer on macOS: **Metal** (`src/core/platform/render_profile.cpp`); dynamic `libcurl.4.dylib` loader (`src/core/network/curl_runtime.cpp`).
2. **Controllable Floating Pop-up Notification System (Cross-platform macOS & Windows):**
   - Core: `src/core/platform/popup_notifications.h`, `src/core/platform/popup_notifications.cpp`, wired into `src/core/platform/desktop_notifications.cpp` and `src/core/platform/qml_singletons.h`.
   - UI: `NotificationPopupHost.qml` mounted in `src/qml/Main.qml` + full controls in `src/qml/settings/SettingsNotificationsTab.qml` (enable/disable, corner position, auto-hide timeout, max visible popups, coalescing, inline quick reply, "Test Pop-up" button).
3. **Build Scripts Added:**
   - `scripts/build-mac.sh` — builds native Apple Silicon binary + packages `.app` + ad-hoc `codesign`. (Verified building & launching cleanly at ~54 MB; currently still named `Nola.app`.)
   - `scripts/build-win.ps1` — MSYS2 UCRT64 release build + NSIS installer & portable zip script.
4. **Initial Noza SVG Brand Assets Created (Just Added, Not Yet Wired Into CMake/QML):**
   - `assets/icons/noza.svg` — Indigo–Violet (`#5B5CE6` → `#8B5CF6`) geometric `K` squircle icon.
   - `assets/icons/noza-symbolic.svg` — Monochrome geometric `K` tray/menu bar icon.
   - `assets/brand/wordmark.svg` & `assets/brand/wordmark-dark.svg` — Updated to **Noza** wordmark.

---

## 2. Locked-In Decisions (`/grill-me` Spec)

All design decisions below were explicitly confirmed by the user. **Do not reverse or deviate from them without asking.**

| Dimension | Locked-In Decision |
| :--- | :--- |
| **Product Positioning** | **Open-source community product** (public-ready branding, docs, clean MIT attribution, automated GitHub Actions CI/CD producing `.dmg` for macOS and `.exe`/`.zip` for Windows). |
| **App Name & Identity** | **Noza** — `APP_NAME="Noza"`, `APP_ASCII_NAME="Noza"`, `APP_SLUG="noza"`, `APP_ID="dev.trantoan.noza"`, Version `1.0.0`. Completely isolated local data, settings, Keychain namespace, and backup folders (must NOT collide with Nola/Zalos). |
| **Visual Identity** | Minimalist modern **Indigo–Violet (`#5B5CE6` → `#8B5CF6`)** geometric `K` icon optimized for macOS squircle & Windows `.ico`. Default accent in `ThemeManager` updated to Indigo/Violet (`#5B5CE6`), keeping full light/dark + user-customizable accent support. |
| **v1.0 Release Scope** | **"AI-Ready Power Client" (`F1–F4 + F8 + F9`)**: Keep battle-tested Zalo core for v1.0, differentiate immediately via independent brand/packaging, Command Palette (`Cmd/Ctrl+K`), macOS polish, **Local Hybrid Semantic Search (`F8`)**, and **Built-in Local MCP Server (`F9`)**. |
| **Deferred Scope (v1.1+ / v2.0)** | **2-Layer Roadmap (Open-source Local-First Core + Optional Team Server later):**<br>• **v1.1 (Desktop Solo Pro — Local-First):** `F10` **AI Assistant (BYOK: OpenAI / Claude / Gemini / Ollama / OpenCode + Auto-detect installed/free models)** — smart reply suggestions, draft rewrite, catch-up summary; `F11` Personal CRM panel (contact profile + care history in local SQLite); POS/Bank lookup plugins (SePay, Casso, KiotViet, Sapo, Haravan, Nhanh.vn, Pancake POS).<br>• **v1.2 (Automation & Multi-platform):** Visual Automation Builder (drag-and-drop Trigger → Condition → Action + Dry-run simulation), `F5` (`IMessengerAdapter`), `F6` (Telegram `TDLib`), `F7` (Unified Inbox).<br>• **v2.0 (Optional Noza Team Server — Self-host / SaaS):** Shared CRM & handover history across staff, Task assignment & RBAC permissions, bulk staff import from Excel, 24/7 Webhook Hub for POS/Banks, and 24/7 background automation. |
| **MCP Server (`F9`) Architecture** | **Dual transport:** (1) Local Streamable HTTP (`127.0.0.1:<port>`) with **Bearer Token stored in Keychain** (toggleable in Settings → *AI & MCP*), AND (2) CLI `stdio` bridge (`noza --mcp`) forwarding to the running Noza instance. |
| **MCP Server (`F9`) Safety Model** | **Read + Search + Draft by default.** Any `send_message` tool invocation **MUST trigger an in-app Human-in-the-Loop approval dialog** (`McpApprovalDialog.qml`) displaying recipient, message content, and caller; transmit only on explicit user approval (return `denied` on reject/timeout). |
| **Hybrid Search (`F8`) Strategy** | **SQLite `FTS5` + local vector index (`sqlite-vec` or cosine BLOB index in SQLite) + RRF fusion.** Embedding model: **On-demand download** of multilingual INT8 ONNX model (Vietnamese + English, SHA-256 verified) when user enables Semantic Search, keeping `.dmg`/`.exe` lightweight (~55–70 MB); background indexing in helper/worker thread; instant `FTS5` fallback before download. **Also support optional Ollama / OpenAI-compatible embedding endpoint** in Settings. |
| **Repo & Packaging Policy** | Develop directly in `/Users/trantoan/dev/Chat`. Initialize a **clean standalone Git repo** for Noza (currently `0 commits`, all files untracked). Keep `ZALOS_WITH_CALLS=OFF` by default on macOS & Windows for lightweight builds. macOS distribution must run `macdeployqt` (self-contained `.app`) and package `.dmg`. |
| **Execution Cadence** | Run continuously through **3 Milestones (M1 → M2 → M3)** with build & smoke-test verification at each milestone. |

---

## 3. Exact Gaps Between Current Code & Locked-In Spec

All **Milestone 1 (`F1`, `F2`, `F4`)**, **Milestone 2 (`F3`)**, and **Milestone 3 (`F8`, `F9`)** core items are now implemented and verified on macOS Apple Silicon:
- **Remaining follow-ups (optional polish / v1.1+):**
  - Run Windows CI (`scripts/build-win.ps1` / GitHub Actions `windows-latest`) on a Windows runner to verify the NSIS installer & `.zip` with Noza branding.
  - Optional: add on-demand ONNX Runtime embedding model downloader UI inside `SettingsAiMcpTab.qml` (currently `FTS5` + `Ollama` + `OpenAI-compatible` embeddings + RRF Hybrid Search are fully wired and working).
  - Deferred to **v1.1+**: `F5` (`IMessengerAdapter`), `F6` (Telegram `TDLib`), `F7` (Unified Inbox), `F10–F12`.

---

## 4. Implementation Blueprint (Milestones M1 → M3)

### Milestone 1: Independent Noza Identity, Packaging & macOS Polish (`F1` + `F2` + `F4`)
- [x] **F1.1 — Generate Icons:** Rendered `assets/icons/noza.svg` into `assets/icons/noza.icns` and `assets/icons/noza.ico`.
- [x] **F1.2 — Update Build & Identity:** Updated `CMakeLists.txt` (`project(noza VERSION 1.0.0)`, `APP_NAME "Noza"`, `APP_SLUG "noza"`, `APP_ID "dev.trantoan.noza"`), `ThemeManager` default accent to Indigo–Violet (`#5B5CE6`), user-facing strings across 50 files, `README.md`, `README.vi.md`, `.gitignore`.
- [x] **F4 — macOS Native Polish:** Implemented macOS LaunchAgent Login Item (`~/Library/LaunchAgents/dev.trantoan.noza.plist`) in `src/core/platform/mac/background_portal.cpp` and standard shortcuts (`Cmd+K`, `Cmd+,`) in `src/qml/Main.qml`.
- [x] **F2 — Self-Contained macOS `.app`/`.dmg` & CI/CD:** Updated `scripts/build-mac.sh` (`macdeployqt` + ad-hoc `codesign` + `.dmg`) and `.github/workflows/ci.yml` + `release.yml` for macOS & Windows.
- [x] **M1 Verification:** Compiled `build-mac/noza`, packaged and signed `dist/Noza.app`.

### Milestone 2: Command Palette (`F3`)
- [x] **F3.1 — QML Command Palette (`src/qml/modals/CommandPalette.qml`):** `Cmd/Ctrl+K` overlay with fuzzy conversation jump, `>` quick actions (theme, floating pop-ups, test pop-up, anti-peeking, settings, AI & MCP), and `?` inline Hybrid Search.
- [x] **F3.2 — Wired into `src/qml/Main.qml` and `CMakeLists.txt`.**

### Milestone 3: Local Hybrid Semantic Search (`F8`) & Built-in Local MCP Server (`F9`)
- [x] **F8 — Local Hybrid Semantic Search (`src/core/search/semantic_search.*`):** Registered `SemanticSearch` QML singleton; SQLite `FTS5` + `noza_embeddings` cosine vector scan + Reciprocal Rank Fusion (RRF); supports `fts_only`, `ollama`, and `openai_compat` endpoints with background indexing.
- [x] **F9 — Built-in Local MCP Server (`src/core/mcp/mcp_server.*`, `mcp_stdio_bridge.*`):**
  - Strictly binds `127.0.0.1:<port>` with Keychain-stored Bearer Token (`SecretStore`).
  - CLI stdio bridge via `noza --mcp` handled early in `src/main.cpp`.
  - Exposes `list_conversations`, `get_messages`, `search_messages`, `create_draft`, and Human-in-the-Loop `send_message` gated by `src/qml/modals/McpApprovalDialog.qml`.
  - Settings UI added in `src/qml/settings/SettingsAiMcpTab.qml` (`AI & MCP` tab in `SettingsModal.qml`).

### Milestone 4: Multi-Platform Connections (Zalo · Telegram · WhatsApp · LINE · MS Teams)
- [x] **Phase 1 — `IMessengerAdapter` Foundation, `PlatformManager`, & Independent Workspaces:**
  - `src/core/platforms/messenger_adapter.*`, `sidecar_protocol.*`, `telegram_adapter.*`, `sidecar_adapter.*`, `teams_adapter.*`, `platform_manager.*`.
  - Dynamic `libtdjson` TDLib adapter (Keychain `api_hash`, Phone/OTP/2FA/QR auth, chat sync, send/receive) + JSON-RPC 2.0 `SidecarBridge` for WhatsApp (`noza-whatsapp-bridge` / `whatsmeow`) and LINE (`noza-line-bridge`) + native C++/Qt **MS Teams** (`TeamsAdapter`, Microsoft Graph API v1.0 + OAuth 2.0 Device Code Flow + Keychain refresh token).
  - Independent workspace switcher on `NavigationRail.qml`, native two-pane `src/qml/platforms/PlatformWorkspace.qml`, `SettingsConnectionsTab.qml`, and `PopupNotifications` quick-reply wiring.
- [x] **Phase 2 — Telegram TDLib Bundling & Full Feature Parity:** Bundled `libtdjson.dylib` (+ OpenSSL 4 deps with rewritten `@executable_path/../Frameworks/` rpaths) in `scripts/build-mac.sh`; added auto-download for photos & avatars (`updateFile`), `sendAttachment` (photo/video/document via `ZFilePicker`), reply-to messages, read receipts (`viewMessages`), typing indicators (`updateChatAction`), older history pagination (`loadOlderMessages`), and send confirmation (`updateMessageSendSucceeded`/`Failed`).
- [x] **Phase 3 — WhatsApp Go `whatsmeow` Sidecar (`bridges/whatsapp/` → `noza-whatsapp-bridge`):** Standalone pure-Go (`CGO_ENABLED=0`, `modernc.org/sqlite`) binary (~17 MB) speaking Noza's JSON-RPC 2.0 stdio protocol with QR pairing, persistent SQLite history/contacts/groups cache, incoming image download, attachment upload, reply-to, typing presence, and read receipts; bundled into `Noza.app/Contents/Helpers/`.
- [x] **Phase 4 — LINE Sidecar (`bridges/line/` → `noza-line-bridge`):** `@evex-dev/linejs` sidecar speaking Noza's JSON-RPC 2.0 stdio protocol with QR + 6-digit PIN auth, persistent `FileStorage` + token session, contacts/groups sync, real-time `listen()`, history fetch, replies, attachment upload, and read receipts; bundled into `Noza.app/Contents/Helpers/` & `Contents/Resources/bridges/line/`.

---

## 5. Critical Engineering Invariants & Pitfalls (Read Before Editing)

1. **macOS Objective-C++ ARC Requirement:** Any `.mm` file in `CMakeLists.txt` (`src/core/platform/mac/system_tray.mm`, `file_picker.mm`) **MUST** keep `COMPILE_OPTIONS "-fobjc-arc"` and `SKIP_PRECOMPILE_HEADERS ON`. Without `-fobjc-arc`, `NSStatusItem` crashes with `EXC_BAD_ACCESS` on autorelease pool drain.
2. **macOS Code Signing After `strip`:** Always run `codesign --force --deep --sign - "${APP_BUNDLE}"` as the final step of `scripts/build-mac.sh` (Apple Silicon refuses to launch binaries with invalidated signatures).
3. **Keep Internal Namespace Stable:** Keep `namespace Zalos` and QML module URI `Zalos` internally unless strictly necessary — rebranding is controlled cleanly via `APP_NAME`/`APP_SLUG`/`APP_ID` in `CMakeLists.txt` + `app_identity.h.in` + user-facing strings/assets. Renaming C++ namespaces touches 300+ files for zero user value.
4. **Never Bypass Human-in-the-Loop for MCP `send_message`:** Always bind MCP server to `127.0.0.1` only, require Keychain Bearer Token, and gate `send_message` behind explicit UI confirmation.
5. **Respect `.gitignore`:** Ensure `build-mac/`, `build-win/`, `dist/`, `dist-win/` are gitignored before the initial commit.

---

## 6. Quick Start Commands for Incoming Agents

```bash
# 1. Inspect current workspace & git status
cd /Users/trantoan/dev/Chat && git status -s

# 2. Verify remaining hardcoded Nola references
grep -rn "chocodev11\|Nola" src/ CMakeLists.txt scripts/build-mac.sh | head -n 40

# 3. Build & package on macOS (Apple Silicon, Qt 6 via Homebrew)
bash scripts/build-mac.sh

# 4. Launch built app on macOS
open dist/Noza.app   # (currently dist/Nola.app until M1 completes)
```
