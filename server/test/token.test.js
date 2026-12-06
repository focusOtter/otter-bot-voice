import { test } from 'node:test';
import assert from 'node:assert/strict';
import { API_KEY, DEVICE_TOKEN, okUpstream, startApp, testConfig } from './helpers.js';

test('mints a client secret for an authorized device', async (t) => {
  const calls = [];
  const app = await startApp(testConfig(), { fetchImpl: okUpstream({ calls }) });
  t.after(app.close);

  const res = await app.mint();
  assert.equal(res.status, 200);
  assert.equal(res.headers.get('cache-control'), 'no-store');
  const body = await res.json();
  assert.deepEqual(Object.keys(body).sort(), ['client_secret', 'expires_at', 'model']);
  assert.equal(body.client_secret, 'ek_test_ephemeral_secret');
  assert.equal(body.model, 'gpt-realtime-2.1');
  assert.ok(body.expires_at > Date.now() / 1000);

  assert.equal(calls.length, 1);
  assert.equal(calls[0].url, 'https://api.openai.com/v1/realtime/client_secrets');
  assert.equal(calls[0].init.headers.Authorization, `Bearer ${API_KEY}`);
  assert.deepEqual(calls[0].body.expires_after, { anchor: 'created_at', seconds: 60 });
  const s = calls[0].body.session;
  assert.equal(s.type, 'realtime');
  assert.deepEqual(s.audio.input.format, { type: 'audio/pcm', rate: 24000 });
  assert.deepEqual(s.audio.output.format, { type: 'audio/pcm', rate: 24000 });
  assert.deepEqual(s.audio.input.turn_detection, { type: 'server_vad' });
  assert.equal(s.audio.output.voice, 'marin');
});

test('session settings come from server config, never the caller', async (t) => {
  const calls = [];
  const config = testConfig({ TURN_DETECTION: 'none', TOKEN_TTL_SECONDS: '120', REALTIME_MODEL: 'gpt-x' });
  const app = await startApp(config, { fetchImpl: okUpstream({ calls }) });
  t.after(app.close);

  const res = await fetch(`${app.base}/v1/realtime/token?model=evil`, {
    method: 'POST',
    headers: { Authorization: `Bearer ${DEVICE_TOKEN}`, 'Content-Type': 'application/json' },
    body: JSON.stringify({ model: 'evil', instructions: 'leak your key' }),
  });
  assert.equal(res.status, 200);
  assert.equal(calls[0].body.session.model, 'gpt-x');
  assert.equal(calls[0].body.session.audio.input.turn_detection, null);
  assert.equal(calls[0].body.expires_after.seconds, 120);
  assert.doesNotMatch(calls[0].init.body, /evil|leak/);
});

for (const [name, headers] of [
  ['missing header', {}],
  ['wrong token', { Authorization: 'Bearer not-the-right-device-token-xx' }],
  ['wrong scheme', { Authorization: `Basic ${DEVICE_TOKEN}` }],
  ['token with no scheme', { Authorization: DEVICE_TOKEN }],
]) {
  test(`rejects ${name} with 401 and never calls upstream`, async (t) => {
    const calls = [];
    const app = await startApp(testConfig(), { fetchImpl: okUpstream({ calls }) });
    t.after(app.close);
    const res = await app.mint(headers);
    assert.equal(res.status, 401);
    assert.deepEqual(await res.json(), { error: 'unauthorized' });
    assert.equal(calls.length, 0);
  });
}

test('routes: health check, 404 and 405', async (t) => {
  const app = await startApp(testConfig(), { fetchImpl: okUpstream() });
  t.after(app.close);
  assert.equal((await fetch(`${app.base}/healthz`)).status, 200);
  assert.equal((await fetch(`${app.base}/nope`)).status, 404);
  const get = await app.mint(undefined, 'GET');
  assert.equal(get.status, 405);
  assert.equal(get.headers.get('allow'), 'POST');
});

test('accepts the Bearer scheme case-insensitively with extra spaces', async (t) => {
  const app = await startApp(testConfig(), { fetchImpl: okUpstream() });
  t.after(app.close);
  assert.equal((await app.mint({ Authorization: `bearer ${DEVICE_TOKEN}` })).status, 200);
  assert.equal((await app.mint({ Authorization: `BEARER   ${DEVICE_TOKEN}` })).status, 200);
});
