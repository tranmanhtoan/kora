# Privacy

Noza is a **local-first** desktop client. It has no Noza account system, no analytics, no telemetry, and no remote Noza backend.

## What stays on your machine

- **Chat cache & search index:** Stored locally in SQLite under Noza's isolated application data directory (`dev.trantoan.noza`).
- **Secrets & tokens:** Backup passphrases/keys and the local MCP Bearer Token are stored in your operating system's native secret store (**macOS Keychain** or **Windows Credential Manager**).
- **Offline OCR & PDF rendering:** Image OCR (PaddleOCR v5 ONNX) and PDF viewing (PDFium) run locally in isolated helper processes without uploading files to any third-party service.

## Network connections Noza can make

Noza only contacts external servers for features you actively sign in to or configure:

| Feature | Destination | When it connects |
|---|---|---|
| Messaging | Zalo, Telegram (TDLib), WhatsApp (`whatsmeow`), LINE, or Microsoft Teams (`WebView2`/`WKWebView` or Graph API) | Only for platforms where you actively sign in |
| Location Previews (optional) | OpenStreetMap tile servers | Only when viewing a shared location pin in chat |
| AI Assistant & Semantic Search (optional) | Your configured Ollama (`127.0.0.1` or custom), OpenAI, Anthropic, Gemini, or OpenCode endpoint | Only if you enable an AI or external embedding provider in **Settings → AI & MCP** (default search is `fts_only`, 100% offline) |
| Encrypted Backups (optional) | Local folder, S3-compatible endpoint, Google Drive, or OneDrive | Only if you configure and trigger backup sync; payloads are encrypted locally with `XChaCha20-Poly1305` + `Argon2id` before upload |
| Local MCP Server (optional) | Loopback only (`127.0.0.1:<port>`) or local CLI `stdio` (`noza --mcp`) | Never binds to external network interfaces; `send_message` always requires in-app user approval |

## Reporting issues

If you notice any unexpected network traffic or privacy issue, please report it following [SECURITY.md](SECURITY.md).
