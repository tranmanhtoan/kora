<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="media/banners/hero-banner-vi-dark.svg">
  <source media="(prefers-color-scheme: light)" srcset="media/banners/hero-banner-vi-light.svg">
  <img src="media/banners/hero-banner-vi-dark.svg" width="100%" alt="Noza (Nô Gia) — Gia nô tin nhắn & AI của bạn">
</picture>

<br>

[![Build](https://img.shields.io/github/actions/workflow/status/tranmanhtoan/noza/ci.yml?branch=main&style=flat-square&logo=githubactions&logoColor=F7EEE7&label=CI&color=2B7A68&labelColor=17323C)](https://github.com/tranmanhtoan/noza/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/tranmanhtoan/noza?include_prereleases&style=flat-square&label=Phiên%20bản&color=F4B79C&labelColor=17323C)](https://github.com/tranmanhtoan/noza/releases)
[![License: MIT](https://img.shields.io/badge/Giấy%20phép-MIT-F4B79C?style=flat-square&labelColor=17323C)](LICENSE)
[![Platforms](https://img.shields.io/badge/macOS%20%7C%20Windows-Native-2B7A68?style=flat-square&labelColor=17323C)](#cài-đặt)
[![Stack](https://img.shields.io/badge/C%2B%2B20-Qt%206%20AOT-17323C?style=flat-square&labelColor=0F2128)](#kiến-trúc)
[![MCP](https://img.shields.io/badge/MCP-127.0.0.1%20%2B%20stdio-6366F1?style=flat-square&labelColor=17323C)](#local-mcp-server-tích-hợp)

<p>
  <strong>Noza (đọc là <em>"Nô Gia"</em>) — Gia nô tin nhắn &amp; AI của bạn.</strong><br>
  <sub>App chat Electron ăn RAM như ăn gỏi? Đuổi việc hết, gọi Noza lên hầu!</sub>
</p>

<p>
  <a href="#cài-đặt"><b>Tải về</b></a> ·
  <a href="https://tranmanhtoan.github.io/noza/#video"><b>▶ Xem Video 88s</b></a> ·
  <a href="#5-nền-tảng-trong-1-cửa-sổ"><b>5 trong 1</b></a> ·
  <a href="#riêng-tư--chống-nhìn-trộm-zadark"><b>Chống nhìn trộm</b></a> ·
  <a href="#trợ-lý-ai--local-mcp"><b>AI &amp; MCP</b></a> ·
  <a href="#phím-tắt"><b>Phím tắt</b></a> ·
  <a href="https://tranmanhtoan.github.io/noza/"><b>Trang chủ</b></a> ·
  <a href="BRANDING.md"><b>Brand Kit</b></a> ·
  <a href="README.md"><b>🇺🇸 English</b></a>
</p>

</div>

---

<div align="center">
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="media/screenshots/noza-dark.png">
  <source media="(prefers-color-scheme: light)" srcset="media/screenshots/noza-light.png">
  <img src="media/screenshots/noza-dark.png" width="100%" alt="Giao diện Noza Qt 6 bản địa">
</picture>
<sub>Chụp trực tiếp từ bộ dựng hình Qt 6 Metal của chính Noza (<a href="tools/capture_shots.cpp"><code>capture_shots.cpp</code></a>) với dữ liệu mẫu — tự động đổi Sáng/Tối theo giao diện GitHub của bạn.</sub>
</div>

<details>
<summary><b>📸 Xem thêm ảnh giao diện — Command Palette (⌘K) &amp; Chế độ Sáng</b></summary>
<br>
<table>
  <tr>
    <td width="50%">
      <img src="media/screenshots/noza-palette.png" alt="Command Palette của Noza (Cmd+K)">
      <div align="center"><sub><b>Command Palette (⌘K / Ctrl+K)</b> — chuyển 5 nền tảng, gõ <code>&gt;</code> chạy lệnh nhanh &amp; <code>?</code> tìm ngữ nghĩa</sub></div>
    </td>
    <td width="50%">
      <img src="media/screenshots/noza-light.png" alt="Giao diện Sáng của Noza">
      <div align="center"><sub><b>Coastal Warm Light</b> — Kính mờ Glassmorphism, màu HEX tùy chọn &amp; bố cục 1 hàng / 2 hàng</sub></div>
    </td>
  </tr>
</table>
</details>

> [!WARNING]
> **Lưu ý an toàn tài khoản:** Noza kết nối Zalo qua giao thức không chính thức. Zalo không hỗ trợ ứng dụng bên thứ ba và có thể hạn chế tài khoản sử dụng. Nên thử nghiệm trước bằng tài khoản phụ.

---

## Tại sao lại là Noza?

Máy 16 GB mà mở Zalo, Teams, Telegram đã quạt kêu như máy bay? Phần lớn ứng dụng nhắn tin desktop hiện nay đều nhồi nguyên một trình duyệt Chromium vào mỗi app. **Noza** được viết hoàn toàn bằng **C++20 và Qt 6 (QML AOT)**, dựng hình trực tiếp qua **Metal** (macOS) và **Direct3D 11** (Windows). Các tác vụ nặng như OCR offline và xem PDF chạy ở tiến trình phụ tách biệt để cửa sổ chính luôn nhẹ và mượt.

| Tiêu chí | 5 App Electron rời rạc | **Noza (Native C++20 / Qt 6)** |
| :--- | :--- | :--- |
| **Mức chiếm RAM** | `1.5 – 3.0 GB` cho 5 nhân Chromium | **`~101–105 MB`** private working set ([chi tiết đo](docs/measurements.md)) · `.dmg` chỉ `~80 MB` |
| **Đa nền tảng** | 5 cửa sổ, 5 kiểu thông báo rời rạc | **5 trong 1 duy nhất** (Zalo · Telegram · WhatsApp · LINE · MS Teams) + **Ngủ đông Teams** |
| **Riêng tư nơi công sở** | Lộ tin nhắn khi chia sẻ màn hình / có người đi qua | **Chống nhìn trộm ZaDark (`Ctrl+Shift+H`)** rê chuột mở mờ + **Ẩn đang soạn / đã xem** + **Khóa PIN** |
| **Thông báo Pop-up** | Cứng nhắc, hay bị dội thông báo liên tục | **Pop-up nổi kiểm soát toàn diện** (4 góc, tự ẩn, gom tin dồn, trả lời thẳng ngay trên pop-up) |
| **AI & Tích hợp Agent** | Phải copy-paste thủ công, phụ thuộc đám mây | **Trợ lý AI (BYOK / Ollama cục bộ)** chỉ điền nháp + **Local MCP (`127.0.0.1`)** luôn hỏi duyệt |
| **Lưu trữ lâu dài** | Hết hạn link ảnh/file, khó tìm lại tin cũ | **Tự lưu media + Nén H.265 khi cắm sạc** · **Tìm lai FTS5 + Vector** · **Sao lưu mã hóa E2E** |

---

## 5 nền tảng trong 1 cửa sổ

Chuyển đổi tức thì qua thanh điều hướng bên trái hoặc **`Cmd/Ctrl+K`**. Mọi phiên đăng nhập và khóa bảo mật được lưu cục bộ trong macOS Keychain / Windows Credential Manager.

| Nền tảng | Kiến trúc tích hợp | Điểm nổi bật |
| :--- | :--- | :--- |
| **Zalo** | Native C++ Core (Tích hợp sẵn) | Đầy đủ tính năng, đa tài khoản, OCR offline, xem PDF trong app, nhập sao lưu từ Zalo PC |
| **Telegram** | Thư viện **`libtdjson` (TDLib C++)** | Đăng nhập QR / SĐT + OTP / 2FA, tự tải ảnh & avatar, trả lời trích dẫn, tải lịch sử cũ |
| **WhatsApp** | Cầu nối Go **`whatsmeow`** | Quét QR nhanh, bộ nhớ đệm SQLite cục bộ, gửi/nhận tệp & ảnh, trạng thái đã xem |
| **LINE** | Cầu nối **`noza-line-bridge`** | Đăng nhập QR + PIN 6 số, đồng bộ nhóm/danh bạ và tin nhắn thời gian thực |
| **Microsoft Teams** | **WebView gốc hệ điều hành** *hoặc* **Graph API** | Không cài thêm Chromium (`WKWebView` / `WebView2`), chỉ tải khi mở + nút **Ngủ đông** giải phóng RAM tức thì |

---

## Tính năng & Cài đặt đắt giá

<table>
<tr>
<td width="50%" valign="top">

### 🔒 Riêng tư & Chống nhìn trộm (ZaDark)
- **Chống nhìn trộm (`Ctrl+Shift+H`):** Làm mờ dòng xem trước, tên, ảnh đại diện và toàn bộ khung chat — **rê chuột tới đâu hiện rõ tới đó**. Tùy chỉnh độ mờ (`0–24 px`) và lớp phủ dịu mắt (`0–85%`).
- **Chế độ tàng hình:** Ẩn trạng thái *đang soạn tin*, *đã nhận* và *đã xem* ngay trên máy.
- **Khóa ứng dụng (`Ctrl+L`):** Tự khóa khi mở app hoặc lúc rảnh (`1–60 phút`), ẩn nội dung thông báo.
- **Trò chuyện ẩn bằng mã PIN:** Giấu hội thoại nhạy cảm khỏi danh sách chính, chỉ mở lại bằng mã PIN trong ô tìm kiếm.
- **Không telemetry:** Tuyệt đối không theo dõi hay gửi báo cáo ngầm ([PRIVACY.md](PRIVACY.md)).

</td>
<td width="50%" valign="top">

### 🔔 Pop-up nổi kiểm soát toàn diện
- Hoạt động đồng nhất trên cả **macOS & Windows**.
- Tùy chọn **4 góc màn hình**, thời gian tự ẩn (`3s / 6s / 10s / Giữ mãi`) và số pop-up tối đa (`1–5`).
- **Gom tin nhắn dồn:** Tự động gom nhiều tin nhắn liên tiếp cùng hội thoại cho gọn màn hình.
- **Trả lời nhanh ngay trên pop-up:** Gõ và gửi ngay mà không cần chuyển cửa sổ.
- **Giờ yên tĩnh & Âm báo riêng:** Chọn âm thanh có sẵn, âm hệ thống hoặc tệp tùy chỉnh + nút **Thử Pop-up ngay**.

</td>
</tr>
<tr>
<td width="50%" valign="top">

### ✨ Cài đặt nhắn tin & Giao diện sâu
- **Hoãn gửi để hoàn tác (`5s / 10s / 30s`):** Lỡ gửi nhầm vẫn kịp bấm Hoàn tác trước khi tin rời khỏi máy.
- **Dịch tin nhắn 13 ngôn ngữ:** Nhấn chuột phải để dịch nhanh giữa Tiếng Việt, Anh, Trung, Nhật, Hàn, Thái, Pháp, Đức, Nga...
- **Tùy biến giao diện sâu:** Sáng / Tối / Tự động, hiệu ứng **Kính mờ (Glassmorphism)**, 6 bảng màu + **mã HEX tự chọn**, bố cục **1 hàng / 2 hàng**, ô soạn **Gọn / Cổ điển**, hình nền theo ảnh đại diện và **nhớ vị trí đang đọc**.

</td>
<td width="50%" valign="top">

### 📦 Tiện ích Offline & Kho dữ liệu bền vững
- **OCR & Trích xuất bảng offline:** Chép chữ tiếng Việt/Anh và bảng dữ liệu từ ảnh bằng **PaddleOCR v5 ONNX** tách tiến trình.
- **Xem PDF ngay trong ứng dụng:** Mở nhanh bằng tiến trình **PDFium** riêng biệt.
- **Tự lưu media & Nén H.265:** Tự lưu ảnh, video, tệp, tin thoại về máy chống hết hạn link; tự nén video **H.265** chạy ngầm khi cắm sạc để tiết kiệm ổ cứng.
- **Sao lưu mã hóa E2E:** Mã hóa **`XChaCha20-Poly1305` + `Argon2id`** lên thư mục máy, S3, Google Drive hoặc OneDrive ([docs/BACKUP.md](docs/BACKUP.md)), kèm nhập sao lưu từ **Zalo PC**.

</td>
</tr>
</table>

---

## Trợ lý AI & Local MCP

### Trợ lý AI tích hợp (BYOK · Local · OpenCode)
Cấu hình ngay trong **Cài đặt → AI & MCP** với **ChatGPT (OpenAI)**, **Claude**, **Gemini**, **Ollama / LM Studio (chạy offline trên máy)** hoặc **OpenCode** kèm nút **Quét model có sẵn**.
- **Gợi ý trả lời**, **viết lại nháp**, **tóm tắt hội thoại** theo giọng điệu riêng bạn thiết lập.
- **An toàn tuyệt đối:** AI chỉ điền gợi ý vào ô soạn thảo — **không bao giờ tự gửi tin**. API Key được mã hóa cục bộ trong SecretStore / Keychain.

### Local MCP Server tích hợp
Kết nối trực tiếp **Claude Desktop**, **Cursor**, **Antigravity** hoặc bất kỳ MCP client nào vào lịch sử nhắn tin cục bộ của bạn:

- **Chỉ chạy nội bộ:** Streamable HTTP lắng nghe duy nhất trên `127.0.0.1:<port>` (Bearer Token lưu trong Keychain) + cầu nối CLI stdio (`noza --mcp`).
- **Human-in-the-Loop bắt buộc:** Các công cụ đọc, tìm và soạn nháp chạy ngay; riêng **`send_message` luôn bật hộp thoại xác nhận trong ứng dụng** hiển thị rõ ứng dụng gọi, người nhận và nội dung. Không bấm duyệt sẽ trả về `denied`.

| Công cụ MCP | Quyền | Hành vi |
| :--- | :--- | :--- |
| `list_conversations` | Đọc | Liệt kê hội thoại gần đây và số tin chưa đọc |
| `get_messages` | Đọc | Đọc tin nhắn trong một hội thoại cụ thể |
| `search_messages` | Đọc | Truy vấn hệ thống **Tìm kiếm lai ngữ nghĩa cục bộ** (`FTS5` + Vector RRF) |
| `create_draft` | Ghi cục bộ | Tạo bản nháp sẵn trong khung soạn tin, không tự gửi |
| `send_message` | **Bắt buộc duyệt** | Mở hộp thoại xác nhận trong app; chỉ gửi khi bạn bấm Duyệt |

<details>
<summary><b>⚡ Cấu hình nhanh MCP cho Claude Desktop / Cursor / Antigravity</b></summary>

1. Bật **Local MCP Server** trong **Cài đặt → AI & MCP** rồi nhấn **Chép cấu hình MCP JSON** (hoặc dán đoạn sau):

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
<sub>Trên Windows, trỏ <code>command</code> tới đường dẫn tệp <code>noza.exe</code> đã cài.</sub>

</details>

---

## Kiến trúc

```mermaid
flowchart LR
    UI["Giao diện Qt 6 / QML AOT<br/>(Metal · Direct3D 11)"] --> CORE["Nhân Noza C++20"]
    CORE --> PLAT["5 Bộ chuyển đổi nền tảng<br/>Zalo · Telegram TDLib · WhatsApp · LINE · Teams"]
    CORE --> DB["Kho SQLite cục bộ<br/>FTS5 + Vector RRF · Sao lưu XChaCha20"]
    CORE --> HELP["Tiến trình phụ tách biệt<br/>PaddleOCR v5 · PDFium · Nén H.265"]
    CORE --> AI["Trợ lý AI<br/>BYOK · Ollama · OpenCode"]
    MCP["Claude / Cursor / Antigravity"] -- "127.0.0.1 + Keychain Token<br/>hoặc noza --mcp" --> GATE["Hộp thoại duyệt gửi<br/>(Human-in-the-Loop)"]
    GATE --> CORE
```

---

## Phím tắt

| macOS | Windows | Chức năng |
| :--- | :--- | :--- |
| `Cmd+K` | `Ctrl+K` | Mở **Command Palette** (chuyển chat, `>` lệnh nhanh, `?` tìm lai ngữ nghĩa) |
| `Ctrl+Shift+H` | `Ctrl+Shift+H` | Bật/tắt nhanh chế độ **Chống nhìn trộm (ZaDark)** |
| `Cmd+L` / `Ctrl+L` | `Ctrl+L` | Khóa ứng dụng ngay bằng mã khóa |
| `Cmd+,` | `Ctrl+,` | Mở Cài đặt |
| `Cmd+F` | `Ctrl+F` | Tìm trong hội thoại hiện tại |
| `Esc` | `Esc` | Đóng hộp thoại / Command Palette |

---

## Cài đặt

Tải bản dựng sẵn mới nhất tại **[GitHub Releases](https://github.com/tranmanhtoan/noza/releases)** (hoặc bản build CI mới nhất tại **[Actions](https://github.com/tranmanhtoan/noza/actions)**):

- **macOS (Apple Silicon):** Mở `Noza-*-macos-arm64.dmg` và kéo **Noza.app** vào thư mục **Applications**.
  - Bản dựng dùng ad-hoc signing; đối chiếu mã SHA-256 trước, sau đó gỡ cờ Gatekeeper nếu hệ thống hỏi:
    ```bash
    xattr -dr com.apple.quarantine /Applications/Noza.app
    ```
- **Windows (x86_64):** Chạy `*-setup.exe` (bộ cài NSIS), giải nén bản portable `*.zip` hoặc cài qua Winget sau khi phát hành (`winget install Noza` — xem [packaging/winget/README.md](packaging/winget/README.md)).

<details>
<summary><b>🛠️ Tự biên dịch từ mã nguồn (macOS Apple Silicon &amp; Windows MSYS2 UCRT64)</b></summary>

### macOS (Apple Silicon)
Cài thư viện qua Homebrew (`qt`, `openssl@3`, `ninja`, `cmake`, `pkg-config`, `zstd`, `libsodium`, `xz`, `jpeg-turbo`), sau đó chạy:

```bash
git clone https://github.com/tranmanhtoan/noza.git
cd noza
bash scripts/build-mac.sh
# Xuất ra: dist/Noza.app và dist/Noza-*-macos-arm64.dmg
```

### Windows (MSYS2 UCRT64)
```powershell
git clone https://github.com/tranmanhtoan/noza.git
cd noza
powershell -ExecutionPolicy Bypass -File .\scripts\build-win.ps1
# Xuất ra: dist-win/*-setup.exe và dist-win/*.zip
```

</details>

---

## Lộ trình phát triển

- **v1.0 – v1.1 (Đã hoàn thiện):** Định danh độc lập Noza (`dev.trantoan.noza`), CI/CD macOS `.dmg` & Windows `.exe`/`.zip`, **5 trong 1** (Zalo · Telegram TDLib · WhatsApp `whatsmeow` · LINE · MS Teams + Ngủ đông), **Chống nhìn trộm ZaDark**, Pop-up nổi kiểm soát được, Command Palette (`Cmd/Ctrl+K`), Tìm kiếm lai ngữ nghĩa cục bộ (`FTS5` + Vector), **Trợ lý AI (BYOK/Ollama/OpenCode)** và **Local MCP Server (Human-in-the-Loop)**.
- **v1.2 (Tiếp theo):** Hộp thư hợp nhất đa nền tảng (Unified Inbox), Mini-CRM cá nhân cục bộ, Trình tạo tự động hóa trực quan (Trigger → Condition → Action + Dry-run).
- **v2.0 (Tùy chọn):** Noza Team Server tự triển khai (chia sẻ lịch sử chăm sóc khách hàng, phân quyền RBAC, Webhook Hub 24/7).

Xem thêm [CHANGELOG.md](CHANGELOG.md), [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) và [KORA_HANDOFF.md](KORA_HANDOFF.md).

---

## Đóng góp, Ký số & Giấy phép

Mọi báo cáo lỗi, góp ý và Pull Request đều được chào đón bằng tiếng Việt hoặc tiếng Anh — xem [CONTRIBUTING.md](CONTRIBUTING.md), [SECURITY.md](SECURITY.md) và [PRIVACY.md](PRIVACY.md).

**Ký số mã nguồn (Code Signing):** Bản phát hành Windows hiện tại **chưa được ký số** (được biên dịch công khai trên GitHub Actions kèm `SHA256SUMS.txt`). Xem chi tiết quy trình build minh bạch và lộ trình ký số tại [Chính sách ký số (Code Signing Policy)](docs/CODE_SIGNING_POLICY.md).

Phát hành theo **[giấy phép MIT](LICENSE)**. Kế thừa từ mã nguồn mở [Nola](https://github.com/chocodev11/nola) (`v1.9.0`) và [Zalos](https://github.com/cpfriend1721994/zalos) (`v1.7.1`). Danh sách thư viện đi kèm xem tại [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Tên thương hiệu thuộc sở hữu của các bên liên quan và không hàm ý liên kết hay chứng thực.

<div align="center">
  <br>
  <sub><b>Mã nguồn mở, chạy local trên máy bạn, không tốn RAM — thử ngay Noza hôm nay!</b><br>Nếu Noza giúp máy bạn nhẹ hơn, hãy tặng repo một ngôi sao ⭐ nhé!</sub>
</div>
