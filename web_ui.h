#pragma once
#include <Arduino.h>

const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
<title>墨水屏 AI 电子宠物</title>
<style>
  :root { --bg:#f2efe9; --card:#fff; --ink:#1f1f1f; --red:#c62828; --muted:#6b7280; }
  * { box-sizing:border-box; font-family:-apple-system,BlinkMacSystemFont,"PingFang SC","Microsoft YaHei",sans-serif; }
  body { margin:0; padding:14px; background:var(--bg); color:var(--ink); display:flex; justify-content:center; }
  .wrap { width:100%; max-width:460px; display:flex; flex-direction:column; gap:12px; }
  .card { background:var(--card); border-radius:14px; padding:14px; box-shadow:0 4px 16px rgba(0,0,0,.06); }
  .title { display:flex; justify-content:space-between; align-items:center; font-weight:700; font-size:16px; margin-bottom:10px; }
  .badge { font-size:12px; color:#fff; background:var(--red); padding:2px 8px; border-radius:999px; }
  .epd-box { background:#e6e2d8; padding:8px; border-radius:10px; border:2px solid #2b2b2b; }
  canvas { width:100%; height:auto; image-rendering:pixelated; display:block; border-radius:4px; background:#f7f4ec; }
  .stats { display:grid; grid-template-columns:repeat(3,1fr); gap:8px; margin-top:10px; text-align:center; }
  .stat { background:#f8f7f4; border-radius:10px; padding:8px 4px; }
  .stat b { display:block; font-size:16px; }
  .stat span { font-size:12px; color:var(--muted); }
  .actions { display:grid; grid-template-columns:repeat(2,1fr); gap:8px; }
  button { border:0; border-radius:10px; padding:11px 12px; font-size:14px; font-weight:600; cursor:pointer; background:#1f1f1f; color:#fff; }
  button.sec { background:#ebe7df; color:#1f1f1f; }
  button.red { background:var(--red); color:#fff; }
  button:disabled { opacity:.55; cursor:wait; }
  .chat-row { display:flex; gap:8px; }
  input[type=text] { flex:1; border:1px solid #d4d0c7; border-radius:10px; padding:10px 12px; font-size:15px; outline:none; }
  .status { font-size:12px; color:var(--muted); min-height:18px; margin-top:6px; }
</style>
</head>
<body>
<div class="wrap">
  <div class="card">
    <div class="title">
      <span id="petTitle">墨墨 · 256×128 墨水屏预览</span>
      <span class="badge" id="emoBadge">happy</span>
    </div>
    <div class="epd-box">
      <canvas id="epd" width="256" height="128"></canvas>
    </div>
    <div class="stats">
      <div class="stat"><b id="sMood">--</b><span>心情</span></div>
      <div class="stat"><b id="sHunger">--</b><span>饥饿度</span></div>
      <div class="stat"><b id="sEnergy">--</b><span>精力</span></div>
    </div>
  </div>

  <div class="card">
    <form class="chat-row" id="chatForm">
      <input id="msgInput" type="text" maxlength="80" placeholder="跟墨墨说句话..." autocomplete="off">
      <button type="submit" id="sendBtn">发送</button>
    </form>
    <div class="status" id="statusText">就绪</div>
  </div>

  <div class="card">
    <div class="actions">
      <button type="button" onclick="doAction('feed')">🍖 喂食</button>
      <button type="button" class="sec" onclick="doAction('pet')">👋 摸头</button>
      <button type="button" class="red" onclick="doPhoto()">📷 拍照配文</button>
      <button type="button" class="sec" onclick="doSyncEpd()">📺 同步墨水屏</button>
    </div>
  </div>
</div>

<script>
const canvas = document.getElementById('epd');
const ctx = canvas.getContext('2d');
const statusEl = document.getElementById('statusText');

function setBusy(busy, msg) {
  statusEl.textContent = msg || '';
  document.querySelectorAll('button').forEach(b => b.disabled = busy);
}

async function refreshCanvas() {
  const res = await fetch('/api/canvas.bin?t=' + Date.now());
  const buf = new Uint8Array(await res.arrayBuffer());
  const img = ctx.createImageData(256, 128);
  const d = img.data;
  for (let y = 0; y < 128; y++) {
    for (let x = 0; x < 256; x++) {
      const byteIdx = y * 32 + (x >> 3);
      const bitMask = 0x80 >> (x & 7);
      const isBlack = (buf[byteIdx] & bitMask) !== 0;
      const isRed = (buf[4096 + byteIdx] & bitMask) !== 0;
      const p = (y * 256 + x) * 4;
      if (isRed) {
        d[p] = 198; d[p+1] = 40; d[p+2] = 40;
      } else if (isBlack) {
        d[p] = 24; d[p+1] = 24; d[p+2] = 24;
      } else {
        d[p] = 247; d[p+1] = 244; d[p+2] = 236;
      }
      d[p+3] = 255;
    }
  }
  ctx.putImageData(img, 0, 0);
}

async function refreshState() {
  const res = await fetch('/api/state?t=' + Date.now());
  const s = await res.json();
  document.getElementById('sMood').textContent = s.mood;
  document.getElementById('sHunger').textContent = s.hunger;
  document.getElementById('sEnergy').textContent = s.energy;
  document.getElementById('emoBadge').textContent = s.emotion;
  if (s.epdStatus) {
    statusEl.textContent = s.epdStatus;
  }
  await refreshCanvas();
}

document.getElementById('chatForm').addEventListener('submit', async (e) => {
  e.preventDefault();
  const input = document.getElementById('msgInput');
  const text = input.value.trim();
  if (!text) return;
  setBusy(true, '墨墨正在呼叫 DeepSeek 思考...');
  try {
    const res = await fetch('/api/chat', {
      method: 'POST',
      headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
      body: 'msg=' + encodeURIComponent(text)
    });
    const data = await res.json();
    input.value = '';
    statusEl.textContent = data.ok ? '已更新回复' : ('提示: ' + (data.error || '请求失败'));
    await refreshState();
    setTimeout(refreshState, 5000);
    setTimeout(refreshState, 11000);
  } catch (err) {
    statusEl.textContent = '网络错误: ' + err;
  } finally {
    setBusy(false, statusEl.textContent);
  }
});

async function doAction(type) {
  setBusy(true, '处理中...');
  try {
    const res = await fetch('/api/action?type=' + encodeURIComponent(type), { method: 'POST' });
    const data = await res.json();
    statusEl.textContent = data.ok ? '完成' : ('提示: ' + (data.error || '失败'));
    await refreshState();
    setTimeout(refreshState, 5000);
    setTimeout(refreshState, 11000);
  } catch (err) {
    statusEl.textContent = '网络错误: ' + err;
  } finally {
    setBusy(false, statusEl.textContent);
  }
}

async function doPhoto() {
  setBusy(true, '正在拍照并让 DeepSeek 配文...');
  try {
    const res = await fetch('/api/photo', { method: 'POST' });
    const data = await res.json();
    statusEl.textContent = data.ok ? '拍照并配文完成' : ('拍照提示: ' + (data.error || '失败'));
    await refreshState();
    setTimeout(refreshState, 5000);
    setTimeout(refreshState, 11000);
  } catch (err) {
    statusEl.textContent = '网络错误: ' + err;
  } finally {
    setBusy(false, statusEl.textContent);
  }
}

async function doSyncEpd() {
  setBusy(true, '正在搜索并同步到实体墨水屏...');
  try {
    await fetch('/api/sync_epd', { method: 'POST' });
    setTimeout(refreshState, 3000);
    setTimeout(refreshState, 8000);
    setTimeout(refreshState, 14000);
  } catch (err) {
    statusEl.textContent = '网络错误: ' + err;
  } finally {
    setBusy(false, statusEl.textContent);
  }
}

refreshState();
</script>
</body>
</html>
)rawliteral";
