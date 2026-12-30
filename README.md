# Gậy hỗ trợ người khiếm thị

ESP32 đọc 2 cảm biến siêu âm HC-SR04 và 1 cảm biến quang GY-53-L1X. Khi một trong ba cảm biến thấy vật cản gần hơn 30 cm thì động cơ rung chạy. Gậy đếm số lần phát hiện vật cản trong từng khoảng 5 phút và gửi số liệu lên GitHub. Trang web trên GitHub Pages hiển thị thống kê và cho tải file Excel ở bất cứ đâu, kể cả trên điện thoại.

## Cấu trúc

Project dùng **VS Code + PlatformIO**.

| Đường dẫn | Nội dung |
|---|---|
| `platformio.ini` | Cấu hình board ESP32 cho PlatformIO |
| `src/main.cpp` | Chương trình ESP32 |
| `include/web_page.h` | Trang web chạy trên gậy (http://192.168.4.1), dùng được khi không có Internet |
| `include/github_sync.h` | Gửi dữ liệu lên GitHub |
| `include/secrets.example.h` | Mẫu cấu hình WiFi và GitHub |
| `docs/index.html` | Trang web trên GitHub Pages |

Dữ liệu nằm ở nhánh `data`, tách khỏi nhánh `main` chứa mã nguồn và trang web:

```
data/
  status.json                 trạng thái mới nhất của gậy
  data/2026-12-20/thongke.csv số lần phát hiện vật cản của từng 5 phút trong ngày
  data/2026-12-20/100500.csv  khoảng cách 3 cảm biến mỗi giây, khoảng 5 phút bắt đầu lúc 10:05:00
```

## Cài đặt (làm 1 lần)

### 0. Chuẩn bị VS Code
1. Cài extension **PlatformIO IDE**. Khi mở thư mục này, VS Code sẽ gợi ý cài. Chờ PlatformIO cài xong rồi khởi động lại VS Code.
2. Cài **Git for Windows** (https://git-scm.com/download/win), rồi khởi động lại VS Code.

### 1. Đưa lên GitHub và bật GitHub Pages
1. Trong VS Code, mở tab **Source Control** (Ctrl+Shift+G), bấm **Publish to GitHub**, đăng nhập GitHub và chọn **Publish to GitHub public repository**. Đặt tên repo, ví dụ `gay-ho-tro`. Bản miễn phí của GitHub Pages yêu cầu repo public.
2. Trước khi bấm publish, kiểm tra danh sách file: **không được có `include/secrets.h`**.
3. Vào **Settings → Pages**. Ở mục *Build and deployment*, chọn *Deploy from a branch*, nhánh `main`, thư mục `/docs`, rồi bấm Save.
4. Sau 1–2 phút, trang web chạy tại `https://<tên-tài-khoản>.github.io/gay-ho-tro/`.

### 2. Tạo nhánh `data`
Trên trang repo, bấm vào nút chọn nhánh (đang ghi `main`), gõ `data`, rồi chọn **Create branch data from main**.

### 3. Tạo token cho ESP32
1. Vào **Settings** của tài khoản (không phải của repo), chọn **Developer settings → Personal access tokens → Fine-grained tokens → Generate new token**.
2. *Repository access*: chọn **Only select repositories**, chọn repo `gay-ho-tro`.
3. *Permissions*: chọn **Contents: Read and write**.
4. Đặt thời hạn (ví dụ 1 năm), tạo token rồi sao chép lại. Chuỗi token bắt đầu bằng `github_pat_`.

### 4. Cấu hình và nạp code cho ESP32
1. Sao chép `include/secrets.example.h` thành `include/secrets.h`.
2. Điền vào `secrets.h`: mật khẩu mới cho WiFi "GayHoTro" của gậy (`AP_PASSWORD`, nên đổi khỏi `12345678`), tên và mật khẩu WiFi có Internet (WiFi nhà hoặc điểm phát WiFi của điện thoại), tên tài khoản GitHub, tên repo và token.
3. Cắm ESP32 vào máy tính. Ở thanh trạng thái dưới cùng của VS Code, bấm **✓ (Build)** để biên dịch, rồi bấm **→ (Upload)** để nạp. Không cần cài thêm thư viện.
4. Bấm **biểu tượng phích cắm (Serial Monitor)** để xem các dòng `GitHub: da gui ...`.

Nếu upload báo không tìm thấy cổng COM, cài driver USB cho mạch: CP210x hoặc CH340, tùy loại chip in trên mạch ESP32.

**Mang gậy sang chỗ có WiFi khác:** không cần sửa code. Dùng điện thoại kết nối WiFi "GayHoTro" của gậy, mở **http://192.168.4.1/wifi**, bấm **Quét mạng WiFi**, chọn mạng, nhập mật khẩu rồi bấm **Lưu và kết nối**. Gậy nhớ tối đa 5 mạng (cộng với mạng trong `secrets.h`) và tự kết nối vào mạng có sóng mạnh nhất. ESP32 chỉ dùng được WiFi băng tần **2.4 GHz**.

### 5. Sửa code sau này
Sửa xong thì vào **Source Control**, nhập nội dung thay đổi, bấm **Commit** rồi **Sync Changes** để đưa lên GitHub. Nếu bạn sửa `docs/index.html`, trang GitHub Pages sẽ tự cập nhật sau 1–2 phút.

## Hoạt động

- Hết mỗi 5 phút, gậy đưa dữ liệu vào hàng chờ. Khoảng 30 giây sau, nếu có Internet, dữ liệu được gửi lên GitHub.
- Mất Internet thì dữ liệu được giữ trên gậy và gửi bù khi có mạng lại. Nếu mất mạng lâu đến mức bộ nhớ gần đầy, dữ liệu khoảng cách cũ nhất sẽ bị bỏ, còn thống kê 5 phút vẫn được giữ.
- Gậy lấy giờ chuẩn qua Internet. Nếu không có Internet, mở trang http://192.168.4.1 trên điện thoại để gậy lấy giờ từ điện thoại. Khi gậy chưa có giờ thật, dữ liệu không được gửi lên GitHub nhưng vẫn lưu trên gậy.
- Trang GitHub Pages có thể hiện dữ liệu chậm vài phút, vì GitHub lưu đệm file.

## Lưu ý

- **Không đưa `secrets.h` lên GitHub.** File `.gitignore` đã chặn sẵn. Nếu lỡ đưa lên, vào GitHub xóa token đó ngay rồi tạo token mới.
- **Dữ liệu là công khai.** Repo public nên ai có đường dẫn cũng xem được dữ liệu khoảng cách và thống kê. Dữ liệu không có vị trí hay thông tin cá nhân.
- **ESP32 không kiểm tra chứng chỉ HTTPS** (`setInsecure`). Kết nối vẫn được mã hóa, nhưng ai giả mạo được mạng WiFi mà gậy đang dùng có thể lấy được token. Vì vậy token chỉ được cấp quyền cho đúng 1 repo.
- **Dung lượng repo tăng nhanh.** Gửi dữ liệu từng giây tốn khoảng 4 MB mỗi ngày gậy hoạt động liên tục. Nếu chỉ cần thống kê, đặt `UPLOAD_RAW_DATA = false` trong `src/main.cpp`.
- **Trang web bị giới hạn lượt truy cập.** Trang dùng GitHub API không đăng nhập, giới hạn 60 lần mỗi giờ cho mỗi mạng. Mở trang và tải Excel bình thường chỉ tốn vài lần.
