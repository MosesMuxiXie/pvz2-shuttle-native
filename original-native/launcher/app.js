/* SPDX-License-Identifier: GPL-2.0-or-later */
'use strict';
const element = id => document.getElementById(id);
const tabs = Array.from(document.querySelectorAll('[role="tab"]'));
const onClick = (id, handler) => element(id).addEventListener('click', handler);
const windows = window.chrome?.webview;
const native = (action, details = {}) => {
  if (!windows) return window.webkit.messageHandlers.launcher.postMessage({action, ...details});
  const command = action === 'play' ? `play|${details.lowMemory ? 2 : Number(details.high)}|${details.fps}` :
    action === 'download' ? `download|${details.url}|${details.digest}|${details.size}` : action;
  windows.postMessage(command);
};
const language = navigator.language.startsWith('zh') ? 'zh' : 'en';
let config;
let available;
let checking = false;
let downloading = false;
let inputsReady = false;
let downloadSample;
let updateGeneration = 0;
let liveUpdateReceived = false;
let fallbackPending = false;
const RELEASE_CACHE_KEY = 'r10.verified-release-manifest.v1';

function cachedReleaseManifest() {
  try {
    const raw = localStorage.getItem(RELEASE_CACHE_KEY);
    if (!raw || raw.length > 512 * 1024) return null;
    const manifest = JSON.parse(raw);
    return manifest?.schema === 1 && Array.isArray(manifest.releases) ? manifest : null;
  } catch {
    return null;
  }
}

function cacheReleaseManifest(manifest) {
  try {
    const raw = JSON.stringify(manifest);
    if (raw.length <= 512 * 1024) localStorage.setItem(RELEASE_CACHE_KEY, raw);
  } catch {}
}

function selectTab(active, focus = false) {
  for (const tab of tabs) {
    const selected = tab === active;
    tab.setAttribute('aria-selected', String(selected));
    tab.tabIndex = selected ? 0 : -1;
    element(tab.getAttribute('aria-controls')).hidden = !selected;
  }
  if (focus) active.focus();
}
for (const tab of tabs) {
  tab.addEventListener('click', () => selectTab(tab));
  tab.addEventListener('keydown', event => {
    const offset = event.key === 'ArrowRight' || event.key === 'ArrowDown' ? 1 : event.key === 'ArrowLeft' || event.key === 'ArrowUp' ? -1 : 0;
    if (!offset) return;
    event.preventDefault();
    selectTab(tabs[(tabs.indexOf(tab) + offset + tabs.length) % tabs.length], true);
  });
}
function appendNotice(title, body) {
  const card = document.createElement('article');
  card.className = 'card';
  const heading = document.createElement('h2');
  heading.textContent = title;
  const content = document.createElement('p');
  content.className = 'feed-text';
  content.textContent = body;
  card.append(heading, content);
  element('game-notices').append(card);
}
function status(text) {
  element('notice-status').textContent = text;
  element('update-status').textContent = text;
}
function check(open, automatic = false) {
  if (open) selectTab(element('tab-updates'), true);
  if (!config || checking || downloading || fallbackPending) return;
  checking = true;
  liveUpdateReceived = false;
  updateGeneration++;
  available = null;
  status('正在检查桌面版更新…');
  element('retry').disabled = true;
  element('download').hidden = true;
  element('update-detail').hidden = true;
  native(windows && automatic ? 'refresh-auto' : 'refresh');
}
function choice(name) { return document.querySelector(`input[name="${name}"]:checked`).value; }
onClick('see-update', () => selectTab(element('tab-updates'), true));
onClick('refresh', () => check(false));
onClick('check-update', () => check(true));
onClick('retry', () => check(true));
onClick('cancel-download', () => {
  if (!downloading) return;
  native('cancel-download');
  status('正在取消下载，已保留可恢复的临时文件。');
});
onClick('saves', () => native('saves'));
onClick('show-log', () => native('show-log'));
onClick('export-diagnostics', () => native('export-diagnostics'));
onClick('import-inputs', () => {
  element('import-inputs').disabled = true;
  native('inputs');
});
const lowMemory = element('low-memory');
lowMemory.addEventListener('change', () => {
  for (const field of document.querySelectorAll('.settings fieldset')) {
    field.disabled = lowMemory.checked;
    field.style.opacity = lowMemory.checked ? '.5' : '';
  }
});
onClick('play', () => {
  if (!inputsReady) { selectTab(element('tab-package'), true); return; }
  if (lowMemory.checked) return native('play', {high:false, fps:30, lowMemory:true});
  native('play', {high:choice('quality') === '高画质', fps:Number(choice('fps'))});
});
onClick('download', () => {
  if (!available?.asset || downloading) return;
  downloading = true;
  downloadSample = null;
  element('download').disabled = true;
  element('cancel-download').hidden = false;
  element('retry').disabled = true;
  element('download-progress').hidden = false;
  element('download-progress').value = 0;
  element('download-progress').max = available.asset.size;
  element('download-progress-text').hidden = false;
  element('download-progress-text').textContent = '正在准备下载…';
  status('正在下载更新…');
  native('download', available.asset);
});

window.shuttleReceive = async function ({kind, data, cached = false}) {
  if (kind === 'config') {
    config = data;
    if (data.high === false) document.querySelector('input[name="quality"][value="标准"]').checked = true;
    element('installed-version').textContent = data.tag.replace('original-native-', '桌面版 ');
    check(false, true);
  } else if (kind === 'diagnostics') {
    element('diagnostics-status').textContent = data === true
      ? '已打开本地诊断摘要，仅含运行指标和错误代码。' : '无法导出或打开摘要，请查看诊断日志。';
  } else if (kind === 'inputs') {
    inputsReady = data.ready;
    element('data-status').textContent = inputsReady ? (data.bundled ? '随安装包提供 · 已就绪' : '已就绪') : '需要导入游戏数据';
    element('import-inputs').hidden = inputsReady;
    element('import-inputs').disabled = false;
    element('play').textContent = inputsReady ? '开始游戏' : '设置游戏文件';
  } else if (kind === 'background') {
    if (/^data:image\/jpeg;base64,[a-zA-Z0-9+/=]+$/.test(data)) {
      document.querySelector('.launcher').style.setProperty('--game-background', `url('${data}')`);
    }
  } else if (kind === 'news') {
    const feed = notices(data, language);
    element('news-status').textContent = feed ? (cached ? '显示上次获取的官方公告' : '') : '暂时无法获取游戏公告。';
    if (!feed) return;
    if (windows && !cached) native('cache-news');
    element('game-notices').replaceChildren();
    for (const item of feed.live) appendNotice(item.title, item.body);
    if (feed.news) appendNotice('最新通知', feed.news);
    if (feed.notes) appendNotice('游戏版本说明', feed.notes);
  } else if (kind === 'manifest') {
    const generation = updateGeneration;
    const verified = data?.schema === 1 && Array.isArray(data.releases) &&
      await verifyReleaseManifestSignature(data);
    if (generation !== updateGeneration) return;
    if (!verified) {
      available = null;
      status(cached ? '已忽略签名无效的本地缓存。' : '更新清单校验失败，正在检查备用来源。');
      element('update-detail').hidden = true;
      element('download').hidden = true;
      if (!cached) {
        fallbackPending = true;
        native('fallback-release');
      }
      return;
    }
    if (!cached) {
      liveUpdateReceived = true;
      cacheReleaseManifest(data);
      native('manifest-verified');
    }
    available = releaseFromManifest(data, config?.tag, config?.platform, true, inputsReady);
    status((cached ? '已验证缓存 · ' : '') + (available ? `发现新版 ${available.tag.replace('original-native-', '')}` : '已是最新桌面版。'));
    const notes = element('update-detail');
    notes.hidden = !available;
    notes.textContent = available ? available.notes + (available.asset ? '' : '\n此版本暂无适用的安装包。') : '';
    element('download').hidden = !available?.asset;
    element('download').disabled = false;
  } else if (kind === 'release') {
    fallbackPending = false;
    if (data) liveUpdateReceived = true;
    available = release(data, config.tag, config.platform, inputsReady);
    status(!data ? '无法检查 GitHub 更新，可以继续游戏。' : available ? `发现新版 ${available.tag.replace('original-native-', '')}` : '已是最新桌面版。');
    const notes = element('update-detail');
    notes.hidden = !available;
    notes.textContent = available ? available.notes + (available.asset ? '' : '\n此版本暂无适用的安装包。') : '';
    element('download').hidden = !available?.asset;
    element('download').disabled = false;
  } else if (kind === 'checked') {
    checking = false;
    element('retry').disabled = downloading;
    if (!liveUpdateReceived) {
      const cached = cachedReleaseManifest();
      if (cached) void window.shuttleReceive({kind:'manifest', data:cached, cached:true});
    }
  } else if (kind === 'progress') {
    const received = Number(data?.received), total = Number(data?.total);
    if (downloading && total === available?.asset?.size && Number.isSafeInteger(received) && Number.isSafeInteger(total) && received >= 0 && total > 0 && received <= total) {
      const progress = element('download-progress');
      progress.max = total;
      progress.value = received;
      const percent = Math.floor(received * 100 / total);
      const now = performance.now();
      if (!downloadSample || received < downloadSample.received) downloadSample = {received, now};
      const elapsed = now - downloadSample.now;
      if (elapsed >= 500) {
        downloadSample = {received, now, rate:(received - downloadSample.received) * 1000 / elapsed};
      }
      const mib = bytes => (bytes / 1048576).toFixed(1);
      const speed = downloadSample.rate == null ? '测速中' : `${mib(downloadSample.rate)} MiB/s`;
      element('download-progress-text').textContent = `${percent}% · ${mib(received)} / ${mib(total)} MiB · 剩余 ${mib(total - received)} MiB · ${speed}`;
    }
  } else if (kind === 'download') {
    downloading = false;
    element('cancel-download').hidden = true;
    element('download-progress').hidden = true;
    element('download-progress-text').hidden = true;
    element('retry').disabled = checking;
    element('download').disabled = false;
    if (data === 'cancelled') status('下载已取消，已保留可恢复的临时文件。');
    else if (data === 'disk-full') status('DISK-001 · 临时目录空间不足。请释放空间后重试，现有安装已保留。');
    else if (data === 'preserve-failed') status('无法保留内置游戏数据。请检查磁盘空间后重试。');
    else status(data ? '安装包校验通过，已打开系统安装器。' : '下载或校验失败，请重试。');
  }
};
if (windows) windows.addEventListener('message', ({data}) => {
  if (typeof data !== 'string') return;
  const split = data.indexOf('\n');
  const event = split < 0 ? data : data.slice(0, split);
  try {
    const payload = split < 0 ? null : JSON.parse(data.slice(split + 1));
    window.shuttleReceive({kind:event.replace(/-cached$/, ''), data:payload, cached:event.endsWith('-cached')});
  } catch (error) {
    if (!(error instanceof SyntaxError)) throw error;
    if (event === 'release' || event === 'news') window.shuttleReceive({kind:event, data:null});
    if (event === 'manifest' || event === 'manifest-cached') window.shuttleReceive({kind:'manifest', data:null, cached:event === 'manifest-cached'});
  }
});
native('ready');
