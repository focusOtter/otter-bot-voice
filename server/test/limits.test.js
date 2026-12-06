import { test } from 'node:test';
import assert from 'node:assert/strict';
import { okUpstream, startApp, testConfig } from './helpers.js';
import { createRateLimiter } from '../src/rate-limit.js';

test('rate limits mints per device with Retry-After', async (t) => {
  const calls = [];
  let clock = 1_000_000;
  const app = await startApp(testConfig({ MINTS_PER_MINUTE: '3' }), { fetchImpl: okUpstream({ calls }), now: () => clock });
  t.after(app.close);

  for (let i = 0; i < 3; i++) assert.equal((await app.mint()).status, 200);
  const limited = await app.mint();
  assert.equal(limited.status, 429);
  assert.equal(limited.headers.get('retry-after'), '20');
  assert.equal(calls.length, 3);

  clock += 20_000;
  assert.equal((await app.mint()).status, 200);
});

test('blocks an IP after repeated auth failures, even with a valid token', async (t) => {
  const app = await startApp(testConfig({ AUTH_FAILURES_PER_MINUTE: '2' }), { fetchImpl: okUpstream() });
  t.after(app.close);
  const bad = { Authorization: 'Bearer wrong-wrong-wrong-wrong-wrong' };
  assert.equal((await app.mint(bad)).status, 401);
  assert.equal((await app.mint(bad)).status, 401);
  assert.equal((await app.mint(bad)).status, 429);
  assert.equal((await app.mint()).status, 429);
});

test('token bucket refills continuously', () => {
  let t = 0;
  const rl = createRateLimiter({ limit: 60, now: () => t });
  for (let i = 0; i < 60; i++) assert.ok(rl.take('k').ok);
  assert.equal(rl.take('k').ok, false);
  t += 1000;
  assert.ok(rl.take('k').ok);
  assert.equal(rl.take('k').ok, false);
});

test('behind a proxy, throttles on the proxy-appended X-Forwarded-For entry', async (t) => {
  const app = await startApp(testConfig({ AUTH_FAILURES_PER_MINUTE: '1', TRUST_PROXY: '1' }), { fetchImpl: okUpstream() });
  t.after(app.close);
  const bad = (spoof) => ({ Authorization: 'Bearer wrong-wrong-wrong-wrong-wrong', 'X-Forwarded-For': `${spoof}, 203.0.113.7` });
  assert.equal((await app.mint(bad('1.1.1.1'))).status, 401);
  assert.equal((await app.mint(bad('2.2.2.2'))).status, 429);
  const board = await app.mint({ Authorization: 'Bearer device-token-for-tests-0123456789abcdef', 'X-Forwarded-For': '203.0.113.7, 198.51.100.9' });
  assert.equal(board.status, 200);
});
