/* SPDX-License-Identifier: GPL-2.0-or-later */
'use strict';
const element = id => document.getElementById(id);
const tabs = Array.from(document.querySelectorAll('[role="tab"]'));
const onClick = (id, handler) => element(id).addEventListener('click', handler);
const windows = window.chrome?.webview;
const native = (action, details = {}) => {
  if (!windows) return window.webkit.messageHandlers.launcher.postMessage({action, ...details});
  const command = action === 'play' ? `play|${Number(details.high)}|${details.fps}` :
    action === 'download' ? `download|${details.url}|${details.digest}|${details.size}` : action;
  windows.postMessage(command);
};
const language = navigator.language.startsWith('zh') ? 'zh' : 'en';
let config;
let available;
let checking = false;
let downloading = false;
let inputsReady = false;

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
function check(open) {
  if (open) selectTab(element('tab-updates'), true);
  if (!config || checking || downloading) return;
  checking = true;
  status('正在检查 GitHub 更新…');
  element('retry').disabled = true;
  element('download').hidden = true;
  element('update-detail').hidden = true;
  native('refresh');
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
onClick('play', () => {
  if (!inputsReady) { selectTab(element('tab-package'), true); return; }
  native('play', {high:choice('quality') === '高画质', fps:Number(choice('fps'))});
});
onClick('download', () => {
  if (!available?.asset || downloading) return;
  downloading = true;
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
    check(false);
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
    const verified = await verifyReleaseManifestSignature(data);
    if (!verified) {
      available = null;
      status(data ? '更新清单签名无效，正在检查备用来源。' : '无法获取静态更新清单，可以继续游戏。');
      element('update-detail').hidden = true;
      element('download').hidden = true;
      if (data) native('fallback-release');
      return;
    }
    native('manifest-verified');
    available = releaseFromManifest(data, config?.tag, config?.platform, true);
    status(!data ? '无法获取静态更新清单，可以继续游戏。' : available ? `发现新版 ${available.tag.replace('original-native-', '')}` : '已是最新桌面版。');
    const notes = element('update-detail');
    notes.hidden = !available;
    notes.textContent = available ? available.notes + (available.asset ? '' : '\n此版本暂无适用的安装包。') : '';
    element('download').hidden = !available?.asset;
    element('download').disabled = false;
  } else if (kind === 'release') {
    available = release(data, config.tag, config.platform);
    status(!data ? '无法检查 GitHub 更新，可以继续游戏。' : available ? `发现新版 ${available.tag.replace('original-native-', '')}` : '已是最新桌面版。');
    const notes = element('update-detail');
    notes.hidden = !available;
    notes.textContent = available ? available.notes + (available.asset ? '' : '\n此版本暂无适用的安装包。') : '';
    element('download').hidden = !available?.asset;
    element('download').disabled = false;
  } else if (kind === 'checked') {
    checking = false;
    element('retry').disabled = downloading;
  } else if (kind === 'progress') {
    const received = Number(data?.received), total = Number(data?.total);
    if (Number.isSafeInteger(received) && Number.isSafeInteger(total) && received >= 0 && total > 0 && received <= total) {
      const progress = element('download-progress');
      progress.max = total;
      progress.value = received;
      const percent = Math.floor(received * 100 / total);
      element('download-progress-text').textContent = `${percent}% · ${(received / 1048576).toFixed(1)} / ${(total / 1048576).toFixed(1)} MB`;
    }
  } else if (kind === 'download') {
    downloading = false;
    element('cancel-download').hidden = true;
    element('download-progress').hidden = true;
    element('download-progress-text').hidden = true;
    element('retry').disabled = checking;
    element('download').disabled = false;
    if (data === 'cancelled') status('下载已取消，已保留可恢复的临时文件。');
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
    window.shuttleReceive({kind:event === 'news-cached' ? 'news' : event, data:payload, cached:event === 'news-cached'});
  } catch (error) {
    if (!(error instanceof SyntaxError)) throw error;
    if (event === 'release' || event === 'news') window.shuttleReceive({kind:event, data:null});
  }
});
native('ready');
