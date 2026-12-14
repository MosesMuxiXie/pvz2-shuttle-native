/* SPDX-License-Identifier: GPL-2.0-or-later */
'use strict';

function notices(manifest, language) {
  if (!manifest || !Array.isArray(manifest.live_notices)) return null;
  const localized = (item, field) => {
    for (const code of language === 'en' ? ['en', 'zh'] : ['zh', 'en']) {
      const value = item?.[`${field}_${code}`];
      if (typeof value === 'string' && value.trim()) return value.slice(0, 24_000).trim();
    }
    return '';
  };
  const live = manifest.live_notices.slice(0, 50).map(item => ({
    title: localized(item, 'title'), body: localized(item, 'body'),
  })).filter(item => item.title && item.body);
  return {live, news: localized(manifest, 'news'), notes: localized(manifest, 'update_ann')};
}

function version(tag) {
  const match = typeof tag === 'string' && /^original-native-(\d{1,3})\.(\d{1,3})\.(\d{1,3})(?:-r(\d{1,5})(?:\.(\d{1,3}))?)?$/.exec(tag);
  return match ? [Number(match[1]), Number(match[2]), Number(match[3]), Number(match[4] || 0), Number(match[5] || 0)] : null;
}

function installer(asset, tag, platform) {
  const match = version(tag);
  if (!asset || !match || !/^(macOS-(arm64|x86_64)|Windows-(arm64|x64))$/.test(platform)) return null;
  const extension = platform.startsWith('macOS') ? 'pkg' : 'exe';
  const name = `PvZ2SHUTTLE-OriginalNative-Setup-${match.slice(0, 3).join('.')}-${platform}.${extension}`;
  const url = `https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/${tag}/${asset.name}`;
  const offline = name.replace('-Setup-', '-Offline-Setup-');
  if ((asset.name !== name && !(platform.startsWith('Windows') && asset.name === offline)) || asset.state !== 'uploaded' || asset.browser_download_url !== url ||
      !Number.isSafeInteger(asset.size) || asset.size <= 0 || asset.size >= 2 ** 31 ||
      !/^sha256:[a-f0-9]{64}$/.test(asset.digest)) return null;
  return {url, digest:asset.digest, size:asset.size};
}

function release(data, installed, platform) {
  if (!data || data.draft !== false || data.prerelease !== false) return null;
  const remote = version(data.tag_name);
  const local = version(installed);
  if (!remote || !local) return null;
  const changed = remote.findIndex((number, index) => number !== local[index]);
  if (changed < 0 || remote[changed] < local[changed]) return null;
  const asset = Array.isArray(data.assets)
    ? data.assets.map(value => installer(value, data.tag_name, platform)).filter(Boolean) : [];
  const chosen = asset.find(value => value.url.includes('-Offline-Setup-')) || asset[0] || null;
  return {tag:data.tag_name, notes:typeof data.body === 'string' ? data.body.slice(0, 12_000) : '', asset:chosen};
}

if (typeof module !== 'undefined') module.exports = {notices, release, installer};
