import { test } from 'node:test';
import assert from 'node:assert/strict';
import { API_KEY, DEVICE_TOKEN, startApp, testConfig } from './helpers.js';

const LEAKY_BODY = JSON.stringify({ error: { message: `Incorrect API key provided: ${API_KEY}` } });

const cases = {
  'upstream 401 with a body that echoes the key': async () => new Response(LEAKY_BODY, { status: 401 }),
  'upstream 500': async () => new Response(LEAKY_BODY, { status: 500 }),
  'network failure': async () => { throw new TypeError(`fetch failed ${API_KEY}`); },
  'non-JSON body': async () => new Response('<html>oops</html>', { status: 200 }),
  'missing value': async () => Response.json({ expires_at: 2_000_000_000 }),
  'already expired secret': async () => Response.json({ value: 'ek_old', expires_at: 1000 }),
};

for (const [name, fetchImpl] of Object.entries(cases)) {
  test(`returns a bare 502 for ${name}`, async (t) => {
    const app = await startApp(testConfig(), { fetchImpl });
    t.after(app.close);
    const res = await app.mint();
    assert.equal(res.status, 502);
    assert.equal(res.headers.get('cache-control'), 'no-store');
    const text = await res.text();
    assert.equal(text, JSON.stringify({ error: 'upstream_failed' }));
    assert.doesNotMatch(app.logs.join('\n'), /sk-test|SUPERSECRET|Incorrect API key/);
  });
}

test('upstream timeout returns 502', async (t) => {
  const hang = (_url, init) => new Promise((_, reject) => init.signal.addEventListener('abort', () => reject(init.signal.reason)));
  const app = await startApp(testConfig({ UPSTREAM_TIMEOUT_MS: '100' }), { fetchImpl: hang });
  t.after(app.close);
  const res = await app.mint();
  assert.equal(res.status, 502);
  assert.match(app.logs.at(-1), /"reason":"timeout"/);
});

test('logs never contain the API key, device token or client secret', async (t) => {
  const fetchImpl = async () => Response.json({ value: 'ek_LOGCHECK_secret', expires_at: Math.floor(Date.now() / 1000) + 60 });
  const app = await startApp(testConfig({ MINTS_PER_MINUTE: '1' }), { fetchImpl });
  t.after(app.close);
  await app.mint();
  await app.mint();
  await app.mint({ Authorization: 'Bearer some-guessed-device-token-123' });
  const logs = app.logs.join('\n');
  assert.match(logs, /token\.minted/);
  assert.match(logs, /token\.rate_limited/);
  assert.match(logs, /token\.unauthorized/);
  for (const secret of [API_KEY, DEVICE_TOKEN, 'ek_LOGCHECK_secret', 'some-guessed-device-token-123']) {
    assert.ok(!logs.includes(secret), `log leaked ${secret.slice(0, 6)}`);
  }
});
