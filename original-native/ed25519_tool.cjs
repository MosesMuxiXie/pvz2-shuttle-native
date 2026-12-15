/* SPDX-License-Identifier: GPL-2.0-or-later */
'use strict';

const {createPrivateKey, createPublicKey, sign, verify} = require('node:crypto');

const KEY_ID = 'r10-ed25519-20261215';
const PUBLIC_KEY = 'bR2DWCxpncZLoYpddysrPIVNIMN+B25RxsEH5NeXM8E=';
const ED25519_SPKI_PREFIX = Buffer.from('302a300506032b6570032100', 'hex');

function canonical(value) {
  if (Array.isArray(value)) return `[${value.map(canonical).join(',')}]`;
  if (value && typeof value === 'object') {
    return `{${Object.keys(value).sort().map(key => `${JSON.stringify(key)}:${canonical(value[key])}`).join(',')}}`;
  }
  return JSON.stringify(value);
}

function manifestPayload(manifest) {
  if (!manifest || typeof manifest !== 'object' || Array.isArray(manifest)) {
    throw new TypeError('manifest must be a JSON object');
  }
  const payload = {...manifest};
  delete payload.signature;
  return Buffer.from(`${canonical(payload)}\n`, 'utf8');
}

function signatureRecord(signature) {
  if (!signature || signature.algorithm !== 'ed25519' || signature.key_id !== KEY_ID ||
      typeof signature.value !== 'string') return null;
  if (!/^[A-Za-z0-9+/]{86}==$/.test(signature.value)) return null;
  const bytes = Buffer.from(signature.value, 'base64');
  return bytes.length === 64 && bytes.toString('base64') === signature.value ? bytes : null;
}

function verifyPayload(payload, signature) {
  const bytes = signatureRecord(signature);
  if (!bytes) return false;
  const publicKey = createPublicKey({
    key: Buffer.concat([ED25519_SPKI_PREFIX, Buffer.from(PUBLIC_KEY, 'base64')]),
    format: 'der',
    type: 'spki',
  });
  return verify(null, payload, publicKey, bytes);
}

function signManifestPacket(packet) {
  if (packet.length < 4) throw new Error('signing input is incomplete');
  const keyLength = packet.readUInt32BE(0);
  if (!keyLength || keyLength > packet.length - 4) throw new Error('signing key length is invalid');
  const privateDer = packet.subarray(4, 4 + keyLength);
  const manifest = JSON.parse(packet.subarray(4 + keyLength).toString('utf8'));
  const payload = manifestPayload(manifest);
  const privateKey = createPrivateKey({key: privateDer, format: 'der', type: 'pkcs8'});
  const signature = sign(null, payload, privateKey).toString('base64');
  privateDer.fill(0);
  const signed = {...manifest, signature: {algorithm: 'ed25519', key_id: KEY_ID, value: signature}};
  return Buffer.from(`${canonical(signed)}\n`, 'utf8');
}

async function main() {
  const [mode, signatureJson] = process.argv.slice(2);
  const input = await new Promise((resolve, reject) => {
    const chunks = [];
    process.stdin.on('data', chunk => chunks.push(chunk));
    process.stdin.on('end', () => resolve(Buffer.concat(chunks)));
    process.stdin.on('error', reject);
  });
  if (mode === '--verify') {
    let signature;
    try { signature = JSON.parse(signatureJson); } catch { process.exitCode = 2; return; }
    process.exitCode = verifyPayload(input, signature) ? 0 : 1;
    return;
  }
  if (mode === '--sign-stdin') {
    const output = signManifestPacket(input);
    process.stdout.write(output);
    input.fill(0);
    return;
  }
  process.stderr.write('Expected --verify or --sign-stdin.\n');
  process.exitCode = 2;
}

if (require.main === module) {
  main().catch(() => {
    process.stderr.write('Ed25519 operation failed.\n');
    process.exitCode = 1;
  });
}

module.exports = {KEY_ID, PUBLIC_KEY, canonical, manifestPayload, signatureRecord, verifyPayload};
