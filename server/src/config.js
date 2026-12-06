const TURN_DETECTION = new Set(['server_vad', 'semantic_vad', 'none']);

function int(env, name, fallback, min, max) {
  const raw = env[name];
  if (raw === undefined || raw === '') return fallback;
  const n = Number(raw);
  if (!Number.isInteger(n) || n < min || n > max) {
    throw new Error(`${name} must be an integer between ${min} and ${max}`);
  }
  return n;
}

// DEVICE_TOKEN_HASHES="otter-s3-01:<sha256 hex>,otter-s3-02:<sha256 hex>"
export function parseDeviceHashes(raw = '') {
  const devices = [];
  for (const entry of raw.split(',').map((s) => s.trim()).filter(Boolean)) {
    const [name, hash] = entry.split(':');
    if (!name || !/^[0-9a-f]{64}$/i.test(hash ?? '')) {
      throw new Error('DEVICE_TOKEN_HASHES entries must look like name:<64 hex chars>');
    }
    devices.push({ name, hash: Buffer.from(hash.toLowerCase(), 'hex') });
  }
  return devices;
}

export function loadConfig(env = process.env) {
  if (!env.OPENAI_API_KEY) throw new Error('OPENAI_API_KEY is required');
  const devices = parseDeviceHashes(env.DEVICE_TOKEN_HASHES);
  if (devices.length === 0) throw new Error('DEVICE_TOKEN_HASHES needs at least one device');
  const turnDetection = env.TURN_DETECTION || 'server_vad';
  if (!TURN_DETECTION.has(turnDetection)) {
    throw new Error('TURN_DETECTION must be server_vad, semantic_vad or none');
  }
  return {
    port: int(env, 'PORT', 8080, 1, 65535),
    openaiApiKey: env.OPENAI_API_KEY,
    openaiBaseUrl: env.OPENAI_BASE_URL || 'https://api.openai.com',
    devices,
    model: env.REALTIME_MODEL || 'gpt-realtime-2.1',
    voice: env.REALTIME_VOICE || 'marin',
    instructions:
      env.REALTIME_INSTRUCTIONS ||
      'You are Otter Bot, a cheerful voice assistant living in a small desk robot. Keep answers short and conversational.',
    turnDetection,
    tokenTtlSeconds: int(env, 'TOKEN_TTL_SECONDS', 60, 10, 7200),
    mintsPerMinute: int(env, 'MINTS_PER_MINUTE', 6, 1, 600),
    authFailuresPerMinute: int(env, 'AUTH_FAILURES_PER_MINUTE', 10, 1, 600),
    upstreamTimeoutMs: int(env, 'UPSTREAM_TIMEOUT_MS', 10000, 100, 60000),
    trustProxy: env.TRUST_PROXY === '1' || env.TRUST_PROXY === 'true',
  };
}
