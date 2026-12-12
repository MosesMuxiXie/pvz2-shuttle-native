/* SPDX-License-Identifier: GPL-2.0-or-later */
const assert = require('node:assert/strict');
const {chromium} = require('playwright');
const {execFileSync} = require('node:child_process');
const path = require('node:path');

(async () => {
  const html = execFileSync('python', ['-c', 'import sys; from macos.package import launcher_page; sys.stdout.buffer.write(launcher_page().encode())'], {
    cwd: path.join(__dirname, '..'), encoding: 'utf8',
  });
  const browser = await chromium.launch({channel:'chrome'});
  try {
    const page = await browser.newPage({locale:'zh-CN', viewport:{width:1160,height:650}});
    const errors = [];
    page.on('pageerror', error => errors.push(error));
    await page.evaluate(() => {
      window.sent = [];
      window.webkit = {messageHandlers:{launcher:{postMessage:message => window.sent.push(message)}}};
    });
    await page.setContent(html);
    const send = (kind, data, cached) => page.evaluate(event => window.shuttleReceive(event), {kind,data,cached});
    const sent = () => page.evaluate(() => window.sent);
    assert.deepEqual(await sent(), [{action:'ready'}]);
    await send('config', {tag:'original-native-26.11.1-r4', platform:'macOS-x86_64'});
    await send('inputs', {ready:false,bundled:false});
    assert.deepEqual(await sent(), [{action:'ready'}, {action:'refresh'}]);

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

    const name = 'PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-macOS-x86_64.pkg';
    const tag = 'original-native-26.11.1-r5';
    const url = `https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/${tag}/${name}`;
    const digest = `sha256:${'0'.repeat(64)}`;
    await send('release', {tag_name:tag,draft:false,prerelease:false,assets:[{name,state:'uploaded',browser_download_url:url,size:42,digest}]});
    await send('checked', null);
    await page.locator('#check-update').click();
    await send('release', null);
    await send('checked', null);
    assert.match(await page.locator('#update-status').textContent(), /无法检查/);
    await page.locator('#retry').click();
    await send('release', {tag_name:tag,draft:false,prerelease:false,assets:[{name,state:'uploaded',browser_download_url:url,size:42,digest}]});
    await send('checked', null);
    await page.locator('#download').click();
    assert.deepEqual((await sent()).at(-1), {action:'download',url,digest,size:42});
    await send('download', false);
    assert.match(await page.locator('#update-status').textContent(), /失败/);
    assert.equal(await page.locator('#download').isEnabled(), true);
    assert.deepEqual(errors, []);
    console.log('Packaged launcher page passed: announcements, cache status, setup, saves, Play, and updater retry.');
  } finally {
    await browser.close();
  }
})().catch(error => { console.error(error); process.exitCode = 1; });
