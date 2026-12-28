# Kora

**Kora** là ứng dụng nhắn tin desktop bản địa siêu nhẹ, mã nguồn mở (**MIT**), viết bằng **C++20 và Qt 6 (QML AOT)** cho **macOS** và **Windows**.

Được phát triển từ nền tảng [Nola](https://github.com/chocodev11/nola) (`v1.9.0`) và [Zalos](https://github.com/cpfriend1721994/zalos) (`v1.7.1`), Kora định vị là một **AI-ready power client (Local-First)** không dùng Electron.

> [!WARNING]
> **Lưu ý an toàn tài khoản:** Kora kết nối Zalo qua giao thức không chính thức. Zalo không hỗ trợ ứng dụng bên thứ ba và có thể hạn chế tài khoản sử dụng. Nên thử nghiệm trước bằng tài khoản phụ.

## Tính năng nổi bật (v1.0)

- **Native siêu nhẹ:** C++20 + Qt 6 (Metal trên macOS, Direct3D 11 trên Windows), tách tiến trình phụ cho OCR và xem PDF.
- **Pop-up nổi kiểm soát được:** Hệ thống pop-up thông báo tùy chỉnh cho cả macOS & Windows (chọn góc màn hình, thời gian ẩn, gom tin nhắn, trả lời nhanh ngay trên pop-up).
- **Command Palette (`Cmd/Ctrl+K`):** Chuyển hội thoại, bật/tắt Giờ yên tĩnh, Pop-up nổi, giao diện Sáng/Tối và tìm kiếm tức thì hoàn toàn bằng bàn phím.
- **Tìm kiếm lai ngữ nghĩa cục bộ (Local Hybrid Semantic Search):** Kết hợp SQLite `FTS5` và tìm kiếm vector cục bộ (tải model ONNX INT8 đa ngôn ngữ theo yêu cầu hoặc dùng Ollama / OpenAI-compatible endpoint) theo thuật toán RRF.
- **Built-in Local MCP Server (Human-in-the-Loop):** Kết nối trực tiếp Claude Desktop, Cursor hoặc Antigravity với lịch sử chat qua `127.0.0.1` (Bearer Token lưu trong Keychain) hoặc cầu nối `kora --mcp` (stdio). Mặc định chỉ Đọc/Tìm/Soạn nháp — **mọi lệnh gửi tin đều bắt buộc người dùng bấm duyệt trong ứng dụng**.
- **Kế thừa đầy đủ tiện ích cốt lõi:** Đa tài khoản, sao lưu mã hóa đầu cuối E2E (`XChaCha20-Poly1305` + `Argon2id`), OCR chép chữ & bảng từ ảnh, xem PDF trong app, hẹn giờ gửi, hoàn tác gửi, giờ yên tĩnh.

## Tự biên dịch

### macOS (Apple Silicon)
```bash
bash scripts/build-mac.sh
# Xuất ra: dist/Kora.app và dist/Kora-1.0.0-macos-arm64.dmg
```

### Windows (MSYS2 UCRT64)
```powershell
pwsh scripts/build-win.ps1
# Xuất ra: bộ cài .exe và bản giải nén .zip trong dist-win/
```

## Giấy phép & Ghi nguồn

Phát hành theo giấy phép **MIT** — xem [LICENSE](LICENSE).
Kora kế thừa từ mã nguồn mở [Nola](https://github.com/chocodev11/nola) và [Zalos](https://github.com/cpfriend1721994/zalos). Chi tiết các thư viện đi kèm xem tại [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
