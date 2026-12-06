export function sessionRequest(config) {
  const turnDetection = config.turnDetection === 'none' ? null : { type: config.turnDetection };
  const pcm = { type: 'audio/pcm', rate: 24000 };
  return {
    expires_after: { anchor: 'created_at', seconds: config.tokenTtlSeconds },
    session: {
      type: 'realtime',
      model: config.model,
      instructions: config.instructions,
      output_modalities: ['audio'],
      audio: {
        input: { format: pcm, turn_detection: turnDetection },
        output: { format: pcm, voice: config.voice },
      },
    },
  };
}

export class UpstreamError extends Error {
  constructor(reason, status) {
    super(reason);
    this.status = status;
  }
}

// Calls POST /v1/realtime/client_secrets. Never includes the upstream body in errors.
export async function mintClientSecret(config, fetchImpl = fetch) {
  let res;
  try {
    res = await fetchImpl(`${config.openaiBaseUrl}/v1/realtime/client_secrets`, {
      method: 'POST',
      headers: {
        Authorization: `Bearer ${config.openaiApiKey}`,
        'Content-Type': 'application/json',
      },
      body: JSON.stringify(sessionRequest(config)),
      signal: AbortSignal.timeout(config.upstreamTimeoutMs),
    });
  } catch (err) {
    throw new UpstreamError(err?.name === 'TimeoutError' ? 'timeout' : 'network_error');
  }
  if (!res.ok) {
    await res.body?.cancel().catch(() => {});
    throw new UpstreamError('http_error', res.status);
  }
  let data;
  try {
    data = await res.json();
  } catch {
    throw new UpstreamError('invalid_json', res.status);
  }
  if (typeof data?.value !== 'string' || !data.value || !Number.isInteger(data?.expires_at)) {
    throw new UpstreamError('unexpected_shape', res.status);
  }
  return { clientSecret: data.value, expiresAt: data.expires_at, model: data.session?.model ?? config.model };
}
