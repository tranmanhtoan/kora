# Privacy

Kora is a **local-first** desktop client. It has no Kora account system, no analytics, no telemetry, and no remote Kora backend.

## What stays on your machine

- **Chat cache & search index:** Stored locally in SQLite under Kora's isolated application data directory (`dev.trantoan.kora`).
- **Secrets & tokens:** Backup passphrases/keys and the local MCP Bearer Token are stored in your operating system's native secret store (**macOS Keychain** or **Windows Credential Manager**).
- **Offline OCR & PDF rendering:** Image OCR (PaddleOCR v5 ONNX) and PDF viewing (PDFium) run locally in isolated helper processes without uploading files to any third-party service.

## Network connections Kora can make

Kora only contacts external servers for features you actively sign in to or configure:

| Feature | Destination | When it connects |
|---|---|---|
| Messaging | Zalo servers (unofficial protocol) | Only when signed in to a Zalo account |
| Semantic Search (optional) | Your configured Ollama (`127.0.0.1` or custom) or OpenAI-compatible embedding endpoint | Only if you enable an external embedding provider in **Settings → AI & MCP** (default is `fts_only`, 100% offline) |
| Encrypted Backups (optional) | Local folder, S3-compatible endpoint, Google Drive, or OneDrive | Only if you configure and trigger backup sync; payloads are encrypted locally with `XChaCha20-Poly1305` + `Argon2id` before upload |
| Local MCP Server (optional) | Loopback only (`127.0.0.1:<port>`) or local CLI `stdio` (`kora --mcp`) | Never binds to external network interfaces; `send_message` always requires in-app user approval |

## Reporting issues

If you notice any unexpected network traffic or privacy issue, please report it following [SECURITY.md](SECURITY.md).
