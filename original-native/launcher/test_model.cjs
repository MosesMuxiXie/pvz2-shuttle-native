const test = require('node:test');
const assert = require('node:assert/strict');
const {generateKeyPairSync, sign} = require('node:crypto');
const {
  notices, release, releaseFromManifest, installer, compareVersions,
  canonicalManifestPayload, verifyReleaseManifestSignature,
} = require('./model.js');
const digest = 'sha256:' + 'a'.repeat(64);
const tag = 'original-native-26.11.1-r12';
const file = 'PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-macOS-x86_64.pkg';
const url = `https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/${tag}/${file}`;
const candidate = {tag_name: tag, body: 'Changes', draft: false, prerelease: false, assets: [
  {name: file, size: 500, state: 'uploaded', digest, browser_download_url: url},
]};

test('official game notice fields preserve text and fall back by locale', () => {
  const result = notices({version:'26.11.1', news_zh:'通知', update_ann_en:'Notes', live_notices:[
    {title_en:'First', body_en:'<img src=x onerror=alert(1)>\n1. Next'}, {}, null,
  ]}, 'zh');
  assert.deepEqual(result.live, [{title:'First',body:'<img src=x onerror=alert(1)>\n1. Next'}]);
  assert.equal(result.news, '通知');
  assert.equal(result.notes, 'Notes');
  assert.equal(notices({live_notices:'unexpected'}, 'en'), null);
});

test('only a newer stable release with a verified exact platform asset can be installed', () => {
  assert.deepEqual(release(candidate, 'original-native-26.11.1-r4', 'macOS-x86_64'), {tag, notes:'Changes',asset:{url, digest, size:500}});
  assert.equal(release(candidate, 'original-native-26.11.1-r12', 'macOS-x86_64'), null);
  assert.equal(release(candidate, 'original-native-26.11.1-r13', 'macOS-x86_64'), null);
  const decimalTag = 'original-native-26.11.1-r9.2';
  const decimalName = 'PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-macOS-x86_64.pkg';
  const decimalUrl = `https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/${decimalTag}/${decimalName}`;
  const decimalRelease = {...candidate, tag_name:decimalTag, assets:[{
    name:decimalName, size:500, state:'uploaded', digest, browser_download_url:decimalUrl,
  }]};
  assert.equal(release(decimalRelease, 'original-native-26.11.1-r9', 'macOS-x86_64').tag, decimalTag);
  assert.equal(release(decimalRelease, 'original-native-26.11.1-r9.1', 'macOS-x86_64').tag, decimalTag);
  assert.equal(release(decimalRelease, decimalTag, 'macOS-x86_64'), null);
  assert.equal(release({...candidate, prerelease:true}, 'original-native-26.11.1-r4', 'macOS-x86_64'), null);
  assert.equal(release(candidate, 'original-native-26.11.1-r4', 'macOS-arm64').asset, null);
  assert.equal(installer({...candidate.assets[0], browser_download_url:url.replace('github.com','elsewhere.example')},tag,'macOS-x86_64'),null);
});

test('static release manifests require verification and use numeric platform-specific versions', () => {
  assert.equal(compareVersions('original-native-26.11.1-r9.10', 'original-native-26.11.1-r9.2'), 1);
  const manifest = {schema:1, signature:{algorithm:'ed25519', key_id:'r10-ed25519-20261215', value:'A'.repeat(86) + '=='}, releases:[
    {tag:'original-native-26.11.1-r9.10', game_version:'26.11.1', notes:'Small update', artifacts:[
      {platform:'Windows-x64', url:'https://example.invalid/win.exe', size:10, sha256:digest},
      {platform:'macOS-x86_64', url:'https://example.invalid/mac.pkg', size:11, sha256:digest},
    ]},
    {tag:'original-native-26.11.1-r10', game_version:'26.11.1', notes:'r10', artifacts:[
      {platform:'macOS-x86_64', url:'https://example.invalid/PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-macOS-x86_64.pkg', size:12, sha256:digest},
    ]},
  ]};
  assert.equal(releaseFromManifest(manifest, 'original-native-26.11.1-r9.2', 'Windows-x64'), null);
  assert.equal(releaseFromManifest(manifest, 'original-native-26.11.1-r9.2', 'Windows-x64', true).tag,
    'original-native-26.11.1-r9.10');
  assert.equal(releaseFromManifest(manifest, 'original-native-26.11.1-r9.2', 'macOS-x86_64', true).tag,
    'original-native-26.11.1-r10');
  assert.equal(releaseFromManifest(manifest, 'original-native-26.11.1-r10', 'Windows-x64', true), null);
});

test('Ed25519 verification checks canonical manifest bytes and rejects tampering', async () => {
  const {privateKey, publicKey} = generateKeyPairSync('ed25519');
  const publicRaw = publicKey.export({format:'der', type:'spki'}).subarray(-32);
  const manifest = {schema:1, generated_at:123, releases:[{tag, notes:'雪だるま', artifacts:[]} ]};
  const signature = sign(null, Buffer.from(canonicalManifestPayload(manifest)), privateKey).toString('base64');
  const signed = {...manifest, signature:{algorithm:'ed25519', key_id:'test-key', value:signature}};
  assert.equal(await verifyReleaseManifestSignature(signed, publicRaw.toString('base64'), 'test-key'), true);
  assert.equal(await verifyReleaseManifestSignature({...signed, generated_at:124}, publicRaw.toString('base64'), 'test-key'), false);
  assert.equal(await verifyReleaseManifestSignature(signed, publicRaw.toString('base64'), 'different-key'), false);
});

test('Windows chooses its all-in-one installer and rejects oversized or wrong-architecture assets', () => {
  const windowsAsset = name => ({name, size: 100, state: 'uploaded', digest,
    browser_download_url: `https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/${tag}/${name}`});
  const standard = windowsAsset('PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-Windows-x64.exe');
  const offline = windowsAsset('PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-Windows-x64.exe');
  const update = {...candidate, assets:[standard, offline]};
  assert.equal(release(update, 'original-native-26.11.1-r5', 'Windows-x64').asset.url, offline.browser_download_url);
  assert.equal(release(update, 'original-native-26.11.1-r5', 'Windows-arm64').asset, null);
  assert.equal(installer({...offline, size:2 ** 31}, tag, 'Windows-x64'), null);
});
