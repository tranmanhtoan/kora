# AGENTS.md — Kora Desktop Client

> **Mandatory First Read:** Before making any architectural or product changes, read [`KORA_HANDOFF.md`](./KORA_HANDOFF.md) in full. It holds the locked-in v1.0 product specification, `/grill-me` decisions, current workspace deltas, and the 3-milestone implementation blueprint.

## Project Identity
- **App Name:** `Kora` (`dev.trantoan.kora`, slug `kora`, version `1.0.0`)
- **Positioning:** Open-source (MIT), native C++20 / Qt 6 (QML AOT) local-first desktop messenger for macOS & Windows — AI-ready power client with controllable floating pop-ups, Command Palette (`Cmd/Ctrl+K`), Local Hybrid Semantic Search (`FTS5` + vector/ONNX), and Built-in Local MCP Server (Human-in-the-Loop).
- **Lineage:** Forked from `chocodev11/nola` (`v1.9.0`) / `Zalos` (`v1.7.1`). Always preserve MIT attribution in `LICENSE` and `THIRD_PARTY_NOTICES.md`.

## Non-Negotiable Rules
1. **Follow `KORA_HANDOFF.md` Scope:** v1.0 = `F1` (Full Rebrand/Isolation) + `F2` (Self-contained macOS `.dmg` & Windows CI/CD) + `F3` (Command Palette) + `F4` (macOS Polish) + `F8` (Local Hybrid Semantic Search) + `F9` (Built-in Local MCP Server). Keep `F5–F7` (Telegram TDLib / Unified Inbox) and `F10–F12` deferred to v1.1+, while keeping new modules decoupled from `ZaloClient`.
2. **macOS `.mm` Build Invariant:** Keep `-fobjc-arc` and `SKIP_PRECOMPILE_HEADERS ON` on all Objective-C++ files in `CMakeLists.txt`, and run `codesign --force --deep --sign -` after `strip` / `macdeployqt`.
3. **MCP Security Invariant:** Local MCP server binds strictly to `127.0.0.1`, authenticates with a Keychain-stored Bearer Token, supports `kora --mcp` stdio bridge, and **always requires in-app user approval** for `send_message`.
4. **Do Not Rename Internal `Zalos::` C++ Namespaces:** Rebrand via `CMakeLists.txt` (`APP_NAME`/`APP_SLUG`/`APP_ID`), `src/core/app_identity.h.in`, assets, and user-facing strings.
5. **Keep `KORA_HANDOFF.md` Updated:** After completing each milestone (`M1`, `M2`, `M3`), check off completed items and update the "Current Baseline / Gaps" section in `KORA_HANDOFF.md`.

## Build & Verify
- **macOS (Apple Silicon):** `bash scripts/build-mac.sh`
- **Windows (MSYS2 UCRT64):** `pwsh scripts/build-win.ps1`
