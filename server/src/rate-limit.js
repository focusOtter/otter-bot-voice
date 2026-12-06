// Token bucket per key: `limit` requests per minute, refilled continuously.
export function createRateLimiter({ limit, now = Date.now, maxKeys = 10000 }) {
  const buckets = new Map();
  const refillPerMs = limit / 60000;

  function take(key) {
    const t = now();
    let b = buckets.get(key);
    if (!b) {
      if (buckets.size >= maxKeys) buckets.delete(buckets.keys().next().value);
      b = { tokens: limit, at: t };
      buckets.set(key, b);
    }
    b.tokens = Math.min(limit, b.tokens + (t - b.at) * refillPerMs);
    b.at = t;
    if (b.tokens >= 1) {
      b.tokens -= 1;
      return { ok: true, retryAfter: 0 };
    }
    return { ok: false, retryAfter: Math.ceil((1 - b.tokens) / refillPerMs / 1000) };
  }

  function blocked(key) {
    const b = buckets.get(key);
    if (!b) return { ok: true, retryAfter: 0 };
    const tokens = Math.min(limit, b.tokens + (now() - b.at) * refillPerMs);
    if (tokens >= 1) return { ok: true, retryAfter: 0 };
    return { ok: false, retryAfter: Math.ceil((1 - tokens) / refillPerMs / 1000) };
  }

  return { take, blocked };
}
