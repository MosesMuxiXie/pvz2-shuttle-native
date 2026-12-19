/* SPDX-License-Identifier: GPL-2.0-or-later */
const assert = require('node:assert/strict');
const {generateKeyPairSync, sign} = require('node:crypto');
const {chromium} = require('playwright');
const {execFileSync} = require('node:child_process');
const path = require('node:path');
const {canonicalManifestPayload} = require('./model.js');

(async () => {
  const html = execFileSync('python', ['-c', 'import sys; from macos.package import launcher_page; sys.stdout.buffer.write(launcher_page().encode())'], {
    cwd: path.join(__dirname, '..'), encoding: 'utf8',
  });
  const browser = await chromium.launch({channel:'chrome'});
  try {
    const page = await browser.newPage({locale:'zh-CN', viewport:{width:1160,height:650}});
    const errors = [];
    page.on('pageerror', error => errors.push(error));
    await page.addInitScript(() => {
      window.sent = [];
      window.webkit = {messageHandlers:{launcher:{postMessage:message => window.sent.push(message)}}};
    });
    await page.route('https://shuttle-launcher.example/**', route => route.fulfill({contentType:'text/html',body:html}));
    await page.goto('https://shuttle-launcher.example/index.html');
    const send = (kind, data, cached) => page.evaluate(event => window.shuttleReceive(event), {kind,data,cached});
    const sent = () => page.evaluate(() => window.sent);
    assert.deepEqual(await sent(), [{action:'ready'}]);
    const {privateKey, publicKey} = generateKeyPairSync('ed25519');
    const signedProbe = {schema:1, generated_at:123, releases:[]};
    signedProbe.signature = {algorithm:'ed25519',key_id:'web-test',value:sign(null, Buffer.from(canonicalManifestPayload(signedProbe)), privateKey).toString('base64')};
    const browserVerification = await page.evaluate(({manifest, publicRaw}) =>
      verifyReleaseManifestSignature(manifest, publicRaw, 'web-test'),
      {manifest:signedProbe, publicRaw:publicKey.export({format:'der',type:'spki'}).subarray(-32).toString('base64')});
    assert.equal(browserVerification, true);
    await send('config', {tag:'original-native-26.11.1-r4', platform:'macOS-x86_64'});
    await send('inputs', {ready:false,bundled:false});
    assert.deepEqual(await sent(), [{action:'ready'}, {action:'refresh'}]);
    await send('manifest', {schema:1, signature:{algorithm:'ed25519',key_id:'r10-ed25519-20261215',value:'A'.repeat(86) + '=='},releases:[]});
    assert.equal((await sent()).at(-1).action, 'fallback-release');
    assert.equal(await page.locator('#download').isHidden(), true);
    await send('release', null);

    const announcement = {live_notices:[{title_zh:'官方公告',body_zh:'<img src=x onerror=alert(1)>\n第二行'}]};
    await send('news', announcement, true);
    assert.match(await page.locator('#news-status').textContent(), /上次获取/);
    assert.equal(await page.locator('#game-notices h2').textContent(), '官方公告');
    assert.equal(await page.locator('#game-notices p').textContent(), announcement.live_notices[0].body_zh);
    assert.equal(await page.locator('#game-notices img').count(), 0);
    await send('news', announcement, false);
    assert.equal(await page.locator('#news-status').textContent(), '');
    await page.locator('#play').click();
    await page.locator('#import-inputs').click();
    assert.equal((await sent()).at(-1).action, 'inputs');
    await send('inputs', {ready:false,bundled:false});
    assert.equal(await page.locator('#import-inputs').isEnabled(), true);
    await send('inputs', {ready:true,bundled:true});
    await page.locator('input[name=fps][value="30"]').check();
    await page.locator('#saves').click();
    await page.locator('#play').click();
    assert.deepEqual((await sent()).slice(-2), [{action:'saves'}, {action:'play',high:true,fps:30}]);
    await page.locator('#low-memory').check();
    await page.locator('#play').click();
    assert.deepEqual((await sent()).at(-1), {action:'play', high:false, fps:30, lowMemory:true});
    await page.locator('#low-memory').uncheck();
    assert.equal(await page.locator('input[name=quality]:checked').inputValue(), '高画质');

    const name = 'PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-macOS-x86_64.pkg';
    const tag = 'original-native-26.11.1-r5';
    const url = `https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/${tag}/${name}`;
    const digest = `sha256:${'0'.repeat(64)}`;
    await send('release', {tag_name:tag,draft:false,prerelease:false,assets:[{name,state:'uploaded',browser_download_url:url,size:42,digest}]});
    await send('checked', null);
    await page.locator('#check-update').click();
    await page.locator('#export-diagnostics').click();
    assert.equal((await sent()).at(-1).action, 'export-diagnostics');
    await send('diagnostics', true);
    assert.match(await page.locator('#diagnostics-status').textContent(), /本地诊断摘要/);
    await send('release', null);
    await send('checked', null);
    assert.match(await page.locator('#update-status').textContent(), /无法检查/);
    await page.locator('#retry').click();
    await send('release', {tag_name:tag,draft:false,prerelease:false,assets:[{name,state:'uploaded',browser_download_url:url,size:42,digest}]});
    await send('checked', null);
    await page.locator('#download').click();
    assert.deepEqual((await sent()).at(-1), {action:'download',url,digest,size:42});
    await send('progress', {received:21,total:42});
    assert.equal(await page.locator('#download-progress').evaluate(node => node.value), 21);
    assert.match(await page.locator('#download-progress-text').textContent(), /50%/);
    await page.locator('#cancel-download').click();
    assert.equal((await sent()).at(-1).action, 'cancel-download');
    await send('download', 'cancelled');
    assert.match(await page.locator('#update-status').textContent(), /已取消/);
    await page.locator('#download').click();
    await send('download', false);
    assert.match(await page.locator('#update-status').textContent(), /失败/);
    assert.equal(await page.locator('#download').isEnabled(), true);
    await send('download', 'disk-full');
    assert.match(await page.locator('#update-status').textContent(), /DISK-001/);

    const cachedName = 'PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-macOS-x86_64.pkg';
    const cachedTag = 'original-native-26.11.1-r13';
    const cachedUrl = `https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/${cachedTag}/${cachedName}`;
    const cachedManifest = {schema:1, generated_at:123, releases:[{tag:cachedTag, game_version:'26.11.1', notes:'Cached update',
      artifacts:[{platform:'macOS-x86_64',url:cachedUrl,size:42,sha256:digest}]}],
      signature:{algorithm:'ed25519',key_id:'r10-ed25519-20261215',value:'A'.repeat(86) + '=='}};
    await page.evaluate(() => { window.verifyReleaseManifestSignature = async () => true; });
    await send('manifest', cachedManifest);
    assert.equal(await page.evaluate(key => localStorage.getItem(key), 'r10.verified-release-manifest.v1'),
      JSON.stringify(cachedManifest));
    await page.locator('#refresh').click();
    assert.equal((await sent()).at(-1).action, 'refresh');
    await send('manifest', null);
    await send('release', null);
    await send('checked', null);
    await page.waitForFunction(() => document.getElementById('update-status').textContent.includes('已验证缓存'));
    assert.equal(await page.locator('#download').isHidden(), false);
    assert.deepEqual(errors, []);
    console.log('Packaged launcher page passed: announcements, cache status, setup, saves, Play, and updater retry.');
  } finally {
    await browser.close();
  }
})().catch(error => { console.error(error); process.exitCode = 1; });
