#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <LittleFS.h>
#include <esp_task_wdt.h>
#if defined(ESP_PLATFORM)
#include <driver/gpio.h>
#endif
#include <time.h>
#include <sys/time.h>
#include <vector>
#include <algorithm>

// Thông tin WiFi + GitHub nằm trong secrets.h (KHÔNG đưa lên GitHub).
// Chưa có secrets.h thì dùng secrets.example.h: gậy vẫn chạy, chỉ không đồng bộ lên GitHub.
#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.example.h"
#endif

#include "web_page.h"
#include "wifi_page.h"
#include "github_sync.h"
#include <PubSubClient.h>
#include <Preferences.h>

// ==================== MQTT (khoảng cách trực tiếp lên trang GitHub) ====================
// Máy chủ MQTT công cộng miễn phí: ai biết tên kênh (topic) cũng xem được khoảng cách.
// Có thể đổi sang máy chủ riêng bằng cách khai báo lại các macro này trong secrets.h.
#ifndef MQTT_HOST
#define MQTT_HOST "broker.hivemq.com"
#endif
#ifndef MQTT_PORT
#define MQTT_PORT 1883
#endif
#ifndef MQTT_TOPIC
#define MQTT_TOPIC "gay-ho-tro/" GITHUB_OWNER "/live"   // trang web nghe đúng kênh này
#endif
const unsigned long MQTT_PUBLISH_MS = 1000;   // gửi khoảng cách mỗi 1 giây
const unsigned long MQTT_RETRY_MS   = 5000;   // mất kết nối: 5 giây thử lại

// ==================== ĐỊNH NGHĨA CHÂN I/O ====================
// Cảm biến siêu âm HC-SR04 #1
#define TRIG1_PIN 5
#define ECHO1_PIN 18

// Cảm biến siêu âm HC-SR04 #2
#define TRIG2_PIN 25
#define ECHO2_PIN 26

// Cảm biến quang GY-53-L1X (UART2)
#define RXD2_PIN 16    // nối với chân TX của GY-53
#define TXD2_PIN 17    // nối với chân RX của GY-53

// Ngõ ra relay điều khiển động cơ rung
#define MOTOR_PIN 23

// Nhiều module relay bán sẵn kích ở mức LOW.
// Nếu động cơ rung ngay khi vừa cấp nguồn thì đổi dòng dưới thành LOW.
#define MOTOR_ON_LEVEL  HIGH
#define MOTOR_OFF_LEVEL (!MOTOR_ON_LEVEL)

// ==================== WIFI ====================
// ESP32 luôn tự phát WiFi riêng: điện thoại kết nối vào rồi mở http://192.168.4.1
// Mật khẩu đặt trong secrets.h (AP_PASSWORD) để không bị lộ khi đưa code lên GitHub
#ifndef AP_PASSWORD
#define AP_PASSWORD "12345678"
#endif
const char *AP_SSID = "GayHoTro";
const char *AP_PASS = AP_PASSWORD;   // tối thiểu 8 ký tự
const unsigned long STA_RETRY_MS = 60000;  // mất WiFi Internet: 60 giây mới thử kết nối lại 1 lần

const long TZ_OFFSET_SEC = 7 * 3600;  // múi giờ Việt Nam (UTC+7)

// ==================== THÔNG SỐ CẢNH BÁO ====================
const float ALERT_ON_CM  = 30.0;   // dưới 30cm -> có vật cản, động cơ rung
const float ALERT_OFF_CM = 33.0;   // trên 33cm -> hết vật cản
const bool  ENABLE_FAULT_ALERT = false; // true: mất tín hiệu GY-53 -> rung 3 nhịp ngắn mỗi 5 giây (bật lại khi đã lắp GY-53)

// ==================== THÔNG SỐ ĐO / GHI DỮ LIỆU ====================
const unsigned long SR04_INTERVAL_MS  = 50;
const unsigned long SR04_TIMEOUT_US   = 25000;
const unsigned long GY53_STALE_MS     = 500;
const unsigned long BOOT_GRACE_MS     = 2000;
const unsigned long WINDOW_MS         = 5UL * 60UL * 1000UL;  // thống kê theo từng 5 phút
const unsigned long LOG_INTERVAL_MS   = 1000;    // ghi khoảng cách 3 cảm biến mỗi 1 giây
const unsigned long FLUSH_INTERVAL_MS = 10000;
const unsigned long PRINT_INTERVAL_MS = 500;
const uint32_t      WDT_TIMEOUT_MS    = 8000;
const size_t        MAX_DATA_BYTES    = 300UL * 1024UL;

// ==================== ĐỒNG BỘ GITHUB ====================
const unsigned long UPLOAD_CHECK_MS = 30000;   // 30 giây kiểm tra hàng chờ 1 lần
const unsigned long LIVE_PUSH_MS    = 60000;   // dự phòng cho MQTT: ghi khoảng cách hiện tại (live.json) lên GitHub mỗi 60 giây
const int    MAX_UPLOADS_PER_CYCLE  = 3;       // giữ dưới giới hạn của GitHub khi gửi bù dữ liệu cũ
const bool   UPLOAD_RAW_DATA        = true;    // false: chỉ gửi thống kê, không gửi khoảng cách từng giây
const size_t MAX_WINDOW_ROWS_BYTES  = 40000;
const size_t MIN_FREE_BYTES         = 150UL * 1024UL;  // bộ nhớ gần đầy -> bỏ dữ liệu chờ gửi cũ nhất

const char *DATA_FILE     = "/dulieu.csv";
const char *DATA_OLD_FILE = "/dulieu_old.csv";
const char *STATS_FILE    = "/thongke.csv";
const char *UPLOAD_DIR    = "/up";
const char *DATA_HEADER   = "thoi_gian,sr04_1_cm,sr04_2_cm,gy53_cm,vat_can,su_kien\n";
const char *STATS_HEADER  = "bat_dau,ket_thuc,tong_so_lan,so_lan_sr04_1,so_lan_sr04_2,so_lan_gy53,min_cm\n";

const float NO_ECHO = 9999.0;

// ==================== BIẾN TOÀN CỤC ====================
HardwareSerial sensorSerial(2);
WebServer server(80);

const uint8_t TRIG_PINS[2] = {TRIG1_PIN, TRIG2_PIN};
const uint8_t ECHO_PINS[2] = {ECHO1_PIN, ECHO2_PIN};

float dist_sr04[2] = {-1, -1};
float dist_gy53    = -1;
unsigned long gy53LastUpdate = 0;

float history[2][3] = {{NO_ECHO, NO_ECHO, NO_ECHO}, {NO_ECHO, NO_ECHO, NO_ECHO}};
uint8_t histIdx[2] = {0, 0};

uint8_t packet[8];
uint8_t counter = 0;

bool sensorAlert[3] = {false, false, false};
bool anyAlert = false;
bool motorState = false;
unsigned long totalEvents = 0;

unsigned long windowStart = 0;
uint16_t winTotal = 0;
uint16_t winSensor[3] = {0, 0, 0};
float winMin = -1;

String logBuffer;        // dữ liệu chờ ghi xuống flash
String windowRows;       // dữ liệu của 5 phút hiện tại, để gửi lên GitHub
unsigned long lastLogTime   = 0;
unsigned long lastFlushTime = 0;

uint8_t nextSensor = 0;
unsigned long lastSr04Time  = 0;
unsigned long lastPrintTime = 0;
bool staReported = false;
unsigned long lastStaAttempt = 0;
bool staRetryNow = true;   // true: loop() thử kết nối WiFi ngay (lúc khởi động, hoặc vừa thêm mạng mới)
String staSsid;            // mạng đang kết nối hoặc đang thử

// Các mạng WiFi thêm qua trang http://192.168.4.1/wifi, lưu trong bộ nhớ NVS (còn nguyên khi tắt nguồn, nạp lại code)
struct WifiCred { String ssid, pass; };
const size_t MAX_SAVED_WIFI = 5;
std::vector<WifiCred> savedWifi;

// Cảm biến + động cơ chạy trong tác vụ riêng (sensorTask), web/ghi file chạy trong loop().
// Khóa này bảo vệ dữ liệu dùng chung: bộ đếm 5 phút, logBuffer, windowRows.
// Chỉ khóa ở nơi gọi (loop, web handler, sensorTask), không khóa bên trong các hàm phụ.
SemaphoreHandle_t stateLock = NULL;
void lockState()   { if (stateLock) xSemaphoreTakeRecursive(stateLock, portMAX_DELAY); }
void unlockState() { if (stateLock) xSemaphoreGiveRecursive(stateLock); }

// Trạng thái đồng bộ (do tác vụ upload cập nhật, trang web local đọc)
volatile int    ghPendingCount = 0;
volatile int    ghLastCode     = 0;
volatile time_t ghLastOk       = 0;

// ==================== TIỆN ÍCH ====================
bool wifiEnabled() {
#if defined(WIFI_SSID2)
  if (strlen(WIFI_SSID2) > 0) return true;
#endif
  return strlen(WIFI_SSID) > 0 || !savedWifi.empty();
}
// Không phụ thuộc WiFi lúc khởi động: mạng có thể được thêm sau qua trang /wifi
bool githubEnabled() { return strlen(GITHUB_TOKEN) > 0 && strlen(GITHUB_OWNER) > 0; }
bool timeIsSet()     { return time(nullptr) > 1700000000; }

void setMotor(bool on) {
  if (on != motorState) {
    motorState = on;
    digitalWrite(MOTOR_PIN, on ? MOTOR_ON_LEVEL : MOTOR_OFF_LEVEL);
  }
}

// Đổi mốc millis() sang chuỗi thời gian. Chưa có giờ thật thì ghi T+hh:mm:ss từ lúc bật nguồn
void formatTime(unsigned long ms, char *out, size_t n, const char *fmt = "%Y-%m-%d %H:%M:%S") {
  if (timeIsSet()) {
    time_t t = time(nullptr) - (time_t)((long)(millis() - ms) / 1000);
    struct tm tmv;
    localtime_r(&t, &tmv);
    strftime(out, n, fmt, &tmv);
  } else {
    unsigned long s = ms / 1000;
    snprintf(out, n, "T+%02lu:%02lu:%02lu", s / 3600, (s / 60) % 60, s % 60);
  }
}

void fmtCsv(float v, char *out, size_t n) {
  if (v > 0) snprintf(out, n, "%.1f", v); else out[0] = '\0';
}

void fmtJson(float v, char *out, size_t n) {
  if (v > 0) snprintf(out, n, "%.1f", v); else snprintf(out, n, "null");
}

String readFileStr(const String &path) {
  File f = LittleFS.open(path, FILE_READ);
  if (!f) return "";
  // Đọc theo khối; không dùng readString() vì nó chờ thêm 1 giây khi tới cuối file
  String s;
  s.reserve(f.size() + 1);
  char buf[512];
  while (f.available()) {
    size_t n = f.read((uint8_t *)buf, sizeof(buf) - 1);
    if (n == 0) break;
    buf[n] = '\0';
    s += buf;
  }
  f.close();
  return s;
}

// Ghi file qua tên tạm rồi đổi tên, để tác vụ upload không bao giờ đọc phải file đang ghi dở
void writeAtomic(const String &path, const String &content) {
  String tmp = String(UPLOAD_DIR) + "/.tmp";
  File f = LittleFS.open(tmp, FILE_WRITE);
  if (!f) return;
  f.print(content);
  f.close();
  LittleFS.remove(path);
  LittleFS.rename(tmp, path);
}

// Danh sách file đang chờ gửi trong /up (đã sắp xếp theo tên = theo thời gian)
std::vector<String> listPending() {
  std::vector<String> out;
  File dir = LittleFS.open(UPLOAD_DIR);
  if (!dir || !dir.isDirectory()) return out;
  File f = dir.openNextFile();
  while (f) {
    String n = f.name();
    int slash = n.lastIndexOf('/');
    if (slash >= 0) n = n.substring(slash + 1);
    if (!f.isDirectory() && !n.startsWith(".")) out.push_back(n);
    f.close();
    f = dir.openNextFile();
  }
  dir.close();
  std::sort(out.begin(), out.end(), [](const String &a, const String &b) { return a < b; });
  return out;
}

// ==================== CẢM BIẾN SIÊU ÂM ====================
float median3(float a, float b, float c) {
  return max(min(a, b), min(max(a, b), c));
}

// Chẩn đoán HC-SR04: đếm số lần đo được / hết giờ, và chân ECHO có bị kẹt mức cao không.
// In ra Serial mỗi 2 giây khi SR04_DEBUG = true. Không ảnh hưởng đến việc đo và báo rung.
const bool SR04_DEBUG = false;
volatile uint32_t dbgOk[2] = {0, 0}, dbgTimeout[2] = {0, 0}, dbgHighBefore[2] = {0, 0}, dbgHighAfter[2] = {0, 0};
volatile unsigned long dbgLastUs[2] = {0, 0};

float readHCSR04(uint8_t trigPin, uint8_t echoPin, uint8_t idx) {
  if (digitalRead(echoPin) == HIGH) dbgHighBefore[idx]++;   // ECHO đã ở mức cao trước khi phát xung
  digitalWrite(trigPin, LOW);
  delayMicroseconds(2);
  digitalWrite(trigPin, HIGH);
  delayMicroseconds(10);
  digitalWrite(trigPin, LOW);

  unsigned long duration = pulseIn(echoPin, HIGH, SR04_TIMEOUT_US);
  if (duration == 0) {
    dbgTimeout[idx]++;
    if (digitalRead(echoPin) == HIGH) dbgHighAfter[idx]++;  // hết giờ mà ECHO vẫn mức cao
    return -1.0;
  }
  dbgOk[idx]++;
  dbgLastUs[idx] = duration;
  return (duration * 0.0343) / 2.0;
}

void measureSR04(uint8_t i) {
  float d = readHCSR04(TRIG_PINS[i], ECHO_PINS[i], i);
  history[i][histIdx[i]] = (d > 0) ? d : NO_ECHO;
  histIdx[i] = (histIdx[i] + 1) % 3;

  float m = median3(history[i][0], history[i][1], history[i][2]);
  dist_sr04[i] = (m >= NO_ECHO) ? -1.0 : m;
}

// ==================== GY-53-L1X ====================
// Gói 8 byte: 0x5A 0x5A | loại | độ dài | Dist_H | Dist_L | mode | checksum
void updateGY53() {
  while (sensorSerial.available() > 0) {
    uint8_t b = sensorSerial.read();

    if (counter < 2) {
      if (b == 0x5A) {
        packet[counter++] = b;
      } else {
        counter = 0;
      }
      continue;
    }

    packet[counter++] = b;

    if (counter == 8) {
      counter = 0;
      uint8_t sum = 0;
      for (int i = 0; i < 7; i++) {
        sum += packet[i];
      }
      if (sum == packet[7]) {
        uint16_t dist_mm = ((uint16_t)packet[4] << 8) | packet[5];
        dist_gy53 = dist_mm / 10.0;
        gy53LastUpdate = millis();
      }
    }
  }
}

bool gy53Stale() {
  return gy53LastUpdate == 0 || millis() - gy53LastUpdate > GY53_STALE_MS;
}

bool gy53Fault() {
  return millis() > BOOT_GRACE_MS && gy53Stale();
}

float getGY53() {
  return gy53Stale() ? -1.0 : dist_gy53;
}

// ==================== GHI DỮ LIỆU TRÊN GẬY ====================
void flushLog() {
  if (logBuffer.length() == 0) {
    return;
  }

  if (LittleFS.exists(DATA_FILE)) {
    File r = LittleFS.open(DATA_FILE, FILE_READ);
    size_t sz = r.size();
    r.close();
    if (sz > MAX_DATA_BYTES) {
      if (LittleFS.exists(DATA_OLD_FILE)) {
        LittleFS.remove(DATA_OLD_FILE);
      }
      LittleFS.rename(DATA_FILE, DATA_OLD_FILE);
    }
  }

  bool isNew = !LittleFS.exists(DATA_FILE);
  File f = LittleFS.open(DATA_FILE, FILE_APPEND);
  if (f) {
    if (isNew) {
      f.print(DATA_HEADER);
    }
    f.print(logBuffer);
    f.close();
  }
  logBuffer = "";
}

void addDataRow(bool isEvent) {
  char ts[24], a[12], b[12], c[12], line[96];
  formatTime(millis(), ts, sizeof(ts));
  fmtCsv(dist_sr04[0], a, sizeof(a));
  fmtCsv(dist_sr04[1], b, sizeof(b));
  fmtCsv(getGY53(), c, sizeof(c));
  snprintf(line, sizeof(line), "%s,%s,%s,%s,%d,%d\n", ts, a, b, c, anyAlert ? 1 : 0, isEvent ? 1 : 0);
  logBuffer += line;
  if (githubEnabled() && UPLOAD_RAW_DATA && windowRows.length() < MAX_WINDOW_ROWS_BYTES) {
    windowRows += line;
  }
  // Dòng sự kiện do tác vụ cảm biến ghi: không ghi flash ở đó để tác vụ cảm biến luôn nhanh
  if (!isEvent && logBuffer.length() > 4096) {
    flushLog();
  }
}

void makeStatsLine(unsigned long startMs, unsigned long endMs, char *out, size_t n) {
  char t1[24], t2[24], m[12];
  formatTime(startMs, t1, sizeof(t1));
  formatTime(endMs, t2, sizeof(t2));
  fmtCsv(winMin, m, sizeof(m));
  snprintf(out, n, "%s,%s,%u,%u,%u,%u,%s\n", t1, t2, winTotal, winSensor[0], winSensor[1], winSensor[2], m);
}

void appendStats(const char *line) {
  bool isNew = !LittleFS.exists(STATS_FILE);
  File f = LittleFS.open(STATS_FILE, FILE_APPEND);
  if (!f) {
    return;
  }
  if (isNew) {
    f.print(STATS_HEADER);
  }
  f.print(line);
  f.close();
}

// ==================== HÀNG CHỜ GỬI GITHUB ====================
// Bộ nhớ gần đầy (mất mạng lâu) -> xóa dữ liệu khoảng cách chờ gửi cũ nhất, giữ lại thống kê
bool ensureSpace() {
  std::vector<String> names = listPending();
  size_t i = 0;
  while (LittleFS.totalBytes() - LittleFS.usedBytes() < MIN_FREE_BYTES) {
    while (i < names.size() && !names[i].startsWith("w_")) i++;
    if (i >= names.size()) return false;
    LittleFS.remove(String(UPLOAD_DIR) + "/" + names[i]);
    Serial.println(">> Bo nho day: bo du lieu cho gui " + names[i]);
    i++;
  }
  return true;
}

String buildStatusJson(unsigned long startMs, unsigned long endMs) {
  char t1[24], t2[24], m[12], json[400];
  formatTime(startMs, t1, sizeof(t1));
  formatTime(endMs, t2, sizeof(t2));
  fmtJson(winMin, m, sizeof(m));
  snprintf(json, sizeof(json),
           "{\"updated\":\"%s\",\"updated_epoch\":%ld,\"threshold\":%.0f,"
           "\"window\":{\"start\":\"%s\",\"end\":\"%s\",\"total\":%u,\"s\":[%u,%u,%u],\"min\":%s},"
           "\"events_since_boot\":%lu,\"uptime_s\":%lu}\n",
           t2, (long)time(nullptr), ALERT_ON_CM, t1, t2, winTotal,
           winSensor[0], winSensor[1], winSensor[2], m, totalEvents, millis() / 1000);
  return String(json);
}

// Hết 5 phút: đưa thống kê + dữ liệu khoảng cách + trạng thái vào hàng chờ gửi
void queueGithub(unsigned long startMs, unsigned long endMs, const char *statsLine) {
  if (!githubEnabled()) {
    windowRows = "";
    return;
  }
  if (!timeIsSet()) {
    Serial.println(">> Chua co gio that -> khong gui GitHub cho 5 phut nay");
    windowRows = "";
    return;
  }

  char key[20];
  formatTime(startMs, key, sizeof(key), "%Y%m%d_%H%M%S");
  String dir = String(UPLOAD_DIR) + "/";

  bool hasSpace = ensureSpace();
  writeAtomic(dir + "s_" + key + ".csv", statsLine);
  if (UPLOAD_RAW_DATA && hasSpace && windowRows.length() > 0) {
    writeAtomic(dir + "w_" + key + ".csv", windowRows);
  }
  writeAtomic(dir + "status.json", buildStatusJson(startMs, endMs));
  windowRows = "";
}

void resetWindow(unsigned long start) {
  windowStart = start;
  winTotal = 0;
  winSensor[0] = winSensor[1] = winSensor[2] = 0;
  winMin = -1;
}

void checkWindow(unsigned long now) {
  if (now - windowStart >= WINDOW_MS) {
    unsigned long endMs = windowStart + WINDOW_MS;
    char line[128];
    makeStatsLine(windowStart, endMs, line, sizeof(line));
    flushLog();
    appendStats(line);
    queueGithub(windowStart, endMs, line);
    Serial.printf(">> THONG KE 5 PHUT: %u lan phat hien vat can\n", winTotal);
    resetWindow(endMs);
  }
}

// ==================== TÁC VỤ GỬI LÊN GITHUB (chạy song song trên core 0) ====================
// Tách riêng để việc gửi mạng (vài giây) không làm chậm cảm biến và động cơ rung.
String dashDay(const String &d) {   // "20261220" -> "2026-12-20"
  return d.substring(0, 4) + "-" + d.substring(4, 6) + "-" + d.substring(6, 8);
}

void processUploads() {
  std::vector<String> names = listPending();
  ghPendingCount = names.size();
  if (names.empty()) return;

  String dir = String(UPLOAD_DIR) + "/";
  int budget = MAX_UPLOADS_PER_CYCLE;

  // 1) Thống kê: gom theo ngày, nối thêm vào data/<ngày>/thongke.csv
  std::vector<String> days;
  for (auto &n : names) {
    if (n.startsWith("s_")) {
      String d = n.substring(2, 10);
      if (std::find(days.begin(), days.end(), d) == days.end()) days.push_back(d);
    }
  }
  for (auto &d : days) {
    if (budget <= 0) return;
    String lines;
    std::vector<String> used;
    for (auto &n : names) {
      if (n.startsWith("s_" + d)) {
        lines += readFileStr(dir + n);
        used.push_back(n);
      }
    }
    String remote = "data/" + dashDay(d) + "/thongke.csv";
    GhFile f = ghGet(remote);
    String content;
    if (f.code == 200) {
      content = f.content;
      if (content.length() && !content.endsWith("\n")) content += "\n";
    } else if (f.code == 404) {
      content = STATS_HEADER;
    } else {
      ghLastCode = f.code;
      Serial.printf("GitHub: loi doc %s (%d)\n", remote.c_str(), f.code);
      return;
    }
    content += lines;
    int code = ghPut(remote, content, f.sha, "Thong ke " + dashDay(d));
    budget--;
    ghLastCode = code;
    if (code == 200 || code == 201) {
      for (auto &n : used) LittleFS.remove(dir + n);
      ghLastOk = time(nullptr);
      Serial.printf("GitHub: da gui thong ke %s\n", dashDay(d).c_str());
    } else {
      Serial.printf("GitHub: loi gui thong ke (%d)\n", code);
      return;
    }
  }

  // 2) Dữ liệu khoảng cách từng 5 phút: data/<ngày>/<giờ phút giây>.csv
  for (auto &n : names) {
    if (budget <= 0) return;
    if (!n.startsWith("w_")) continue;
    String body = readFileStr(dir + n);
    if (body.length() == 0) {
      LittleFS.remove(dir + n);
      continue;
    }
    String remote = "data/" + dashDay(n.substring(2, 10)) + "/" + n.substring(11, 17) + ".csv";
    int code = ghPut(remote, String(DATA_HEADER) + body, "", "Du lieu " + remote);
    budget--;
    ghLastCode = code;
    bool done = (code == 201);
    if (code == 422) {
      // 422 có thể là "file đã có" (đã gửi trước đó) hoặc lỗi khác (vd. chưa tạo nhánh data).
      // Chỉ xóa khỏi hàng chờ khi chắc chắn file đã nằm trên GitHub.
      done = (ghGet(remote).code == 200);
    }
    if (done) {
      LittleFS.remove(dir + n);
      ghLastOk = time(nullptr);
      Serial.printf("GitHub: da gui %s\n", remote.c_str());
    } else {
      Serial.printf("GitHub: loi gui %s (%d)\n", remote.c_str(), code);
      return;
    }
  }

  // 3) Trạng thái mới nhất: status.json
  String statusPath = dir + "status.json";
  if (budget > 0 && LittleFS.exists(statusPath)) {
    String body = readFileStr(statusPath);
    GhFile f = ghGet("status.json");
    if (f.code == 200 || f.code == 404) {
      int code = ghPut("status.json", body, f.sha, "Cap nhat trang thai");
      ghLastCode = code;
      if (code == 200 || code == 201) {
        LittleFS.remove(statusPath);
        ghLastOk = time(nullptr);
      }
    }
  }

  ghPendingCount = listPending().size();
}

// Khoảng cách hiện tại của 3 cảm biến, để trang GitHub hiển thị gần như trực tiếp
String buildLiveJson() {
  lockState();
  char t[24], d1[12], d2[12], d3[12], json[320];
  formatTime(millis(), t, sizeof(t));
  fmtJson(dist_sr04[0], d1, sizeof(d1));
  fmtJson(dist_sr04[1], d2, sizeof(d2));
  fmtJson(getGY53(), d3, sizeof(d3));
  snprintf(json, sizeof(json),
           "{\"t\":\"%s\",\"epoch\":%ld,\"threshold\":%.0f,\"d\":[%s,%s,%s],"
           "\"alert\":%s,\"gyFault\":%s,\"win_total\":%u,\"events\":%lu,\"uptime_s\":%lu}\n",
           t, (long)time(nullptr), ALERT_ON_CM, d1, d2, d3,
           anyAlert ? "true" : "false", gy53Fault() ? "true" : "false",
           winTotal, totalEvents, millis() / 1000);
  unlockState();
  return String(json);
}

void pushLive() {
  String body = buildLiveJson();
  GhFile f = ghGet("live.json");
  if (f.code != 200 && f.code != 404) {
    ghLastCode = f.code;
    return;
  }
  int code = ghPut("live.json", body, f.sha, "Khoang cach hien tai");
  ghLastCode = code;
  if (code == 200 || code == 201) ghLastOk = time(nullptr);
  else Serial.printf("GitHub: loi gui khoang cach hien tai (%d)\n", code);
}

// Tác vụ riêng cho MQTT: việc gửi GitHub (vài giây mỗi lần) không làm gián đoạn luồng khoảng cách trực tiếp
void mqttTask(void *) {
  WiFiClient net;
  PubSubClient mqtt(net);
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setSocketTimeout(5);
  mqtt.setKeepAlive(15);
  mqtt.setBufferSize(512);
  const String onlineTopic = String(MQTT_TOPIC) + "/online";
  unsigned long lastTry = 0, lastPub = 0;
  bool reported = false;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(50));
    if (WiFi.status() != WL_CONNECTED) continue;
    if (!mqtt.connected()) {
      if (reported) { Serial.println("MQTT: mat ket noi, se thu lai"); reported = false; }
      if (millis() - lastTry < MQTT_RETRY_MS && lastTry != 0) continue;
      lastTry = millis();
      String id = "gay-ho-tro-" + String((uint32_t)ESP.getEfuseMac(), HEX);
      // Mất kết nối đột ngột: máy chủ tự báo "offline" cho trang web
      if (mqtt.connect(id.c_str(), onlineTopic.c_str(), 0, true, "offline")) {
        mqtt.publish(onlineTopic.c_str(), "online", true);
        Serial.printf("MQTT: da ket noi %s, kenh %s\n", MQTT_HOST, MQTT_TOPIC);
        reported = true;
      }
      continue;
    }
    mqtt.loop();
    if (timeIsSet() && millis() - lastPub >= MQTT_PUBLISH_MS) {
      lastPub = millis();
      String body = buildLiveJson();
      body.trim();
      mqtt.publish(MQTT_TOPIC, body.c_str(), true);   // retained: người mới mở trang thấy ngay số gần nhất
    }
  }
}

void uploadTask(void *) {
  unsigned long lastQueue = 0, lastLive = 0;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(1000));
    bool online = WiFi.status() == WL_CONNECTED && timeIsSet();
    if (millis() - lastLive >= LIVE_PUSH_MS) {
      lastLive = millis();
      if (online) pushLive();
    }
    if (millis() - lastQueue >= UPLOAD_CHECK_MS) {
      lastQueue = millis();
      if (online) processUploads();
      else ghPendingCount = listPending().size();
    }
  }
}

// ==================== XỬ LÝ VẬT CẢN ====================
void driveMotor(unsigned long now);

void updateAlerts() {
  float values[3] = {dist_sr04[0], dist_sr04[1], getGY53()};
  bool triggered[3] = {false, false, false};
  bool newAny = false;

  for (int i = 0; i < 3; i++) {
    bool was = sensorAlert[i];
    if (!was && values[i] > 0 && values[i] < ALERT_ON_CM) {
      sensorAlert[i] = true;
      triggered[i] = true;
    } else if (was && (values[i] < 0 || values[i] > ALERT_OFF_CM)) {
      sensorAlert[i] = false;
    }
    newAny = newAny || sensorAlert[i];
  }

  bool rising  = newAny && !anyAlert;
  bool falling = !newAny && anyAlert;
  anyAlert = newAny;
  driveMotor(millis());   // bật/tắt động cơ NGAY, trước khi chờ khóa dữ liệu

  // Thống kê: đếm 1 lần khi chuyển từ "không có" sang "có vật cản"
  lockState();
  for (int i = 0; i < 3; i++) {
    if (triggered[i]) winSensor[i]++;
    if (values[i] > 0 && (winMin < 0 || values[i] < winMin)) winMin = values[i];
  }
  if (rising) {
    winTotal++;
    totalEvents++;
    addDataRow(true);
  }
  unlockState();

  if (rising) Serial.println(">> PHAT HIEN VAT CAN < 30cm -> DONG CO RUNG");
  if (falling) Serial.println(">> HET VAT CAN -> DONG CO TAT");
}

void driveMotor(unsigned long now) {
  bool on = anyAlert;
  if (!on && ENABLE_FAULT_ALERT && gy53Fault()) {
    unsigned long t = now % 5000;
    on = (t < 3 * 230) && (t % 230 < 80);
  }
  setMotor(on);
}

// Đọc cảm biến + điều khiển động cơ (chỉ chạy trong sensorTask)
void serviceSensors() {
  updateGY53();
  unsigned long now = millis();
  if (now - lastSr04Time >= SR04_INTERVAL_MS) {
    lastSr04Time = now;
    measureSR04(nextSensor);
    nextSensor = 1 - nextSensor;
    updateAlerts();
  }
  driveMotor(millis());
}

// Tác vụ riêng, ưu tiên cao hơn loop(): web chậm hay treo cũng không làm gậy ngừng báo vật cản
void sensorTask(void *) {
  esp_task_wdt_add(NULL);
  for (;;) {
    serviceSensors();
    esp_task_wdt_reset();
    vTaskDelay(1);
  }
}

// ==================== WEB SERVER TRÊN GẬY ====================
void handleRoot() {
  server.send_P(200, "text/html; charset=utf-8", INDEX_HTML);
}

String jsonEsc(const String &s);

void handleStatus() {
  String ssid = WiFi.status() == WL_CONNECTED ? jsonEsc(WiFi.SSID()) : String("");
  lockState();
  char d1[12], d2[12], d3[12], m[12], nowStr[24], startStr[24], lastOk[24] = "";
  fmtJson(dist_sr04[0], d1, sizeof(d1));
  fmtJson(dist_sr04[1], d2, sizeof(d2));
  fmtJson(getGY53(), d3, sizeof(d3));
  fmtJson(winMin, m, sizeof(m));
  unsigned long now = millis();
  formatTime(now, nowStr, sizeof(nowStr));
  formatTime(windowStart, startStr, sizeof(startStr));
  time_t okT = ghLastOk;
  if (okT > 0) {
    struct tm tmv;
    localtime_r(&okT, &tmv);
    strftime(lastOk, sizeof(lastOk), "%Y-%m-%d %H:%M:%S", &tmv);
  }

  char json[1000];
  snprintf(json, sizeof(json),
           "{\"d\":[%s,%s,%s],\"alert\":%s,\"sensorAlert\":[%d,%d,%d],\"motor\":%s,"
           "\"gyFault\":%s,\"synced\":%s,\"now\":\"%s\",\"threshold\":%.0f,"
           "\"win\":{\"start\":\"%s\",\"elapsed\":%lu,\"length\":%lu,\"total\":%u,\"s\":[%u,%u,%u],\"min\":%s},"
           "\"events\":%lu,\"fs\":{\"used\":%u,\"total\":%u},"
           "\"gh\":{\"enabled\":%s,\"wifi\":%s,\"ssid\":\"%s\",\"pending\":%d,\"code\":%d,\"last\":\"%s\","
           "\"pages\":\"https://%s.github.io/%s/\"}}",
           d1, d2, d3, anyAlert ? "true" : "false",
           sensorAlert[0], sensorAlert[1], sensorAlert[2], motorState ? "true" : "false",
           gy53Fault() ? "true" : "false", timeIsSet() ? "true" : "false", nowStr, ALERT_ON_CM,
           startStr, (now - windowStart) / 1000, WINDOW_MS / 1000, winTotal,
           winSensor[0], winSensor[1], winSensor[2], m,
           totalEvents, (unsigned)LittleFS.usedBytes(), (unsigned)LittleFS.totalBytes(),
           githubEnabled() ? "true" : "false", WiFi.status() == WL_CONNECTED ? "true" : "false", ssid.c_str(),
           (int)ghPendingCount, (int)ghLastCode, lastOk, GITHUB_OWNER, GITHUB_REPO);
  unlockState();

  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", json);
}

// Điện thoại gửi giờ hiện tại khi mở trang web (dùng khi gậy chưa có Internet để lấy giờ)
void handleTime() {
  uint32_t t = strtoul(server.arg("t").c_str(), NULL, 10);
  if (t > 1700000000UL) {
    struct timeval tv = {(time_t)t, 0};
    settimeofday(&tv, NULL);
  }
  server.send(200, "application/json", timeIsSet() ? "{\"ok\":true}" : "{\"ok\":false}");
}

void sendCsvFile(const char *path, const char *downloadName) {
  lockState();
  flushLog();
  unlockState();
  if (!LittleFS.exists(path)) {
    server.send(404, "text/plain", "Chua co du lieu");
    return;
  }
  File f = LittleFS.open(path, FILE_READ);
  server.sendHeader("Content-Disposition", String("attachment; filename=\"") + downloadName + "\"");
  server.sendHeader("Cache-Control", "no-store");
  server.setContentLength(f.size());
  server.send(200, "text/csv", "");

  // Gửi từng khối 1KB. Cảm biến vẫn chạy song song trong sensorTask.
  uint8_t buf[1024];
  WiFiClient client = server.client();
  while (f.available() && client.connected()) {
    size_t n = f.read(buf, sizeof(buf));
    if (n == 0 || client.write(buf, n) == 0) break;
    esp_task_wdt_reset();
  }
  f.close();
}

// Chỉ xóa dữ liệu trên gậy; dữ liệu đã lên GitHub vẫn giữ nguyên
void handleClear() {
  lockState();
  logBuffer = "";
  windowRows = "";
  LittleFS.remove(DATA_FILE);
  LittleFS.remove(DATA_OLD_FILE);
  LittleFS.remove(STATS_FILE);
  totalEvents = 0;
  resetWindow(millis());
  unlockState();
  server.send(200, "application/json", "{\"ok\":true}");
  Serial.println(">> DA XOA DU LIEU TREN GAY");
}

// ==================== NHIỀU MẠNG WIFI ====================
void loadSavedWifi() {
  Preferences p;
  savedWifi.clear();
  if (!p.begin("wifi", true)) return;   // chưa từng lưu mạng nào
  int n = p.getInt("n", 0);
  for (int i = 0; i < n && savedWifi.size() < MAX_SAVED_WIFI; i++) {
    String s = p.getString(("s" + String(i)).c_str(), "");
    if (s.length() > 0) savedWifi.push_back({s, p.getString(("p" + String(i)).c_str(), "")});
  }
  p.end();
}

void storeSavedWifi() {
  Preferences p;
  if (!p.begin("wifi", false)) return;
  p.clear();
  p.putInt("n", (int)savedWifi.size());
  for (size_t i = 0; i < savedWifi.size(); i++) {
    p.putString(("s" + String(i)).c_str(), savedWifi[i].ssid);
    p.putString(("p" + String(i)).c_str(), savedWifi[i].pass);
  }
  p.end();
}

// Mạng cài sẵn trong secrets.h: WIFI_SSID và (tùy chọn) WIFI_SSID2
std::vector<WifiCred> builtinWifi() {
  std::vector<WifiCred> v;
  if (strlen(WIFI_SSID) > 0) v.push_back({WIFI_SSID, WIFI_PASS});
#if defined(WIFI_SSID2) && defined(WIFI_PASS2)
  if (strlen(WIFI_SSID2) > 0) v.push_back({WIFI_SSID2, WIFI_PASS2});
#endif
  return v;
}

// Mọi mạng gậy biết: mạng lưu qua trang /wifi (mới nhất trước) rồi tới mạng trong secrets.h
std::vector<WifiCred> knownWifi() {
  std::vector<WifiCred> v = savedWifi;
  for (auto &b : builtinWifi()) {
    bool dup = false;
    for (auto &w : v) dup = dup || (w.ssid == b.ssid);
    if (!dup) v.push_back(b);
  }
  return v;
}

// Quét mạng xung quanh, chọn mạng đã biết có sóng mạnh nhất rồi kết nối.
// Quét mất khoảng 2–4 giây; cảm biến và động cơ vẫn chạy trong sensorTask.
void connectBest() {
  std::vector<WifiCred> known = knownWifi();
  if (known.empty()) return;
  WiFi.disconnect();   // dừng lần thử trước (nếu có) để quét không bị lỗi
  esp_task_wdt_reset();
  int n = WiFi.scanNetworks();
  esp_task_wdt_reset();
  int best = -1, bestRssi = -1000;
  for (int i = 0; i < n; i++) {
    for (size_t k = 0; k < known.size(); k++) {
      if (known[k].ssid == WiFi.SSID(i) && WiFi.RSSI(i) > bestRssi) {
        best = (int)k;
        bestRssi = WiFi.RSSI(i);
      }
    }
  }
  WiFi.scanDelete();
  if (best < 0) {
    staSsid = "";
    Serial.println("WiFi: khong thay mang da biet nao (can WiFi 2.4 GHz), 60 giay nua thu lai");
    return;
  }
  staSsid = known[best].ssid;
  Serial.printf("WiFi: dang ket noi \"%s\" (song %d dBm)\n", staSsid.c_str(), bestRssi);
  WiFi.begin(known[best].ssid.c_str(), known[best].pass.c_str());
}

String jsonEsc(const String &s) {
  String o;
  o.reserve(s.length() + 4);
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if ((uint8_t)c >= 0x20) o += c;
  }
  return o;
}

void handleWifiPage() {
  server.send_P(200, "text/html; charset=utf-8", WIFI_HTML);
}

// Trạng thái WiFi + danh sách mạng đã lưu (không bao giờ trả mật khẩu)
void handleWifiInfo() {
  bool c = WiFi.status() == WL_CONNECTED;
  String j = String("{\"connected\":") + (c ? "true" : "false");
  j += ",\"ssid\":\"" + jsonEsc(c ? WiFi.SSID() : staSsid) + "\"";
  j += ",\"rssi\":" + String(c ? WiFi.RSSI() : 0);
  j += ",\"builtin\":[";
  std::vector<WifiCred> b = builtinWifi();
  for (size_t i = 0; i < b.size(); i++) {
    if (i) j += ",";
    j += "\"" + jsonEsc(b[i].ssid) + "\"";
  }
  j += "],\"saved\":[";
  for (size_t i = 0; i < savedWifi.size(); i++) {
    if (i) j += ",";
    j += "\"" + jsonEsc(savedWifi[i].ssid) + "\"";
  }
  j += "]}";
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json; charset=utf-8", j);
}

void handleWifiScan() {
  bool wasConnected = WiFi.status() == WL_CONNECTED;
  if (!wasConnected) WiFi.disconnect();   // đang thử kết nối thì quét dễ lỗi
  esp_task_wdt_reset();
  int n = WiFi.scanNetworks();
  esp_task_wdt_reset();
  // Gộp các điểm phát cùng tên, giữ sóng mạnh nhất, xếp mạnh trước
  std::vector<int> pick;
  for (int i = 0; i < n; i++) {
    if (WiFi.SSID(i).length() == 0) continue;   // mạng ẩn tên
    int same = -1;
    for (size_t k = 0; k < pick.size(); k++) if (WiFi.SSID(pick[k]) == WiFi.SSID(i)) same = (int)k;
    if (same < 0) pick.push_back(i);
    else if (WiFi.RSSI(i) > WiFi.RSSI(pick[same])) pick[same] = i;
  }
  std::sort(pick.begin(), pick.end(), [](int a, int b) { return WiFi.RSSI(a) > WiFi.RSSI(b); });
  String j = "[";
  for (size_t k = 0; k < pick.size() && k < 20; k++) {
    int i = pick[k];
    if (k) j += ",";
    j += "{\"ssid\":\"" + jsonEsc(WiFi.SSID(i)) + "\",\"rssi\":" + String(WiFi.RSSI(i)) +
         ",\"open\":" + (WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "true" : "false") + "}";
  }
  j += "]";
  WiFi.scanDelete();
  if (!wasConnected) staRetryNow = true;   // quét xong thì thử kết nối lại
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json; charset=utf-8", j);
}

void handleWifiAdd() {
  String s = server.arg("ssid"), p = server.arg("pass");
  s.trim();
  if (s.length() == 0 || s.length() > 32 || (p.length() > 0 && p.length() < 8) || p.length() > 63) {
    server.send(400, "application/json; charset=utf-8",
                "{\"ok\":false,\"msg\":\"Tên WiFi 1–32 ký tự, mật khẩu 8–63 ký tự (hoặc để trống).\"}");
    return;
  }
  for (size_t i = 0; i < savedWifi.size();) {
    if (savedWifi[i].ssid == s) savedWifi.erase(savedWifi.begin() + i);
    else i++;
  }
  savedWifi.insert(savedWifi.begin(), {s, p});   // mạng mới nhất được ưu tiên
  if (savedWifi.size() > MAX_SAVED_WIFI) savedWifi.resize(MAX_SAVED_WIFI);
  storeSavedWifi();
  Serial.printf("WiFi: da luu mang \"%s\"\n", s.c_str());
  if (WiFi.status() != WL_CONNECTED) staRetryNow = true;
  server.send(200, "application/json; charset=utf-8", "{\"ok\":true}");
}

void handleWifiRemove() {
  String s = server.arg("ssid");
  for (size_t i = 0; i < savedWifi.size();) {
    if (savedWifi[i].ssid == s) savedWifi.erase(savedWifi.begin() + i);
    else i++;
  }
  storeSavedWifi();
  server.send(200, "application/json; charset=utf-8", "{\"ok\":true}");
}

void setupWeb() {
  // Luôn bật cả WiFi riêng của gậy (AP) lẫn chế độ kết nối WiFi có Internet (STA),
  // để có thể thêm mạng qua trang /wifi bất cứ lúc nào
  WiFi.mode(WIFI_AP_STA);
  // Tự thử lại thưa (xem checkSta) thay vì để ESP32 quét liên tục làm rớt WiFi của gậy
  WiFi.setAutoReconnect(false);
  WiFi.softAP(AP_SSID, AP_PASS);
  staRetryNow = true;   // loop() kết nối ngay lần đầu

  // Lấy giờ chuẩn qua Internet (NTP) theo múi giờ Việt Nam
  configTime(TZ_OFFSET_SEC, 0, "pool.ntp.org", "time.google.com");

  server.on("/", handleRoot);
  server.on("/api/status", handleStatus);
  server.on("/api/time", handleTime);
  server.on("/api/clear", HTTP_POST, handleClear);
  server.on("/dulieu.csv", []() { sendCsvFile(DATA_FILE, "dulieu.csv"); });
  server.on("/dulieu_old.csv", []() { sendCsvFile(DATA_OLD_FILE, "dulieu_old.csv"); });
  server.on("/thongke.csv", []() { sendCsvFile(STATS_FILE, "thongke.csv"); });
  server.on("/wifi", handleWifiPage);
  server.on("/api/wifi", handleWifiInfo);
  server.on("/api/wifi/scan", handleWifiScan);
  server.on("/api/wifi/add", HTTP_POST, handleWifiAdd);
  server.on("/api/wifi/remove", HTTP_POST, handleWifiRemove);
  server.onNotFound([]() { server.send(404, "text/plain", "Not found"); });
  server.begin();

  Serial.printf("WiFi gay: %s | mat khau: %s | http://%s\n",
                AP_SSID, AP_PASS, WiFi.softAPIP().toString().c_str());
  if (githubEnabled()) {
    Serial.printf("Dong bo GitHub: %s/%s (nhanh %s) -> https://%s.github.io/%s/\n",
                  GITHUB_OWNER, GITHUB_REPO, GITHUB_BRANCH, GITHUB_OWNER, GITHUB_REPO);
  } else {
    Serial.println("Chua cau hinh secrets.h -> khong dong bo GitHub");
  }
}

void checkSta() {
  if (!wifiEnabled()) return;
  bool connected = WiFi.status() == WL_CONNECTED;
  if (connected && !staReported) {
    staReported = true;
    Serial.printf("Da ket noi WiFi \"%s\", dia chi: http://%s\n", WiFi.SSID().c_str(), WiFi.localIP().toString().c_str());
  } else if (!connected) {
    if (staReported) {
      staReported = false;
      Serial.println("Mat ket noi WiFi Internet, du lieu se duoc gui bu khi co mang");
    }
    if (staRetryNow || millis() - lastStaAttempt >= STA_RETRY_MS) {
      staRetryNow = false;
      connectBest();
      lastStaAttempt = millis();
    }
  }
}

// ==================== WATCHDOG ====================
void setupWatchdog() {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  esp_task_wdt_config_t cfg = {};
  cfg.timeout_ms = WDT_TIMEOUT_MS;
  cfg.idle_core_mask = 0;
  cfg.trigger_panic = true;
  if (esp_task_wdt_reconfigure(&cfg) != ESP_OK) {
    esp_task_wdt_init(&cfg);
  }
#else
  esp_task_wdt_init(WDT_TIMEOUT_MS / 1000, true);
#endif
  esp_task_wdt_add(NULL);
}

// ==================== SERIAL MONITOR ====================
void printValue(float v) {
  if (v > 0) Serial.print(v, 1); else Serial.print("---");
}

void printStatus() {
  Serial.print("SR04#1: ");
  printValue(dist_sr04[0]);
  Serial.print(" | SR04#2: ");
  printValue(dist_sr04[1]);
  Serial.print(" | GY53: ");
  printValue(getGY53());
  Serial.print(" | ");
  Serial.print(anyAlert ? "VAT CAN" : "AN TOAN");
  Serial.print(" | 5 phut nay: ");
  Serial.print(winTotal);
  Serial.print(" lan");
  if (gy53Fault()) {
    Serial.print(" | LOI GY-53");
  }
  Serial.println();
}

// ==================== SETUP / LOOP ====================
void setup() {
  digitalWrite(MOTOR_PIN, MOTOR_OFF_LEVEL);
  pinMode(MOTOR_PIN, OUTPUT);
#if defined(ESP_PLATFORM)
  // Motor nối thẳng vào GPIO (không relay/transistor): tăng dòng ra của chân lên mức tối đa (~40 mA)
  gpio_set_drive_capability((gpio_num_t)MOTOR_PIN, GPIO_DRIVE_CAP_3);
#endif

  Serial.begin(115200);
  sensorSerial.begin(9600, SERIAL_8N1, RXD2_PIN, TXD2_PIN);

  for (int i = 0; i < 2; i++) {
    pinMode(TRIG_PINS[i], OUTPUT);
    digitalWrite(TRIG_PINS[i], LOW);
    pinMode(ECHO_PINS[i], INPUT);
  }

  stateLock = xSemaphoreCreateRecursiveMutex();

  if (!LittleFS.begin(true)) {
    Serial.println("LOI: khong mo duoc bo nho LittleFS");
  }
  LittleFS.mkdir(UPLOAD_DIR);

  loadSavedWifi();
  setupWeb();

  if (githubEnabled()) {
    xTaskCreatePinnedToCore(uploadTask, "github", 16384, NULL, 1, NULL, 0);
    xTaskCreatePinnedToCore(mqttTask, "mqtt", 6144, NULL, 1, NULL, 0);
  }

  // Tự kiểm tra: rung 2 nhịp ngắn báo gậy đã sẵn sàng
  for (int i = 0; i < 2; i++) {
    setMotor(true);
    delay(150);
    setMotor(false);
    delay(150);
  }

  setupWatchdog();
  resetWindow(millis());

  // Cảm biến + động cơ: core 1, ưu tiên 2 (cao hơn loop() = 1)
  xTaskCreatePinnedToCore(sensorTask, "sensors", 4096, NULL, 2, NULL, 1);
  Serial.println("=== SYSTEM READY: 2x HC-SR04 + 1x GY-53-L1X ===");
}

void loop() {
  esp_task_wdt_reset();
  server.handleClient();

  unsigned long now = millis();

  if (now - lastLogTime >= LOG_INTERVAL_MS) {
    lastLogTime = now;
    lockState();
    addDataRow(false);
    unlockState();
  }

  if (now - lastFlushTime >= FLUSH_INTERVAL_MS) {
    lastFlushTime = now;
    lockState();
    flushLog();
    unlockState();
  }

  lockState();
  checkWindow(millis());
  unlockState();
  checkSta();

  if (now - lastPrintTime >= PRINT_INTERVAL_MS) {
    lastPrintTime = now;
    printStatus();
  }

  static unsigned long lastDbg = 0;
  if (SR04_DEBUG && now - lastDbg >= 2000) {
    lastDbg = now;
    for (int i = 0; i < 2; i++) {
      Serial.printf("DIAG SR04#%d (TRIG %d, ECHO %d): do_duoc=%lu het_gio=%lu echo_cao_truoc=%lu echo_cao_sau=%lu xung_cuoi=%luus muc_echo=%d\n",
                    i + 1, TRIG_PINS[i], ECHO_PINS[i], (unsigned long)dbgOk[i], (unsigned long)dbgTimeout[i],
                    (unsigned long)dbgHighBefore[i], (unsigned long)dbgHighAfter[i], (unsigned long)dbgLastUs[i],
                    digitalRead(ECHO_PINS[i]));
    }
  }

  delay(1);  // nhường CPU cho các tác vụ khác
}
