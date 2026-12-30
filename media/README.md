# Noza Media Hub (`media/`)

Thư mục trung tâm gom toàn bộ tài nguyên hình ảnh, video, icon và banner của **Noza** để tra cứu, xem nhanh và dùng cho README, website GitHub Pages (`site/`), và bài đăng cộng đồng từ **1 chỗ duy nhất**.

## Cấu trúc thư mục

| Thư mục | Nội dung | Nguồn / Ghi chú |
| :--- | :--- | :--- |
| [`media/icons/`](icons/) | `noza.svg`, `noza-symbolic.svg`, `noza.ico`, `noza.icns`, `noza-1024.png`, `noza-512.png`, `wordmark.svg`, `wordmark-dark.svg`, `cat-hello.svg`, `cat-asleep.svg` | Bản đồng bộ từ `assets/icons/` và `assets/brand/` (chạy `bash scripts/sync-media.sh` sau khi đổi icon gốc) |
| [`media/banners/`](banners/) | `hero-banner-dark.svg`, `hero-banner-light.svg`, `hero-banner-vi-dark.svg`, `hero-banner-vi-light.svg`, `social-preview.png` | Nguồn gốc duy nhất cho `README.md`, `README.vi.md` và thẻ OpenGraph/Twitter |
| [`media/screenshots/`](screenshots/) | `noza-dark.png`, `noza-light.png`, `noza-palette.png` | Ảnh chụp thật từ bộ render Qt 6 (`tools/capture_shots.cpp`) |
| [`media/videos/`](videos/) | `noza-intro.mp4` (88s), `noza-intro-poster.jpg` | Video giới thiệu chính thức dùng cho website & YouTube |
| [`media/installer/`](installer/) | `header.bmp`, `wizard.bmp` | Bản đồng bộ từ `packaging/windows/` (ảnh bộ cài NSIS Windows) |

> **Lưu ý build:** Các đường dẫn runtime của CMake/Qt (`assets/icons/`, `assets/brand/`, `assets/banks/`, `assets/emoticons/`) và NSIS (`packaging/windows/`) vẫn được giữ nguyên để không làm gãy build macOS/Windows. GitHub Pages ([`.github/workflows/pages.yml`](../.github/workflows/pages.yml)) tự động gộp `site/` + `media/` khi deploy.

---

## Xem nhanh (Gallery)

### Banners & Social Preview
![Hero Banner Dark](banners/hero-banner-dark.svg)
![Social Preview](banners/social-preview.png)

### Screenshots
| Coastal Warm Dark | Coastal Warm Light | Command Palette (`Cmd/Ctrl+K`) |
| :---: | :---: | :---: |
| ![Dark](screenshots/noza-dark.png) | ![Light](screenshots/noza-light.png) | ![Palette](screenshots/noza-palette.png) |

### Video
- **Intro 88s:** [`videos/noza-intro.mp4`](videos/noza-intro.mp4)
- **Poster:** ![Video Poster](videos/noza-intro-poster.jpg)

### Icons & Brand
| App Icon | Symbolic | Wordmark | Mascot |
| :---: | :---: | :---: | :---: |
| <img src="icons/noza.svg" width="64" alt="Noza Icon"> | <img src="icons/noza-symbolic.svg" width="64" alt="Symbolic Icon"> | <img src="icons/wordmark.svg" height="32" alt="Wordmark"> | <img src="icons/cat-hello.svg" width="64" alt="Mascot"> |
