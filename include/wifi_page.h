#pragma once
#include <pgmspace.h>

// Trang "Cài đặt WiFi" tại http://192.168.4.1/wifi
// Điện thoại kết nối WiFi "GayHoTro" của gậy rồi mở trang này để thêm WiFi có Internet,
// không cần sửa code hay nạp lại khi mang gậy sang chỗ khác.
const char WIFI_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="vi">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Cài đặt WiFi cho gậy</title>
<style>
  * { box-sizing: border-box; }
  body { margin: 0; font-family: system-ui, -apple-system, "Segoe UI", Roboto, sans-serif;
         background: #f3f4f6; color: #1f2937; }
  header { background: #1e3a8a; color: #fff; padding: 16px; }
  header h1 { margin: 0; font-size: 1.2rem; }
  header p { margin: 4px 0 0; font-size: .85rem; opacity: .85; }
  main { max-width: 720px; margin: 0 auto; padding: 12px; }
  .card { background: #fff; border-radius: 12px; padding: 16px; margin-bottom: 12px;
          box-shadow: 0 1px 3px rgba(0,0,0,.08); }
  .card h2 { margin: 0 0 12px; font-size: 1rem; }
  label { display: block; font-size: .9rem; font-weight: 600; }
  input[type=text], input[type=password] { width: 100%; padding: 12px; font-size: 1rem; border: 1px solid #d1d5db;
          border-radius: 10px; margin: 4px 0 10px; }
  .check { display: flex; align-items: center; gap: 8px; font-weight: 400; margin-bottom: 12px; }
  button, .btn { display: block; width: 100%; padding: 14px; margin-bottom: 8px; border: 0;
         border-radius: 10px; font-size: 1rem; font-weight: 600; cursor: pointer;
         text-align: center; text-decoration: none; }
  .primary { background: #16a34a; color: #fff; }
  .secondary { background: #e5e7eb; color: #1f2937; }
  .warn { background: #fff; color: #b91c1c; border: 1px solid #fca5a5; }
  button:disabled { opacity: .6; }
  .net { display: flex; justify-content: space-between; align-items: center; gap: 8px;
         padding: 10px 2px; border-bottom: 1px solid #f3f4f6; }
  .net:last-child { border-bottom: 0; }
  .net span { overflow-wrap: anywhere; }
  .net button { width: auto; padding: 8px 14px; margin: 0; font-size: .9rem; flex: none; }
  .ok { color: #166534; } .bad { color: #991b1b; }
  .muted { color: #6b7280; font-size: .85rem; }
</style>
</head>
<body>
<header>
  <h1>Cài đặt WiFi cho gậy</h1>
  <p>Gậy cần WiFi có Internet để gửi khoảng cách lên trang GitHub</p>
</header>
<main>
  <div class="card">
    <h2>Trạng thái</h2>
    <p id="st" role="status" aria-live="polite">Đang kiểm tra…</p>
  </div>

  <div class="card">
    <h2>Thêm mạng WiFi</h2>
    <label for="ssid">Tên WiFi</label>
    <input type="text" id="ssid" maxlength="32" autocomplete="off" autocapitalize="off" spellcheck="false">
    <label for="pass">Mật khẩu</label>
    <input type="password" id="pass" maxlength="63" autocomplete="off">
    <label class="check"><input type="checkbox" id="show"> Hiện mật khẩu</label>
    <button class="primary" id="save">Lưu và kết nối</button>
    <p class="muted" id="msg" role="status" aria-live="polite"></p>
    <p class="muted">Gậy (ESP32) chỉ bắt được WiFi băng tần <b>2.4 GHz</b>. Nếu phát WiFi từ điện thoại,
      hãy bật chế độ 2.4 GHz (trên iPhone: bật "Tối đa hóa tương thích").</p>
  </div>

  <div class="card">
    <h2>Mạng xung quanh</h2>
    <button class="secondary" id="scan">Quét mạng WiFi</button>
    <div id="nets"></div>
  </div>

  <div class="card">
    <h2>Mạng đã lưu</h2>
    <div id="saved"><p class="muted">Đang tải…</p></div>
    <p class="muted">Gậy tự kết nối vào mạng đã lưu có sóng mạnh nhất ở chỗ đó, và tự thử lại mỗi phút khi mất mạng.</p>
  </div>

  <a class="btn secondary" href="/">Về trang chính</a>
</main>
<script>
const $ = id => document.getElementById(id);
function esc(s) { return String(s).replace(/[&<>"']/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c])); }
function level(r) { return r >= -60 ? 'mạnh' : r >= -72 ? 'trung bình' : 'yếu'; }

async function info() {
  try {
    const s = await (await fetch('/api/wifi', { cache: 'no-store' })).json();
    $('st').innerHTML = s.connected
      ? '<b class="ok">Đã kết nối</b> WiFi "' + esc(s.ssid) + '" (sóng ' + level(s.rssi) + '). Gậy đang gửi dữ liệu lên Internet.'
      : '<b class="bad">Chưa kết nối Internet</b>' + (s.ssid ? ' (đang thử "' + esc(s.ssid) + '")' : '') +
        '. Gậy vẫn đo và rung bình thường, chỉ chưa gửi được dữ liệu lên trang GitHub.';
    let h = '';
    (s.builtin || []).forEach(n => { h += '<div class="net"><span>' + esc(n) + ' <span class="muted">(cài sẵn trong code)</span></span></div>'; });
    s.saved.forEach(n => { h += '<div class="net"><span>' + esc(n) + '</span><button class="warn" data-del="' + esc(n) + '">Xóa</button></div>'; });
    $('saved').innerHTML = h || '<p class="muted">Chưa lưu mạng nào.</p>';
  } catch (e) {
    $('st').textContent = 'Không đọc được trạng thái. Kiểm tra điện thoại còn kết nối WiFi "GayHoTro" của gậy.';
  }
}

$('show').onchange = () => { $('pass').type = $('show').checked ? 'text' : 'password'; };

$('save').onclick = async () => {
  const ssid = $('ssid').value.trim(), pass = $('pass').value;
  if (!ssid) { $('msg').textContent = 'Hãy nhập tên WiFi.'; return; }
  if (pass.length > 0 && pass.length < 8) { $('msg').textContent = 'Mật khẩu WiFi có ít nhất 8 ký tự (để trống nếu WiFi không có mật khẩu).'; return; }
  $('save').disabled = true;
  $('msg').textContent = 'Đang lưu…';
  try {
    const j = await (await fetch('/api/wifi/add', { method: 'POST', body: new URLSearchParams({ ssid, pass }) })).json();
    $('msg').textContent = j.ok ? 'Đã lưu "' + ssid + '". Gậy đang kết nối, khoảng 10–20 giây nữa phần Trạng thái sẽ cập nhật. '
      + 'Nếu vẫn "Chưa kết nối", kiểm tra lại mật khẩu và WiFi có băng 2.4 GHz.' : (j.msg || 'Không lưu được.');
    if (j.ok) $('pass').value = '';
  } catch (e) {
    $('msg').textContent = 'Không gửi được. Kiểm tra điện thoại còn kết nối WiFi "GayHoTro".';
  }
  $('save').disabled = false;
  info();
};

$('scan').onclick = async () => {
  $('scan').disabled = true;
  $('nets').innerHTML = '<p class="muted">Đang quét, chờ vài giây…</p>';
  try {
    const l = await (await fetch('/api/wifi/scan', { cache: 'no-store' })).json();
    $('nets').innerHTML = l.length ? l.map(n => '<div class="net"><span>' + esc(n.ssid) + ' <span class="muted">· sóng ' + level(n.rssi)
      + (n.open ? ' · không mật khẩu' : '') + '</span></span><button class="secondary" data-pick="' + esc(n.ssid) + '">Chọn</button></div>').join('')
      : '<p class="muted">Không thấy mạng 2.4 GHz nào.</p>';
  } catch (e) {
    $('nets').innerHTML = '<p class="muted">Quét không được, bấm quét lại.</p>';
  }
  $('scan').disabled = false;
};

$('nets').onclick = e => {
  const n = e.target.dataset.pick;
  if (n === undefined) return;
  $('ssid').value = n;
  $('pass').value = '';
  $('pass').focus();
};

$('saved').onclick = async e => {
  const n = e.target.dataset.del;
  if (n === undefined || !confirm('Xóa mạng "' + n + '"?')) return;
  try { await fetch('/api/wifi/remove', { method: 'POST', body: new URLSearchParams({ ssid: n }) }); } catch (err) { /* bỏ qua */ }
  info();
};

info();
setInterval(info, 5000);
</script>
</body>
</html>
)rawliteral";
