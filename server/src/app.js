import { authenticate } from './auth.js';
import { mintClientSecret, UpstreamError } from './openai.js';
import { createRateLimiter } from './rate-limit.js';

export const TOKEN_PATH = '/v1/realtime/token';

// Structured logs only ever carry device names, IPs, statuses and timings: never credentials.
export function jsonLogger(write = (line) => process.stdout.write(line + '\n')) {
  return (event, fields = {}) => write(JSON.stringify({ t: new Date().toISOString(), event, ...fields }));
}

function send(res, status, body, headers = {}) {
  res.writeHead(status, {
    'Content-Type': 'application/json',
    'Cache-Control': 'no-store',
    'X-Content-Type-Options': 'nosniff',
    ...headers,
  });
  res.end(JSON.stringify(body));
}

function clientIp(req, trustProxy) {
  if (trustProxy) {
    const fwd = req.headers['x-forwarded-for'];
    // The last entry is the one our proxy appended; earlier ones are caller-controlled.
    if (typeof fwd === 'string' && fwd.trim()) return fwd.split(',').at(-1).trim();
  }
  return req.socket.remoteAddress ?? 'unknown';
}

export function createApp(config, { fetchImpl = fetch, log = jsonLogger(), now = Date.now } = {}) {
  const mintLimiter = createRateLimiter({ limit: config.mintsPerMinute, now });
  const failureLimiter = createRateLimiter({ limit: config.authFailuresPerMinute, now });

  return async function handle(req, res) {
    const started = now();
    const path = (req.url ?? '/').split('?')[0];

    if (path === '/healthz') {
      if (req.method !== 'GET' && req.method !== 'HEAD') return send(res, 405, { error: 'method_not_allowed' }, { Allow: 'GET' });
      return send(res, 200, { ok: true });
    }
    if (path !== TOKEN_PATH) return send(res, 404, { error: 'not_found' });
    if (req.method !== 'POST') return send(res, 405, { error: 'method_not_allowed' }, { Allow: 'POST' });
    req.resume();

    const ip = clientIp(req, config.trustProxy);
    const ipGate = failureLimiter.blocked(ip);
    if (!ipGate.ok) {
      log('token.rate_limited', { reason: 'auth_failures', ip });
      return send(res, 429, { error: 'rate_limited' }, { 'Retry-After': String(ipGate.retryAfter) });
    }

    const device = authenticate(req.headers.authorization, config.devices);
    if (!device) {
      failureLimiter.take(ip);
      log('token.unauthorized', { ip });
      return send(res, 401, { error: 'unauthorized' }, { 'WWW-Authenticate': 'Bearer' });
    }

    const gate = mintLimiter.take(device);
    if (!gate.ok) {
      log('token.rate_limited', { reason: 'mints', device });
      return send(res, 429, { error: 'rate_limited' }, { 'Retry-After': String(gate.retryAfter) });
    }

    try {
      const minted = await mintClientSecret(config, fetchImpl);
      if (minted.expiresAt * 1000 <= now()) throw new UpstreamError('already_expired');
      log('token.minted', { device, expires_at: minted.expiresAt, ms: now() - started });
      return send(res, 200, {
        client_secret: minted.clientSecret,
        expires_at: minted.expiresAt,
        model: minted.model,
      });
    } catch (err) {
      const reason = err instanceof UpstreamError ? err.message : 'internal_error';
      log('token.upstream_failed', { device, reason, upstream_status: err?.status, ms: now() - started });
      return send(res, 502, { error: 'upstream_failed' });
    }
  };
}
