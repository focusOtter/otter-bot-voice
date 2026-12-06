import { test } from 'node:test';
import assert from 'node:assert/strict';
import { loadConfig } from '../src/config.js';

const hash = 'a'.repeat(64);

test('requires the API key and at least one device', () => {
  assert.throws(() => loadConfig({ DEVICE_TOKEN_HASHES: `d:${hash}` }), /OPENAI_API_KEY/);
  assert.throws(() => loadConfig({ OPENAI_API_KEY: 'sk' }), /DEVICE_TOKEN_HASHES/);
});

test('rejects malformed device hashes and bad settings', () => {
  const base = { OPENAI_API_KEY: 'sk', DEVICE_TOKEN_HASHES: `d:${hash}` };
  assert.throws(() => loadConfig({ ...base, DEVICE_TOKEN_HASHES: 'd:plaintext-token' }), /64 hex/);
  assert.throws(() => loadConfig({ ...base, TURN_DETECTION: 'push' }), /TURN_DETECTION/);
  assert.throws(() => loadConfig({ ...base, TOKEN_TTL_SECONDS: '5' }), /TOKEN_TTL_SECONDS/);
  assert.throws(() => loadConfig({ ...base, TOKEN_TTL_SECONDS: '9999' }), /TOKEN_TTL_SECONDS/);
});

test('parses several devices', () => {
  const c = loadConfig({ OPENAI_API_KEY: 'sk', DEVICE_TOKEN_HASHES: ` a:${hash} , b:${'B'.repeat(64)} ` });
  assert.deepEqual(c.devices.map((d) => d.name), ['a', 'b']);
});
