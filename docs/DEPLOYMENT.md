# Triển khai Nola trong công ty

Tài liệu cho người quản trị máy. Phần tiếng Anh ngắn ở cuối.

## Cài đặt không hỏi

Bộ cài Windows là NSIS và cài **cho từng người dùng**, vào `%LOCALAPPDATA%\Programs\Nola`, không cần quyền quản trị.
Không có chế độ cài chung cho cả máy.

    Nola-<phiên bản>-windows-x86_64-setup.exe /S

| Tham số | Tác dụng |
| :--- | :--- |
| `/S` | Không hiện cửa sổ |
| `/NOSHORTCUTS` | Không tạo lối tắt |
| `/D=<thư mục>` | Đổi thư mục cài; phải đứng cuối dòng, không đặt trong dấu ngoặc kép |
| `uninstall.exe /S` | Gỡ không hỏi, giữ tin nhắn và cài đặt |
| `uninstall.exe /S /DELETEDATA` | Gỡ và xóa cả dữ liệu trên máy |

Nếu Nola đang chạy, bộ cài dừng với mã thoát `3`. Bộ cài không tự đóng ứng dụng.

### Intune và GPO

Vì bộ cài ghi vào hồ sơ của người đang chạy nó (tệp, lối tắt, mục gỡ cài đặt trong `HKCU`), hãy chạy trong ngữ cảnh
**người dùng**: Intune đặt *Install behavior* là *User*; GPO dùng script đăng nhập của người dùng. Chạy bằng tài khoản
SYSTEM sẽ cài vào hồ sơ của SYSTEM và người dùng không thấy gì.

Script đăng nhập mẫu, chỉ cài khi chưa có:

    if (-not (Test-Path "$env:LOCALAPPDATA\Programs\Nola\nola.exe")) {
        Start-Process "\\may-chu\phanmem\Nola-1.9.0-windows-x86_64-setup.exe" -ArgumentList "/S" -Wait
    }

Nếu cài vào thư mục mà người dùng không ghi được (bằng `/D=`), Nola không tự cập nhật được ở đó: hãy bật
`UpdatesDisabled` và tự triển khai bản mới.

## Chính sách

Windows đọc `HKLM\Software\Policies\Nola`, rồi `HKCU\Software\Policies\Nola` cho những khóa máy chưa đặt. Linux đọc
`/etc/nola/policy.json` (mẫu: [`packaging/common/policy.json`](../packaging/common/policy.json), bỏ những khóa không
cần). Nola đọc chính sách lúc khởi động. Chính sách luôn thắng lựa chọn của người dùng; dòng bị khóa trong Cài đặt có
biểu tượng ổ khóa và chữ "Do tổ chức của bạn quản lý".

Với Group Policy, chép `packaging/windows/policy/Nola.admx` vào `PolicyDefinitions`, và hai thư mục `vi-VN`, `en-US`
cạnh nó. Với Intune, nạp ba tệp đó ở *Import ADMX*, hoặc đặt khóa registry bằng script.

Giá trị bật/tắt là DWORD `1`/`0`, số là DWORD, còn lại là chuỗi (REG_SZ).

| Khóa | Kiểu | Ý nghĩa |
| :--- | :--- | :--- |
| `UpdatesDisabled` | bật/tắt | Không tải, không mời cài bản mới |
| `UpdatePinnedVersion` | chuỗi | Cập nhật tối đa tới phiên bản này |
| `UpdateDelayDays` | số | Hoãn mời cập nhật từng này ngày kể từ khi máy thấy bản mới |
| `NotificationPreview` | bật/tắt | Thông báo có hiện nội dung tin không |
| `AppLockRequired` | bật/tắt | Phải đặt mã khóa, không gỡ được |
| `AppLockMinutes` | số | Tự khóa sau số phút không dùng máy, `0` là không |
| `Autostart` | bật/tắt | Khởi động cùng máy |
| `ScreenRecordingAllowed` | bật/tắt | Quay màn hình |
| `CopyTextAllowed` | bật/tắt | Chọn và sao chép chữ trong tin nhắn, ảnh và PDF |
| `MassSendAllowed` | bật/tắt | Gửi hàng loạt |
| `MultipleAccountsAllowed` | bật/tắt | Nhiều tài khoản |
| `DownloadFolder` | chuỗi | Thư mục tải về, dùng được `%BIEN%` |
| `Proxy` | chuỗi | `direct`, `http://máy:cổng` hoặc `socks5://máy:cổng` |
| `BackupStoreKinds` | chuỗi | Nơi sao lưu được phép, ví dụ `s3,folder` (`s3`, `folder`, `drive`, `onedrive`) |
| `BackupS3Endpoint`, `BackupS3Region`, `BackupS3Bucket`, `BackupS3Prefix` | chuỗi | Cố định kho S3 |
| `BackupRequired` | bật/tắt | Bắt buộc cài sao lưu |

Giữ cả công ty ở một phiên bản: đặt `UpdatePinnedVersion`. Muốn thử trước trên vài máy: đặt `UpdateDelayDays` cho
những máy còn lại. Nola vẫn tải danh sách phiên bản để nhận lệnh tắt khẩn các chức năng hỏng, kể cả khi đã tắt cập
nhật.

## Giới hạn cần biết

- Nola không có màn hình để quản trị viên đọc tin nhắn, không giữ khóa khôi phục thay người dùng và không gửi dữ liệu
  đo đạc về đâu.
- Cấm sao chép chỉ áp dụng trong giao diện Nola. Nó không ngăn chụp màn hình, chụp bằng điện thoại hay mở tệp đã tải,
  nên không thay cho công cụ chống lộ dữ liệu.
- `Proxy` không áp dụng cho cuộc gọi.
- Chính sách nằm trong registry của máy: người có quyền quản trị trên máy sửa được.
- Khi cần hỗ trợ, người dùng vào *Cài đặt → Giới thiệu → Xuất gói chẩn đoán*. Gói gồm thông tin phiên bản, trạng thái
  chính sách và nhật ký đã lọc; không có nội dung tin nhắn, tên hay mã định danh, và được cho xem trước khi lưu.

## English

The Windows installer is per user (`/S` for silent, `/D=` last and unquoted to change the folder); run it in the user
context from Intune or a logon script, not as SYSTEM. Exit code `3` means Nola is running. Policies are read at start
from `HKLM` then `HKCU` under `Software\Policies\Nola` (Linux: `/etc/nola/policy.json`); ADMX and `vi-VN`/`en-US` ADML
files are in `packaging/windows/policy`. Booleans are DWORD `1`/`0`. Blocking copy only covers Nola's own interface,
the proxy does not cover calls, and there is no admin message access, escrowed recovery key or telemetry.
