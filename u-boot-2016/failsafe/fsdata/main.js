// SPDX-License-Identifier: GPL-2.0
'use strict';
const byId = id => document.getElementById(id);
const all = selector => document.querySelectorAll(selector);
const meter = document.querySelector('progress');
const statusBox = document.querySelector('aside');
const saved = new Set();
let capacity = 0, dataBytes = 0;
let busy = false;
const errors = {
  busy: '正在执行其他操作，请稍后重试。',
  board: '板型与 CKB01 不符，已停止。',
  spi: '无法核实 SPI 型号、分区或读取当前引导器。',
  package: '板型、SPI 布局或升级包校验不通过，未擦写。',
  flash: '引导器擦写或读回失败。不要断电，保持本页并检查串口。',
  layout: '未通过容量、双盘身份、写保护或 AIR5ROOT 布局检查，未写入。',
  write: '系统盘写入、同步或读回失败。保留备份并检查串口。',
  stock: '原厂盘写保护、FAT 布局或 FIT 校验不通过，未写入。',
  checksum: '镜像 SHA-256 不一致，未写入。',
  internal: '内置盘启动失败，请查看运行日志中的 GPIO、LUN0 和 FIT 检查结果。',
  session: '备份会话已失效，请重新检测并备份。',
  external: '未从外置 U 盘第一个 FAT 分区读取到有效的 Air 5 FIT。',
  fit: 'FIT、内核地址、校验值或设备树不匹配。',
  gadget: '未找到可识别的内置启动盘。请拔掉外盘，冷启动后重试。',
  read: '读取失败，请检查虚拟盘是否就绪。'
};

function message(text, error = false) {
  byId('message').textContent = text;
  statusBox.classList.toggle('error', error);
}
function size(n) { return (n / 1048576) + ' MiB'; }

all('nav button').forEach(button => button.onclick = () => {
  all('nav button').forEach(b => b.setAttribute('aria-pressed', b === button));
  all('section').forEach(s => s.hidden = s.id !== button.dataset.tab);
  if (button.dataset.tab === 'logs') readLog();
});

function request(op, body, title, done, sha) {
  if (busy) return;
  const path = '/air5/' + op;
  const xhr = new XMLHttpRequest();
  const download = !body;
  xhr.open(download ? 'GET' : 'POST', path);
  xhr.responseType = download ? 'blob' : 'json';
  if (body) xhr.setRequestHeader('X-Air5-Action', path);
  if (sha) xhr.setRequestHeader('X-Air5-SHA256', sha);
  setBusy(true);
  message(title);
  meter.hidden = false;
  meter.removeAttribute('value');
  statusBox.scrollIntoView({block: 'nearest'});
  (download ? xhr : xhr.upload).onprogress = e => {
    if (e.lengthComputable && e.total > 1) meter.value = 100 * e.loaded / e.total;
  };
  xhr.upload.onload = () => {
    meter.removeAttribute('value');
    if (op === 'restore' || op === 'update' || op === 'stock') message('正在校验、写入和读回。请勿断电。');
  };
  xhr.onload = () => {
    const result = xhr.response;
    if (xhr.status !== 200 || !result || (!download && !result.ok)) {
      message(errors[result && result.error] || (download ? errors.read : '请求失败，请检查串口和镜像大小。'), true);
      return;
    }
    done(result, xhr.getResponseHeader('X-Air5-SHA256'));
  };
  xhr.onerror = () => message(['restore', 'update', 'stock'].includes(op)
    ? '写入结果未知。不要断电，请查看运行日志和串口。'
    : '连接中断，请检查网线并查看运行日志。', true);
  xhr.onloadend = () => {
    setBusy(false);
  };
  xhr.send(body || null);
}

function booted() { message('校验通过，正在启动。请从串口查看启动结果。'); }
byId('ram').onclick = () => {
  const file = byId('fit').files[0];
  if (!file || !file.size || file.size > 40 * 1048576) return message('请选择不超过 40 MiB 的 ITB。', true);
  request('ram', file, '正在上传并校验 FIT…', booted);
};
byId('check').onclick = () => request('check', '1', '正在读取内置启动盘并检查 FIT…', () => {
  message('LUN0 的 FIT 校验通过，未启动。可在运行日志中查看枚举与 LUN1 状态。');
  document.querySelector('[data-tab="logs"]').click();
});
byId('internal').onclick = () => request('internal', '1', '正在等待 SDX55 虚拟盘，读取并校验 LUN0…', booted);
byId('external').onclick = () => request('external', '1', '正在读取外置 U 盘…', booted);
byId('scan').onclick = () => {
  byId('disks').hidden = true;
  capacity = 0;
  saved.delete('data.img');
  saved.delete('boot.bin');
  request('scan', '1', '正在检测虚拟 U 盘…', info => {
    byId('mode').textContent = info.data ? '双盘模式 · LUN0 + LUN1' : '单盘模式 · LUN0';
    byId('stockPanel').hidden = !info.stock;
    byId('bootPolicy').textContent = info.stock ? '原厂 FAT16 · 可临时写入，断电恢复。' : '仅可下载 IPQ 内核与内存系统，或备份整盘。';
    byId('bootSize').textContent = size(info.boot);
    byId('dataSize').textContent = size(info.data);
    byId('data').hidden = !info.data;
    byId('upgrade').hidden = !info.write;
    byId('policy').textContent = info.write ? 'LUN1 · AIR5ROOT，可备份和写入。' : 'LUN1 未通过写入条件检查，仅可备份。';
    dataBytes = info.data;
    capacity = info.write ? info.data : 0;
    byId('disks').hidden = false;
    message('检测完成');
  });
};

function setBusy(value) {
  busy = value;
  meter.hidden = !value;
  all('section:not(#logs) button, section:not(#logs) input').forEach(b => b.disabled = value);
}

function saveFile(name, file) {
  const link = document.createElement('a');
  link.href = URL.createObjectURL(file);
  link.download = name;
  link.click();
  setTimeout(() => URL.revokeObjectURL(link.href), 60000);
}

let readingLog = false;
async function readLog() {
  if (readingLog) return;
  readingLog = true;
  const box = byId('console');
  byId('logStatus').textContent = '正在读取…';
  try {
    const res = await fetch('/syslog/poll', {cache: 'no-store'});
    if (!res.ok) throw Error();
    const tail = box.scrollHeight - box.scrollTop - box.clientHeight < 16;
    box.textContent = await res.text();
    if (tail) box.scrollTop = box.scrollHeight;
    byId('logStatus').textContent = '上次刷新 ' + new Date().toLocaleTimeString();
  } catch {
    byId('logStatus').textContent = '无法读取，已保留上次日志。';
  } finally { readingLog = false; }
}
byId('refresh').onclick = readLog;
byId('downloadLog').onclick = () => saveFile('air5-uboot.log',
  new Blob([byId('console').textContent], {type:'text/plain;charset=utf-8'}));
setInterval(() => { if (!byId('logs').hidden && !document.hidden) readLog(); }, 3000);

function saveBackup(name, file, sha) {
  if (!file.size || !/^[a-f0-9]{64}$/i.test(sha))
    return message('备份缺少有效数据或摘要。', true);
  saveFile('air5-' + name, file);
  saved.add(name);
  message('备份已传至浏览器。请确认文件保存完成并核对摘要。');
  byId('receipt').textContent = 'air5-' + name + ' · SHA-256\n' + sha;
}

async function backupData() {
  if (busy) return;
  setBusy(true);
  const parts = [];
  let pos = 0, sha;
  meter.value = 0;
  statusBox.scrollIntoView({block:'nearest'});
  message('正在连接内置系统盘…');
  try {
    const res = await fetch('/air5/backup', {method:'POST', body:'1',
      headers:{'X-Air5-Action':'/air5/backup'}});
    const meta = await res.json();
    if (!res.ok || !meta.ok) throw Error(errors[meta.error] || errors.read);
    if (meta.bytes !== dataBytes || !Number.isInteger(meta.id) || meta.chunk !== 2097152)
      throw Error('盘容量或分段参数发生变化，请重新检测。');
    while (pos < meta.bytes) {
      const expected = Math.min(meta.chunk, meta.bytes - pos);
      for (let attempt = 0; ; attempt++) {
        message('正在备份系统盘 · ' + size(pos) + ' / ' + size(meta.bytes) +
          (attempt ? ' · 重试 ' + attempt : ''));
        try {
          const response = await fetch('/air5/data.img', {cache:'no-store',
            headers:{'X-Air5-Session':String(meta.id), 'X-Air5-Offset':String(pos)},
            signal:AbortSignal.timeout(45000)});
          if (!response.ok) throw Error(errors[(await response.json()).error] || errors.read);
          const part = await response.blob();
          if (part.size !== expected) throw Error('分段长度不符');
          sha = response.headers.get('X-Air5-SHA256');
          parts.push(part);
          break;
        } catch (err) {
          if (attempt >= 3 || err.message === errors.session || err.message === errors.read) throw err;
          await new Promise(resolve => setTimeout(resolve, 500 * (attempt + 1)));
        }
      }
      pos += expected;
      meter.value = 100 * pos / meta.bytes;
    }
    saveBackup('data.img', new Blob(parts, {type:'application/octet-stream'}), sha);
  } catch (err) {
    message('系统盘备份中止于 ' + size(pos) + '。' + err.message + ' 请查看运行日志。', true);
  } finally { setBusy(false); }
}

all('[data-save]').forEach(button => button.onclick = () => {
  const name = button.dataset.save;
  saved.delete(name);
  byId('receipt').textContent = '';
  if (name === 'data.img') return backupData();
  request(name, null, '正在读取并下载备份…', (file, sha) => saveBackup(name, file, sha));
});

byId('stock').onclick = () => {
  const file = byId('stockFit').files[0], sha = byId('stockSum').value.trim();
  if (!saved.has('boot.bin')) return message('请先备份整个启动盘。', true);
  if (!file || !file.size || file.size > 14809 * 2048) return message('请选择能放入原厂 FAT16 盘的 ITB，最大 30,328,832 字节。', true);
  if (!/^[a-f0-9]{64}$/i.test(sha)) return message('请输入 ITB 的 64 位 SHA-256。', true);
  if (prompt('输入 AIR5 写入当前原厂虚拟盘并启动。断电后本次写入消失。') !== 'AIR5') return;
  request('stock', file, '正在上传临时启动镜像…', () => {
    message('已写入原厂虚拟盘并读回校验，正在启动。断电后恢复。');
  }, sha);
};

byId('restore').onclick = () => {
  const file = byId('image').files[0], sha = byId('sum').value.trim();
  if (!saved.has('data.img')) return message('请先备份系统盘。', true);
  if (!capacity || !file || file.size !== capacity) return message('请选择与系统盘等大的原始 IMG。', true);
  if (!/^[a-f0-9]{64}$/i.test(sha)) return message('请输入 64 位 SHA-256。', true);
  if (prompt('确认已保存备份，且系统与现有内核匹配。输入 AIR5 覆盖 LUN1。') !== 'AIR5') return;
  request('restore', file, '正在上传系统盘…', () => {
    saved.delete('data.img');
    message('系统盘已同步并逐块读回一致。拔掉外置 U 盘后重新上电。');
  }, sha);
};
byId('update').onclick = () => {
  const file = byId('loader').files[0];
  if (!saved.has('appsbl.bin')) return message('请先下载并保存当前引导器。', true);
  if (!file || file.size !== 655360) return message('请选择 640 KiB 的 Air 5 更新包。', true);
  if (prompt('确认已有外部编程器恢复手段。输入 APPSBL 更新唯一引导器。') !== 'APPSBL') return;
  request('update', file, '正在上传 U-Boot…', () => {
    saved.delete('appsbl.bin');
    message('APPSBL 已写入并读回一致，请手动重新上电。');
  });
};
