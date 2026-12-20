#pragma once
// Gửi / đọc file trên GitHub qua GitHub REST API (Contents API).
// Cần các macro GITHUB_OWNER, GITHUB_REPO, GITHUB_BRANCH, GITHUB_TOKEN (trong secrets.h).
#include <WiFiClientSecure.h>
#include <HTTPClient.h>

struct GhFile {
  int code;        // mã HTTP: 200 = có file, 404 = chưa có
  String sha;      // mã phiên bản file, bắt buộc khi ghi đè
  String content;  // nội dung file
};

static const char GH_B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

String ghBase64Encode(const String &s) {
  const uint8_t *d = (const uint8_t *)s.c_str();
  size_t n = s.length();
  String out;
  out.reserve((n + 2) / 3 * 4 + 1);
  for (size_t i = 0; i < n; i += 3) {
    uint32_t v = (uint32_t)d[i] << 16;
    if (i + 1 < n) v |= (uint32_t)d[i + 1] << 8;
    if (i + 2 < n) v |= d[i + 2];
    out += GH_B64[(v >> 18) & 63];
    out += GH_B64[(v >> 12) & 63];
    out += (i + 1 < n) ? GH_B64[(v >> 6) & 63] : '=';
    out += (i + 2 < n) ? GH_B64[v & 63] : '=';
  }
  return out;
}

// Giải mã base64, bỏ qua mọi ký tự không thuộc bảng base64 (xuống dòng, dấu '=')
String ghBase64Decode(const String &s) {
  String out;
  out.reserve(s.length() * 3 / 4 + 1);
  uint32_t buf = 0;
  int bits = 0;
  for (size_t i = 0; i < s.length(); i++) {
    char ch = s[i];
    const char *p = ch ? strchr(GH_B64, ch) : NULL;
    if (!p) continue;
    buf = (buf << 6) | (uint32_t)(p - GH_B64);
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out += (char)((buf >> bits) & 0xFF);
    }
  }
  return out;
}

// Lấy giá trị chuỗi của khóa "key" đầu tiên trong JSON (đủ dùng cho "sha" và "content")
String ghJsonString(const String &body, const char *key) {
  String pat = String("\"") + key + "\"";
  int i = body.indexOf(pat);
  if (i < 0) return "";
  i += pat.length();
  int len = body.length();
  while (i < len && (body[i] == ' ' || body[i] == ':' || body[i] == '\n' || body[i] == '\r' || body[i] == '\t')) i++;
  if (i >= len || body[i] != '"') return "";
  int j = body.indexOf('"', i + 1);
  if (j < 0) return "";
  return body.substring(i + 1, j);
}

void ghBegin(HTTPClient &http, WiFiClientSecure &client, const String &path, bool withRef) {
  // Bỏ qua kiểm tra chứng chỉ cho gọn (vẫn mã hóa HTTPS). Xem README để biết rủi ro.
  client.setInsecure();
  String url = String("https://api.github.com/repos/") + GITHUB_OWNER + "/" + GITHUB_REPO + "/contents/" + path;
  if (withRef) url += String("?ref=") + GITHUB_BRANCH;
  http.begin(client, url);
  http.setTimeout(15000);
  http.setUserAgent("gay-ho-tro-esp32");
  http.addHeader("Authorization", String("Bearer ") + GITHUB_TOKEN);
  http.addHeader("Accept", "application/vnd.github+json");
  http.addHeader("X-GitHub-Api-Version", "2022-11-28");
}

// Đọc 1 file trên nhánh GITHUB_BRANCH
GhFile ghGet(const String &path) {
  WiFiClientSecure client;
  HTTPClient http;
  ghBegin(http, client, path, true);
  GhFile f;
  f.code = http.GET();
  if (f.code == 200) {
    String body = http.getString();
    f.sha = ghJsonString(body, "sha");
    String b64 = ghJsonString(body, "content");
    b64.replace("\\n", "");   // JSON chứa "\n" giữa các dòng base64
    f.content = ghBase64Decode(b64);
  }
  http.end();
  return f;
}

// Tạo mới (sha rỗng) hoặc ghi đè (cần sha) 1 file. Trả về mã HTTP: 201 tạo mới, 200 ghi đè
int ghPut(const String &path, const String &content, const String &sha, const String &message) {
  String body;
  body.reserve(content.length() * 4 / 3 + 200);
  body = "{\"message\":\"" + message + "\",\"branch\":\"" + GITHUB_BRANCH + "\",\"content\":\"";
  body += ghBase64Encode(content);
  body += "\"";
  if (sha.length() > 0) {
    body += ",\"sha\":\"" + sha + "\"";
  }
  body += "}";

  WiFiClientSecure client;
  HTTPClient http;
  ghBegin(http, client, path, false);
  http.addHeader("Content-Type", "application/json");
  int code = http.PUT(body);
  http.end();
  return code;
}
