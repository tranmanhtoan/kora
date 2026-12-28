# Kora

**Kora** is a fast, lightweight, open-source (MIT) native desktop messenger built with **C++20 and Qt 6 (QML AOT)** for **macOS** and **Windows**.

Forked from [Nola](https://github.com/chocodev11/nola) (`v1.9.0`) and [Zalos](https://github.com/cpfriend1721994/zalos) (`v1.7.1`), Kora evolves the codebase into an **AI-ready, local-first power client** with zero Electron bloat.

> [!WARNING]
> **Account safety notice:** Kora connects to Zalo using an unofficial protocol. Zalo does not endorse third-party clients and may restrict accounts that use them. Always test with a secondary account first.

## Highlights (v1.0)

- **Ultra-lightweight Native Desktop:** C++20 + Qt 6 (Metal on macOS, Direct3D 11 on Windows), isolated helper processes for OCR and PDF viewing.
- **Controllable Floating Pop-ups:** Custom cross-platform floating notification pop-ups (macOS & Windows) with corner placement, auto-hide timeout, coalescing, and inline quick reply.
- **Command Palette (`Cmd/Ctrl+K`):** Keyboard-first switcher to jump between conversations, toggle Quiet Hours / Pop-ups / Dark Mode, or launch search instantly.
- **Local Hybrid Semantic Search:** Combines SQLite `FTS5` (accent-tolerant Vietnamese & keyword search) with local vector search (on-demand multilingual INT8 ONNX model or optional Ollama / OpenAI-compatible embeddings) via Reciprocal Rank Fusion (RRF).
- **Built-in Local MCP Server (Human-in-the-Loop):** Connects Claude Desktop, Cursor, or Antigravity to your local chat workspace via `127.0.0.1` Streamable HTTP (Keychain-backed Bearer Token) or `kora --mcp` stdio bridge. Read, search, and draft safely — **sending messages always requires explicit in-app user approval**.
- **Inherited Power Features:** Multi-account profiles, end-to-end encrypted backups (`XChaCha20-Poly1305` + `Argon2id`) to S3/Drive/OneDrive/Folder, offline OCR table extraction, in-app PDF viewer, scheduled send, undo send, and quiet hours.

## Build from Source

### macOS (Apple Silicon)
```bash
bash scripts/build-mac.sh
# Outputs: dist/Kora.app and dist/Kora-1.0.0-macos-arm64.dmg
```

### Windows (MSYS2 UCRT64)
```powershell
pwsh scripts/build-win.ps1
# Outputs: dist-win/ installer (.exe) and portable (.zip)
```

## License & Attribution

Licensed under the **MIT License** — see [LICENSE](LICENSE).
Kora builds upon the open-source work of [Nola](https://github.com/chocodev11/nola) and [Zalos](https://github.com/cpfriend1721994/zalos). Bundled components and licenses are listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
