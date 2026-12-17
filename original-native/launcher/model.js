/* SPDX-License-Identifier: GPL-2.0-or-later */
'use strict';

const RELEASE_KEY_ID = 'r10-ed25519-20261215';
const RELEASE_PUBLIC_KEY = 'bR2DWCxpncZLoYpddysrPIVNIMN+B25RxsEH5NeXM8E=';

function canonicalJson(value) {
  if (Array.isArray(value)) return `[${value.map(canonicalJson).join(',')}]`;
  if (value && typeof value === 'object') {
    return `{${Object.keys(value).sort().map(key => `${JSON.stringify(key)}:${canonicalJson(value[key])}`).join(',')}}`;
  }
  return JSON.stringify(value);
}

function canonicalManifestPayload(manifest) {
  const payload = {...manifest};
  delete payload.signature;
  return new TextEncoder().encode(`${canonicalJson(payload)}\n`);
}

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
  const match = typeof tag === 'string' && /^original-native-(\d{1,3})\.(\d{1,3})\.(\d{1,3})(?:-([rt])(\d{1,5})(?:\.(\d{1,3}))?)?$/.exec(tag);
  const channel = match ? ({r:1,t:2}[match[4]] || 0) : 0;
  return match ? [Number(match[1]), Number(match[2]), Number(match[3]), channel, Number(match[5] || 0), Number(match[6] || 0)] : null;
}

function compareVersions(left, right) {
  const a = version(left), b = version(right);
  if (!a || !b) return null;
  for (let i = 0; i < a.length; i++) {
    if (a[i] !== b[i]) return a[i] > b[i] ? 1 : -1;
  }
  return 0;
}

function validDigest(value) {
  return typeof value === 'string' && /^sha256:[a-f0-9]{64}$/.test(value);
}

function signedManifest(data) {
  const signature = data?.signature;
  return signature && signature.algorithm === 'ed25519' && signature.key_id === RELEASE_KEY_ID &&
    typeof signature.value === 'string' &&
    /^[A-Za-z0-9+/]{86}==$/.test(signature.value);
}

async function verifyReleaseManifestSignature(data, publicKey = RELEASE_PUBLIC_KEY, expectedKeyId = RELEASE_KEY_ID) {
  if (!data || typeof data !== 'object' || Array.isArray(data)) return false;
  const signature = data.signature;
  if (!signature || signature.algorithm !== 'ed25519' || signature.key_id !== expectedKeyId ||
      typeof signature.value !== 'string' || !/^[A-Za-z0-9+/]{86}==$/.test(signature.value)) return false;
  const webCrypto = globalThis.crypto?.subtle;
  if (!webCrypto || typeof TextEncoder !== 'function') return false;
  try {
    const rawKey = Uint8Array.from(atob(publicKey), character => character.charCodeAt(0));
    const rawSignature = Uint8Array.from(atob(signature.value), character => character.charCodeAt(0));
    if (rawKey.length !== 32 || rawSignature.length !== 64) return false;
    const key = await webCrypto.importKey('raw', rawKey, {name: 'Ed25519'}, false, ['verify']);
    return await webCrypto.verify({name: 'Ed25519'}, key, rawSignature, canonicalManifestPayload(data));
  } catch {
    return false;
  }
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
      !validDigest(asset.digest)) return null;
  return {url, digest:asset.digest, size:asset.size};
}

function selectInstaller(assets, reuseInputs) {
  const offline = item => item.url.includes('-Offline-Setup-');
  return assets.find(item => offline(item) !== reuseInputs) || assets[0] || null;
}

function release(data, installed, platform, reuseInputs = false) {
  if (!data || data.draft !== false || data.prerelease !== false) return null;
  const remote = version(data.tag_name);
  const local = version(installed);
  if (!remote || !local) return null;
  if (compareVersions(data.tag_name, installed) <= 0) return null;
  const asset = Array.isArray(data.assets)
    ? data.assets.map(value => installer(value, data.tag_name, platform)).filter(Boolean) : [];
  const chosen = selectInstaller(asset, reuseInputs);
  return {tag:data.tag_name, notes:typeof data.body === 'string' ? data.body.slice(0, 12_000) : '', asset:chosen};
}

function manifestArtifact(artifact, tag, platform) {
  if (!artifact || artifact.platform !== platform || typeof tag !== 'string') return null;
  if (typeof artifact.url !== 'string' ||
      !Number.isSafeInteger(artifact.size) || artifact.size <= 0 || artifact.size >= 2 ** 31 ||
      !validDigest(artifact.sha256)) return null;
  let url;
  try { url = new URL(artifact.url); } catch { return null; }
  if (url.protocol !== 'https:' || url.username || url.password || url.port || url.search || url.hash ||
      !['github.com', 'release-assets.githubusercontent.com', 'down.pvz2shuttle.cn'].includes(url.hostname)) return null;
  const filename = url.pathname.split('/').pop();
  const expectedNames = platform === 'Windows-x64'
    ? ['PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-Windows-x64.exe',
       'PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-Windows-x64.exe']
    : platform === 'Windows-arm64'
      ? ['PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-Windows-arm64.exe',
         'PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-Windows-arm64.exe']
      : platform === 'macOS-x86_64'
        ? ['PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-macOS-x86_64.pkg']
        : platform === 'macOS-arm64'
          ? ['PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-macOS-arm64.pkg'] : [];
  if (!expectedNames.includes(filename)) return null;
  if (url.hostname === 'github.com' &&
      url.pathname !== `/MosesMuxiXie/pvz2-shuttle-native/releases/download/${tag}/${filename}`) return null;
  return {url:artifact.url, digest:artifact.sha256, size:artifact.size};
}

function releaseFromManifest(data, installed, platform, signatureVerified = false, reuseInputs = false) {
  if (!signatureVerified || !data || data.schema !== 1 || !signedManifest(data) || !Array.isArray(data.releases) || !version(installed)) return null;
  const candidates = data.releases.filter(item => item && typeof item.tag === 'string' &&
    item.game_version === '26.11.1' &&
    compareVersions(item.tag, installed) > 0 && Array.isArray(item.artifacts) &&
    item.artifacts.some(artifact => manifestArtifact(artifact, item.tag, platform)));
  candidates.sort((a, b) => compareVersions(b.tag, a.tag));
  const candidate = candidates[0];
  if (!candidate) return null;
  const artifacts = candidate.artifacts.map(item => manifestArtifact(item, candidate.tag, platform)).filter(Boolean);
  const asset = selectInstaller(artifacts, reuseInputs);
  return {tag:candidate.tag, notes:typeof candidate.notes === 'string' ? candidate.notes.slice(0, 12_000) : '', asset};
}

if (typeof module !== 'undefined') module.exports = {
  notices, release, releaseFromManifest, installer, compareVersions, signedManifest,
  canonicalJson, canonicalManifestPayload, verifyReleaseManifestSignature,
};
