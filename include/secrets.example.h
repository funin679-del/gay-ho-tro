#pragma once
// MẪU CẤU HÌNH. Sao chép file này thành "secrets.h" (cùng thư mục) rồi điền thông tin.
// secrets.h đã được .gitignore chặn, KHÔNG bao giờ đưa nó lên GitHub vì chứa token.
// Để trống như dưới đây: gậy vẫn chạy bình thường nhưng không đồng bộ lên GitHub.

// Mật khẩu WiFi "GayHoTro" do gậy tự phát (tối thiểu 8 ký tự). NÊN ĐỔI trong secrets.h
#define AP_PASSWORD   "12345678"

// WiFi có Internet để gửi dữ liệu (WiFi nhà, hoặc điểm phát WiFi của điện thoại)
#define WIFI_SSID     ""
#define WIFI_PASS     ""
// Mạng thứ hai (tùy chọn). Gậy tự chọn mạng có sóng mạnh nhất. Có thể thêm mạng khác qua http://192.168.4.1/wifi
#define WIFI_SSID2    ""
#define WIFI_PASS2    ""
// Lưu ý: ESP32 chỉ bắt được WiFi băng tần 2.4 GHz

// Repo GitHub chứa trang web, ví dụ https://github.com/nguyenvana/gay-ho-tro
#define GITHUB_OWNER  ""            // ví dụ "nguyenvana"
#define GITHUB_REPO   "gay-ho-tro"
#define GITHUB_BRANCH "data"        // nhánh chứa dữ liệu (tách khỏi nhánh main chứa trang web)

// Fine-grained token: chỉ cấp cho đúng repo trên, quyền Contents: Read and write
#define GITHUB_TOKEN  ""            // ví dụ "github_pat_11ABC..."
