#pragma once
#include <pgmspace.h>

// Trang web được ESP32 phục vụ tại http://192.168.4.1
// File Excel (.xlsx) được tạo ngay trên trình duyệt từ dữ liệu CSV của ESP32,
// nên không cần Internet và không cần thư viện ngoài.
const char INDEX_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="vi">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Gậy hỗ trợ người khiếm thị</title>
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
  .status { text-align: center; padding: 14px; border-radius: 10px; font-weight: 700;
            font-size: 1.15rem; margin-bottom: 12px; }
  .safe { background: #dcfce7; color: #166534; }
  .danger { background: #fee2e2; color: #991b1b; }
  .offline { background: #e5e7eb; color: #4b5563; }
  .grid { display: grid; grid-template-columns: repeat(3, 1fr); gap: 8px; }
  .sensor { background: #f9fafb; border: 2px solid #e5e7eb; border-radius: 10px;
            padding: 10px 6px; text-align: center; }
  .sensor.hit { border-color: #dc2626; background: #fef2f2; }
  .sensor .name { font-size: .75rem; color: #6b7280; }
  .sensor .val { font-size: 1.25rem; font-weight: 700; margin-top: 4px; }
  .row { display: flex; justify-content: space-between; padding: 6px 0;
         border-bottom: 1px solid #f3f4f6; font-size: .92rem; }
  .row:last-child { border-bottom: 0; }
  .big { font-size: 2rem; font-weight: 800; color: #1e3a8a; }
  .bar { height: 8px; background: #e5e7eb; border-radius: 4px; overflow: hidden; margin-top: 8px; }
  .bar div { height: 100%; background: #3b82f6; width: 0; }
  button, .btn { display: block; width: 100%; padding: 14px; margin-bottom: 8px; border: 0;
         border-radius: 10px; font-size: 1rem; font-weight: 600; cursor: pointer;
         text-align: center; text-decoration: none; }
  .primary { background: #16a34a; color: #fff; }
  .secondary { background: #e5e7eb; color: #1f2937; }
  .warn { background: #fff; color: #b91c1c; border: 1px solid #fca5a5; }
  button:disabled { opacity: .6; }
  table { width: 100%; border-collapse: collapse; font-size: .85rem; }
  th, td { padding: 6px 4px; border-bottom: 1px solid #f3f4f6; text-align: center; }
  th { color: #6b7280; font-weight: 600; }
  .muted { color: #6b7280; font-size: .8rem; }
</style>
</head>
<body>
<header>
  <h1>Gậy hỗ trợ người khiếm thị</h1>
  <p id="clock">Đang kết nối…</p>
</header>
<main>
  <div class="card">
    <div id="state" class="status offline">Đang kết nối…</div>
    <div class="grid">
      <div class="sensor" id="s0"><div class="name">Siêu âm #1</div><div class="val" id="d0">—</div></div>
      <div class="sensor" id="s1"><div class="name">Siêu âm #2</div><div class="val" id="d1">—</div></div>
      <div class="sensor" id="s2"><div class="name">Quang GY-53</div><div class="val" id="d2">—</div></div>
    </div>
    <p class="muted" id="fault"></p>
  </div>

  <div class="card">
    <h2>5 phút hiện tại</h2>
    <div class="row"><span>Số lần phát hiện vật cản</span><span class="big" id="wTotal">0</span></div>
    <div class="row"><span>Siêu âm #1 / #2 / Quang</span><span id="wSensors">0 / 0 / 0</span></div>
    <div class="row"><span>Khoảng cách nhỏ nhất</span><span id="wMin">—</span></div>
    <div class="row"><span>Bắt đầu lúc</span><span id="wStart">—</span></div>
    <div class="row"><span>Còn lại</span><span id="wLeft">—</span></div>
    <div class="bar"><div id="wBar"></div></div>
    <div class="row" style="margin-top:8px"><span>Tổng từ lúc bật nguồn</span><span id="events">0</span></div>
  </div>

  <div class="card">
    <h2>Tải thống kê</h2>
    <button class="primary" id="btnExcel" onclick="downloadExcel()">Tải file Excel (.xlsx)</button>
    <a class="btn secondary" href="/thongke.csv">Tải CSV thống kê 5 phút</a>
    <a class="btn secondary" href="/dulieu.csv">Tải CSV dữ liệu khoảng cách</a>
    <p class="muted" id="storage"></p>
    <p class="muted" id="ghInfo"></p>
  </div>

  <div class="card">
    <h2>Kết nối Internet</h2>
    <p class="muted" id="wifiInfo">Đang kiểm tra…</p>
    <a class="btn secondary" href="/wifi">Cài đặt WiFi cho gậy</a>
  </div>

  <div class="card">
    <h2>Các khoảng 5 phút gần đây</h2>
    <table>
      <thead><tr><th>Bắt đầu</th><th>Số lần</th><th>#1</th><th>#2</th><th>Quang</th><th>Min (cm)</th></tr></thead>
      <tbody id="statsBody"><tr><td colspan="6" class="muted">Chưa có dữ liệu</td></tr></tbody>
    </table>
  </div>

  <button class="warn" onclick="clearData()">Xóa toàn bộ dữ liệu</button>
</main>

<script>
const $ = id => document.getElementById(id);
let last = null;

function fmtDist(v) { return v == null ? '—' : v.toFixed(1) + ' cm'; }
function mmss(s) { s = Math.max(0, Math.round(s)); return Math.floor(s / 60) + ':' + String(s % 60).padStart(2, '0'); }

async function syncTime() {
  const t = Math.floor(Date.now() / 1000);
  const tz = -new Date().getTimezoneOffset();
  try { await fetch('/api/time?t=' + t + '&tz=' + tz, { method: 'POST' }); } catch (e) {}
}

async function refresh() {
  try {
    const s = await (await fetch('/api/status', { cache: 'no-store' })).json();
    last = s;
    $('clock').textContent = 'Giờ trên gậy: ' + s.now;
    const st = $('state');
    if (s.alert) { st.className = 'status danger'; st.textContent = 'CÓ VẬT CẢN < ' + s.threshold + ' cm — đang rung'; }
    else { st.className = 'status safe'; st.textContent = 'AN TOÀN'; }
    for (let i = 0; i < 3; i++) {
      $('d' + i).textContent = fmtDist(s.d[i]);
      $('s' + i).className = 'sensor' + (s.sensorAlert[i] ? ' hit' : '');
    }
    $('fault').textContent = s.gyFault ? 'Cảnh báo: không nhận được dữ liệu từ cảm biến quang GY-53.' : '';
    $('wTotal').textContent = s.win.total;
    $('wSensors').textContent = s.win.s.join(' / ');
    $('wMin').textContent = fmtDist(s.win.min);
    $('wStart').textContent = s.win.start;
    $('wLeft').textContent = mmss(s.win.length - s.win.elapsed);
    $('wBar').style.width = Math.min(100, 100 * s.win.elapsed / s.win.length) + '%';
    $('events').textContent = s.events + ' lần';
    $('storage').textContent = 'Bộ nhớ đã dùng: ' + (s.fs.used / 1024).toFixed(0) + ' / ' + (s.fs.total / 1024).toFixed(0) + ' KB';
    if (s.gh) {
      $('wifiInfo').textContent = s.gh.wifi
        ? 'Đã kết nối WiFi "' + (s.gh.ssid || '') + '". Khoảng cách đang được gửi lên trang GitHub.'
        : 'Chưa kết nối WiFi có Internet. Bấm nút dưới để thêm WiFi (cần băng tần 2.4 GHz).';
    }
    if (s.gh && s.gh.enabled) {
      $('ghInfo').innerHTML = 'Đồng bộ GitHub: ' + (s.gh.wifi ? 'đã có Internet' : 'chưa có Internet') +
        ' · chờ gửi: ' + s.gh.pending + ' file' + (s.gh.last ? ' · gửi thành công lúc ' + s.gh.last : '') +
        '<br>Xem mọi lúc tại: <a href="' + s.gh.pages + '">' + s.gh.pages + '</a>';
    } else {
      $('ghInfo').textContent = 'Chưa cấu hình đồng bộ GitHub (secrets.h).';
    }
  } catch (e) {
    const st = $('state');
    st.className = 'status offline';
    st.textContent = 'Mất kết nối với gậy';
  }
}

async function getCsv(url) {
  try {
    const r = await fetch(url, { cache: 'no-store' });
    if (!r.ok) return [];
    const text = await r.text();
    return text.trim().split(/\r?\n/).filter(l => l).map(l => l.split(','));
  } catch (e) { return []; }
}

async function loadStats() {
  const rows = (await getCsv('/thongke.csv')).slice(1).reverse().slice(0, 12);
  const body = $('statsBody');
  if (!rows.length) { body.innerHTML = '<tr><td colspan="6" class="muted">Chưa có dữ liệu</td></tr>'; return; }
  body.innerHTML = rows.map(r =>
    '<tr><td>' + r[0] + '</td><td><b>' + r[2] + '</b></td><td>' + r[3] + '</td><td>' + r[4] +
    '</td><td>' + r[5] + '</td><td>' + (r[6] || '—') + '</td></tr>').join('');
}

async function clearData() {
  if (!confirm('Xóa toàn bộ dữ liệu đã lưu trên gậy?')) return;
  await fetch('/api/clear', { method: 'POST' });
  loadStats();
  refresh();
}

// ---------- Tạo file .xlsx (zip không nén + XML) ----------
const CRC_TABLE = (() => {
  const t = new Uint32Array(256);
  for (let n = 0; n < 256; n++) {
    let c = n;
    for (let k = 0; k < 8; k++) c = (c & 1) ? (0xEDB88320 ^ (c >>> 1)) : (c >>> 1);
    t[n] = c >>> 0;
  }
  return t;
})();

function crc32(b) {
  let c = 0xFFFFFFFF;
  for (let i = 0; i < b.length; i++) c = CRC_TABLE[(c ^ b[i]) & 0xFF] ^ (c >>> 8);
  return (c ^ 0xFFFFFFFF) >>> 0;
}

function makeZip(files) {
  const enc = new TextEncoder();
  const parts = [], central = [];
  let offset = 0;
  for (const f of files) {
    const name = enc.encode(f.name), data = enc.encode(f.text), crc = crc32(data);
    const h = new DataView(new ArrayBuffer(30));
    h.setUint32(0, 0x04034b50, true); h.setUint16(4, 20, true); h.setUint16(6, 0, true);
    h.setUint16(8, 0, true); h.setUint16(10, 0, true); h.setUint16(12, 33, true);
    h.setUint32(14, crc, true); h.setUint32(18, data.length, true); h.setUint32(22, data.length, true);
    h.setUint16(26, name.length, true); h.setUint16(28, 0, true);
    parts.push(h, name, data);

    const c = new DataView(new ArrayBuffer(46));
    c.setUint32(0, 0x02014b50, true); c.setUint16(4, 20, true); c.setUint16(6, 20, true);
    c.setUint16(8, 0, true); c.setUint16(10, 0, true); c.setUint16(12, 0, true); c.setUint16(14, 33, true);
    c.setUint32(16, crc, true); c.setUint32(20, data.length, true); c.setUint32(24, data.length, true);
    c.setUint16(28, name.length, true); c.setUint16(30, 0, true); c.setUint16(32, 0, true);
    c.setUint16(34, 0, true); c.setUint16(36, 0, true); c.setUint32(38, 0, true); c.setUint32(42, offset, true);
    central.push(c, name);
    offset += 30 + name.length + data.length;
  }
  const cdSize = central.reduce((a, p) => a + p.byteLength, 0);
  const e = new DataView(new ArrayBuffer(22));
  e.setUint32(0, 0x06054b50, true); e.setUint16(4, 0, true); e.setUint16(6, 0, true);
  e.setUint16(8, files.length, true); e.setUint16(10, files.length, true);
  e.setUint32(12, cdSize, true); e.setUint32(16, offset, true); e.setUint16(20, 0, true);
  return new Blob([...parts, ...central, e],
    { type: 'application/vnd.openxmlformats-officedocument.spreadsheetml.sheet' });
}

function esc(s) {
  return String(s).replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;').replace(/"/g, '&quot;');
}

function colName(i) {
  let s = ''; i++;
  while (i > 0) { const m = (i - 1) % 26; s = String.fromCharCode(65 + m) + s; i = Math.floor((i - 1) / 26); }
  return s;
}

function sheetXml(rows, widths) {
  let x = '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>' +
    '<worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main">';
  if (widths && widths.length) {
    x += '<cols>' + widths.map((w, i) =>
      '<col min="' + (i + 1) + '" max="' + (i + 1) + '" width="' + w + '" customWidth="1"/>').join('') + '</cols>';
  }
  x += '<sheetData>';
  rows.forEach((row, r) => {
    x += '<row r="' + (r + 1) + '">';
    row.forEach((v, c) => {
      if (v === null || v === undefined || v === '') return;
      const ref = colName(c) + (r + 1);
      const isNum = typeof v === 'number' || /^-?\d+(\.\d+)?$/.test(v);
      x += isNum
        ? '<c r="' + ref + '"><v>' + v + '</v></c>'
        : '<c r="' + ref + '" t="inlineStr"><is><t>' + esc(v) + '</t></is></c>';
    });
    x += '</row>';
  });
  return x + '</sheetData></worksheet>';
}

function buildXlsx(sheets) {
  const files = [];
  files.push({ name: '[Content_Types].xml', text:
    '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>' +
    '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">' +
    '<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>' +
    '<Default Extension="xml" ContentType="application/xml"/>' +
    '<Override PartName="/xl/workbook.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml"/>' +
    sheets.map((s, i) => '<Override PartName="/xl/worksheets/sheet' + (i + 1) +
      '.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml"/>').join('') +
    '</Types>' });
  files.push({ name: '_rels/.rels', text:
    '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>' +
    '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">' +
    '<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument" Target="xl/workbook.xml"/>' +
    '</Relationships>' });
  files.push({ name: 'xl/workbook.xml', text:
    '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>' +
    '<workbook xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main" ' +
    'xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships"><sheets>' +
    sheets.map((s, i) => '<sheet name="' + esc(s.name) + '" sheetId="' + (i + 1) + '" r:id="rId' + (i + 1) + '"/>').join('') +
    '</sheets></workbook>' });
  files.push({ name: 'xl/_rels/workbook.xml.rels', text:
    '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>' +
    '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">' +
    sheets.map((s, i) => '<Relationship Id="rId' + (i + 1) +
      '" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet" Target="worksheets/sheet' +
      (i + 1) + '.xml"/>').join('') +
    '</Relationships>' });
  sheets.forEach((s, i) => files.push({ name: 'xl/worksheets/sheet' + (i + 1) + '.xml', text: sheetXml(s.rows, s.widths) }));
  return makeZip(files);
}

function saveBlob(blob, name) {
  const a = document.createElement('a');
  a.href = URL.createObjectURL(blob);
  a.download = name;
  document.body.appendChild(a);
  a.click();
  setTimeout(() => { URL.revokeObjectURL(a.href); a.remove(); }, 2000);
}

async function downloadExcel() {
  const btn = $('btnExcel');
  btn.disabled = true;
  btn.textContent = 'Đang tạo file…';
  try {
    await refresh();
    const stats = (await getCsv('/thongke.csv')).slice(1);
    const data = [...(await getCsv('/dulieu_old.csv')).slice(1), ...(await getCsv('/dulieu.csv')).slice(1)];

    const statsRows = [['Bắt đầu', 'Kết thúc', 'Tổng số lần phát hiện', 'Siêu âm #1', 'Siêu âm #2', 'Quang GY-53', 'Khoảng cách nhỏ nhất (cm)'], ...stats];
    if (last) {
      statsRows.push([last.win.start, last.now + ' (đang đo)', last.win.total,
        last.win.s[0], last.win.s[1], last.win.s[2], last.win.min]);
    }

    const totals = stats.map(r => Number(r[2]) || 0);
    const sum = totals.reduce((a, b) => a + b, 0);
    const summary = [
      ['THỐNG KÊ GẬY HỖ TRỢ NGƯỜI KHIẾM THỊ', ''],
      ['Thời điểm xuất file', last ? last.now : ''],
      ['Ngưỡng cảnh báo (cm)', last ? last.threshold : 30],
      ['Số khoảng 5 phút đã hoàn thành', stats.length],
      ['Tổng số lần phát hiện vật cản (các khoảng đã hoàn thành)', sum],
      ['Trung bình mỗi 5 phút', stats.length ? Math.round(sum / stats.length * 100) / 100 : 0],
      ['Nhiều nhất trong 1 khoảng 5 phút', totals.length ? Math.max(...totals) : 0],
      ['Số dòng dữ liệu khoảng cách', data.length],
    ];

    const dataRows = [['Thời gian', 'Siêu âm #1 (cm)', 'Siêu âm #2 (cm)', 'Quang GY-53 (cm)', 'Có vật cản (1/0)', 'Lần phát hiện mới (1/0)'], ...data];

    const blob = buildXlsx([
      { name: 'Tổng hợp', rows: summary, widths: [52, 24] },
      { name: 'Thống kê 5 phút', rows: statsRows, widths: [22, 32, 22, 12, 12, 14, 26] },
      { name: 'Dữ liệu khoảng cách', rows: dataRows, widths: [22, 16, 16, 18, 16, 22] },
    ]);
    const stamp = new Date().toISOString().slice(0, 16).replace(/[-:T]/g, '');
    saveBlob(blob, 'thong_ke_gay_' + stamp + '.xlsx');
  } catch (e) {
    alert('Không tạo được file Excel: ' + e);
  }
  btn.disabled = false;
  btn.textContent = 'Tải file Excel (.xlsx)';
}

syncTime().then(() => { refresh(); loadStats(); });
setInterval(refresh, 1000);
setInterval(loadStats, 30000);
</script>
</body>
</html>
)rawliteral";
