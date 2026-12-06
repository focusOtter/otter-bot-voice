import { createServer } from 'node:http';
import { hashToken } from '../src/auth.js';
import { createApp } from '../src/app.js';
import { loadConfig } from '../src/config.js';

export const DEVICE_TOKEN = 'device-token-for-tests-0123456789abcdef';
export const API_KEY = 'sk-test-SUPERSECRET-api-key';

export function testConfig(overrides = {}) {
  return loadConfig({
    OPENAI_API_KEY: API_KEY,
    DEVICE_TOKEN_HASHES: `otter-test:${hashToken(DEVICE_TOKEN).toString('hex')}`,
    ...overrides,
  });
}

export function okUpstream({ value = 'ek_test_ephemeral_secret', expiresIn = 60, calls = [] } = {}) {
  return async (url, init) => {
    calls.push({ url, init, body: JSON.parse(init.body) });
    return new Response(
      JSON.stringify({
        value,
        expires_at: Math.floor(Date.now() / 1000) + expiresIn,
        session: { model: JSON.parse(init.body).session.model },
      }),
      { status: 200, headers: { 'Content-Type': 'application/json' } },
    );
  };
}

export async function startApp(config, opts = {}) {
  const logs = [];
  const app = createApp(config, { log: (event, fields) => logs.push(JSON.stringify({ event, ...fields })), ...opts });
  const server = createServer(app);
  await new Promise((r) => server.listen(0, '127.0.0.1', r));
  const base = `http://127.0.0.1:${server.address().port}`;
  return {
    logs,
    base,
    mint: (headers = { Authorization: `Bearer ${DEVICE_TOKEN}` }, method = 'POST') =>
      fetch(`${base}/v1/realtime/token`, { method, headers }),
    close: () => new Promise((r) => server.close(r)),
  };
}
