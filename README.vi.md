<div align="center">

<img src="assets/icons/kora.svg" width="96" alt="Logo Kora">

# Kora

**Ứng dụng nhắn tin desktop bản địa siêu nhẹ, ưu tiên cục bộ cho macOS và Windows.<br>Không Electron. Mượt mà cho nhắn tin hằng ngày, sẵn công cụ AI &amp; MCP khi bạn cần.**

[![Build](https://github.com/tranmanhtoan/kora/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/tranmanhtoan/kora/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-e09a78)](LICENSE)
![Platforms](https://img.shields.io/badge/macOS%20%7C%20Windows-native-17323c)
![Stack](https://img.shields.io/badge/C%2B%2B20-Qt%206-17323c)
![MCP](https://img.shields.io/badge/MCP-127.0.0.1%20%2B%20stdio-2b7a68)

[Cài đặt](#cài-đặt) · [Tính năng](#tính-năng) · [AI &amp; MCP](#ai-và-công-cụ-nâng-cao) · [Phím tắt](#phím-tắt) · [Quyền riêng tư](PRIVACY.md) · [Đóng góp](CONTRIBUTING.md) · [English](README.md)

</div>

<img src="docs/media/kora-dark.png" width="100%" alt="Giao diện Kora ở chế độ Coastal Warm Dark">

<div align="center"><sub>Chụp trực tiếp từ bộ dựng hình Qt 6 Metal của chính Kora — xem thêm <a href="#command-palette">Command Palette</a> và <a href="#tối-ưu-bản-địa-macos-và-windows">Chế độ Sáng</a> bên dưới.</sub></div>

> [!WARNING]
> **Lưu ý an toàn tài khoản:** Kora kết nối Zalo qua giao thức không chính thức. Zalo không hỗ trợ ứng dụng bên thứ ba và có thể hạn chế tài khoản sử dụng. Nên thử nghiệm trước bằng tài khoản phụ.

## Tại sao lại là Kora?

Phần lớn ứng dụng nhắn tin desktop hiện nay đều đóng gói cả một trình duyệt Chromium. Kora được viết bằng **C++20 và Qt 6 (QML AOT)**, dựng hình trực tiếp qua **Metal** trên macOS và **Direct3D 11** trên Windows — hoàn toàn không có Electron hay web view. Các tác vụ nặng như OCR và xem PDF được tách sang tiến trình phụ để cửa sổ chính luôn nhẹ và mượt.

- **Tốn ít tài nguyên:** Gói cài đặt `.dmg` khép kín trên macOS khoảng ~80 MB; bài đo `ram_probe` (bản Debug trên Windows) giữ mức **101–105 MB** private working set khi chờ và cuộn 3.000 tin nhắn ([chi tiết phép đo](docs/measurements.md)).
- **Local-first & tách biệt hoàn toàn:** Kora có định danh riêng (`dev.trantoan.kora`), cơ sở dữ liệu SQLite riêng, mục Keychain/Credential Manager và thư mục sao lưu riêng — không xung đột với Nola hay Zalos.
- **Sẵn sàng cho AI nhưng bạn vẫn nắm toàn quyền:** Tìm kiếm lai cục bộ và MCP Server tích hợp trên `127.0.0.1` giúp các trợ lý AI đọc, tìm và soạn nháp an toàn, còn mọi lệnh gửi tin đều bắt buộc bạn bấm duyệt trực tiếp trong ứng dụng.

## Tính năng

Mọi tính năng nâng cao đều gọn gàng trong Cài đặt — không làm rối giao diện nếu bạn không bật.

|  |  |
|---|---|
| **Hằng ngày** | [Pop-up nổi kiểm soát được](#pop-up-nổi-kiểm-soát-được) · [Đa tài khoản &amp; Giờ yên tĩnh](#đa-tài-khoản-và-giờ-yên-tĩnh) · [Tối ưu bản địa macOS &amp; Windows](#tối-ưu-bản-địa-macos-và-windows) |
| **AI &amp; công cụ nâng cao** | [Command Palette (`Cmd/Ctrl+K`)](#command-palette) · [Tìm kiếm lai ngữ nghĩa cục bộ](#tìm-kiếm-lai-ngữ-nghĩa-cục-bộ) · [Local MCP Server tích hợp](#local-mcp-server-tích-hợp) |
| **Sao lưu, OCR &amp; tài liệu** | [Sao lưu mã hóa đầu cuối (E2E)](#sao-lưu-mã-hóa-đầu-cuối) · [OCR &amp; trích xuất bảng offline](#ocr-và-trích-xuất-bảng-offline) · [Xem PDF trong ứng dụng](#xem-pdf-trong-ứng-dụng) |
| **Phím tắt, riêng tư &amp; an toàn** | [Phím tắt](#phím-tắt) · [Quyền riêng tư &amp; bảo mật](#quyền-riêng-tư-và-bảo-mật) |

### Hằng ngày

#### Pop-up nổi kiểm soát được

- Hệ thống pop-up thông báo tùy chỉnh hoạt động đồng nhất trên cả macOS và Windows.
- Tùy chọn góc hiển thị, thời gian tự ẩn, số pop-up tối đa và gom tin nhắn cùng hội thoại.
- Trả lời nhanh ngay trên pop-up không cần chuyển cửa sổ, kèm nút **Thử Pop-up** ngay trong Cài đặt.

#### Đa tài khoản và Giờ yên tĩnh

- Chuyển nhanh giữa nhiều tài khoản với hồ sơ dữ liệu tách biệt.
- **Giờ yên tĩnh** giúp chặn làm phiền theo khung giờ; **Hẹn giờ gửi** và **Hoàn tác gửi** giúp kiểm soát tin nhắn tốt hơn.
- Chế độ **Chống nhìn trộm** ẩn nội dung xem trước khi chia sẻ màn hình.

#### Tối ưu bản địa macOS và Windows

<img src="docs/media/kora-light.png" width="100%" alt="Giao diện Kora ở chế độ Coastal Warm Light">

- **macOS (Apple Silicon):** Dựng hình Metal, lưu khóa bằng macOS Keychain, icon thanh menu `NSStatusItem` kèm số tin chưa đọc, hộp thoại tệp native `NSOpenPanel`/`NSSavePanel`, tự khởi động qua LaunchAgent và phím tắt chuẩn macOS (`Cmd+K`, `Cmd+,`).
- **Windows (x86_64):** Dựng hình Direct3D 11, Windows Credential Manager, có cả bộ cài NSIS (`.exe`) và bản chạy ngay (`.zip`).

### AI và công cụ nâng cao

#### Command Palette

<img src="docs/media/kora-palette.png" width="100%" alt="Command Palette của Kora">

Nhấn **`Cmd+K`** (macOS) hoặc **`Ctrl+K`** (Windows) ở bất kỳ đâu trong Kora:

- **Chuyển nhanh** tới bất kỳ hội thoại nào bằng tìm kiếm mờ (fuzzy search).
- Gõ tiền tố **`>`** để chạy nhanh lệnh (đổi Sáng/Tối, bật/tắt Pop-up nổi, Thử Pop-up, Giờ yên tĩnh, Chống nhìn trộm, Cài đặt, AI &amp; MCP).
- Gõ tiền tố **`?`** để chạy **Tìm kiếm lai ngữ nghĩa cục bộ** ngay lập tức.

#### Tìm kiếm lai ngữ nghĩa cục bộ

- Kết hợp SQLite **`FTS5`** (tìm từ khóa tiếng Việt không dấu/có dấu tức thì) với **chỉ mục vector cục bộ** qua thuật toán **Reciprocal Rank Fusion (RRF)**.
- Chạy ngay không cần cấu hình ở chế độ `fts_only`, hoặc kết nối endpoint embedding cục bộ (**Ollama** / **OpenAI-compatible**) trong **Cài đặt → AI &amp; MCP** để tìm kiếm theo ngữ nghĩa.
- Đánh chỉ mục chạy nền ở luồng riêng, không gây giật lag khi gõ hay cuộn.

#### Local MCP Server tích hợp

Kết nối trực tiếp **Claude Desktop**, **Cursor**, **Antigravity** hoặc bất kỳ MCP client nào vào lịch sử chat cục bộ của bạn:

- **Hai kênh kết nối:** Streamable HTTP chỉ lắng nghe trên `127.0.0.1:<port>` (xác thực bằng Bearer Token lưu trong Keychain) **và** cầu nối CLI stdio (`kora --mcp`) chuyển tiếp tới tiến trình Kora đang chạy.
- **Human-in-the-Loop bắt buộc:** Các công cụ đọc, tìm và soạn nháp hoạt động ngay; riêng **`send_message` luôn mở hộp thoại xác nhận trong ứng dụng** hiển thị rõ ứng dụng gọi, người nhận và nội dung tin nhắn. Không bao giờ tự gửi khi chưa có cái bấm duyệt của bạn.

| Công cụ MCP | Quyền | Hành vi |
|---|---|---|
| `list_conversations` | Đọc | Liệt kê danh sách hội thoại gần đây và trạng thái chưa đọc |
| `get_messages` | Đọc | Đọc tin nhắn trong một hội thoại cụ thể |
| `search_messages` | Đọc | Truy vấn hệ thống Tìm kiếm lai cục bộ (`FTS5` + Vector) |
| `create_draft` | Ghi (cục bộ) | Tạo bản nháp trong khung soạn thảo, không tự gửi |
| `send_message` | **Bắt buộc duyệt** | Mở hộp thoại xác nhận trong app; trả `denied` nếu từ chối hoặc quá hạn |

### Sao lưu, OCR và tài liệu

#### Sao lưu mã hóa đầu cuối

- Mã hóa lịch sử chat ngay trên máy bằng **`XChaCha20-Poly1305`** và dẫn xuất khóa **`Argon2id`** trước khi đồng bộ.
- Hỗ trợ lưu ra thư mục cục bộ, S3-compatible, Google Drive hoặc OneDrive ([chi tiết](docs/BACKUP.md)).

#### OCR và trích xuất bảng offline

- Chép chữ tiếng Việt/tiếng Anh và trích xuất bảng dữ liệu trực tiếp từ ảnh trong chat qua tiến trình phụ tách biệt.
- Chạy hoàn toàn offline với model PaddleOCR v5 ONNX tích hợp sẵn.

#### Xem PDF trong ứng dụng

- Xem nhanh tệp PDF đính kèm ngay trong Kora bằng tiến trình PDFium riêng mà không cần mở phần mềm ngoài.

### Phím tắt, riêng tư và an toàn

#### Phím tắt

| macOS | Windows | Chức năng |
|---|---|---|
| `Cmd+K` | `Ctrl+K` | Mở Command Palette (chuyển chat, `>` lệnh nhanh, `?` tìm ngữ nghĩa) |
| `Cmd+,` | `Ctrl+,` | Mở Cài đặt |
| `Cmd+F` | `Ctrl+F` | Tìm trong hội thoại hiện tại |
| `Esc` | `Esc` | Đóng hộp thoại / Command Palette |

#### Quyền riêng tư và bảo mật

- **Không telemetry:** Kora không gửi dữ liệu phân tích, theo dõi hay báo cáo ngầm. Danh sách đầy đủ các kết nối mạng có trong [PRIVACY.md](PRIVACY.md).
- **Lưu khóa bằng kho bảo mật hệ điều hành:** Khóa sao lưu và MCP Bearer Token được lưu trong macOS Keychain / Windows Credential Manager.
- **MCP chỉ chạy nội bộ:** Không bao giờ mở ra `0.0.0.0` và không bao giờ bỏ qua bước bấm duyệt khi gọi `send_message`. Xem [SECURITY.md](SECURITY.md) để báo lỗi bảo mật.

### Về các hình ảnh này

Toàn bộ ảnh chụp ở trên được dựng trực tiếp bởi chính bộ render Qt 6 Metal của Kora thông qua [`tools/capture_shots.cpp`](tools/capture_shots.cpp) với dữ liệu hội thoại mẫu — không phải mockup vẽ tay.

## Cài đặt

Tải bản mới nhất tại [Releases](https://github.com/tranmanhtoan/kora/releases) (hoặc bản build tự động trong mục [Actions](https://github.com/tranmanhtoan/kora/actions)):

- **macOS (Apple Silicon):** Mở `Kora-*-macos-arm64.dmg` và kéo **Kora.app** vào thư mục **Applications**.
  - Bản build dùng ad-hoc signing nên Gatekeeper có thể cảnh báo ở lần mở đầu tiên. Kiểm tra mã SHA-256 trước, sau đó gỡ cờ quarantine nếu cần:
    ```bash
    xattr -dr com.apple.quarantine /Applications/Kora.app
    ```
- **Windows (x86_64):** Chạy `*-setup.exe` (bộ cài NSIS), giải nén bản portable `*.zip`, hoặc cài qua Winget sau khi đã phát hành (`winget install TranManhToan.Kora`; xem [packaging/winget/README.md](packaging/winget/README.md)).
  - Bộ cài chưa ký chứng chỉ số nên Windows SmartScreen có thể hiện cảnh báo nhà phát hành không xác định. Hãy đối chiếu SHA-256 trên trang release trước khi chạy.

## Tự biên dịch

### macOS (Apple Silicon)

Cài các thư viện qua Homebrew (`qt`, `openssl@3`, `ninja`, `cmake`, `pkg-config`, `zstd`, `libsodium`, `xz`, `jpeg-turbo`), sau đó chạy:

```bash
git clone https://github.com/tranmanhtoan/kora.git
cd kora
bash scripts/build-mac.sh
# Xuất ra: dist/Kora.app và dist/Kora-1.0.0-macos-arm64.dmg
```

### Windows (MSYS2 UCRT64)

```powershell
git clone https://github.com/tranmanhtoan/kora.git
cd kora
powershell -ExecutionPolicy Bypass -File .\scripts\build-win.ps1
# Hoặc với PowerShell 7: pwsh scripts/build-win.ps1
# Xuất ra: dist-win/*-setup.exe và dist-win/*.zip
```

## Đóng góp

Các báo cáo lỗi từ nhiều cấu hình macOS và Windows khác nhau rất hữu ích. Đọc [CONTRIBUTING.md](CONTRIBUTING.md) và [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) trước khi gửi PR. Issue và PR đều được chào đón bằng tiếng Việt hoặc tiếng Anh.

### Lộ trình

- **v1.0 (Hiện tại):** Định danh độc lập Kora, CI/CD tự động build `.dmg` & `.exe`/`.zip`, Pop-up nổi kiểm soát được, Command Palette (`Cmd/Ctrl+K`), Tìm kiếm lai ngữ nghĩa cục bộ, Local MCP Server (Human-in-the-Loop)
- **v1.1+:** Kiến trúc `IMessengerAdapter` tách rời, hỗ trợ Telegram bản địa (`TDLib`), Hộp thư hợp nhất (Unified Inbox)
- **v2.0:** Tóm tắt tin chưa đọc bằng AI cục bộ, Mini-CRM cá nhân & gộp danh bạ, Workflow Hooks (xuất Notion / Sheets)

Xem [CHANGELOG.md](CHANGELOG.md) cho lịch sử thay đổi và [KORA_HANDOFF.md](KORA_HANDOFF.md) cho đặc tả kiến trúc v1.0.

## Giấy phép và ghi nguồn

Kora phát hành theo [giấy phép MIT](LICENSE).

Kora kế thừa từ mã nguồn mở [Nola](https://github.com/chocodev11/nola) (`v1.9.0`) và [Zalos](https://github.com/cpfriend1721994/zalos) (`v1.7.1`). Chi tiết các thư viện đi kèm xem tại [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Tên thương hiệu thuộc sở hữu của các bên liên quan và không hàm ý liên kết hay chứng thực.
