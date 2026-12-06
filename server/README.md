# Realtime token server

Mints short-lived OpenAI Realtime client secrets for the Otter Bot Voice board. The OpenAI API key
lives only here; the ESP32-S3 holds a per-device token that can do nothing except ask this server
for a client secret. No dependencies beyond Node.js 20+.

## API

`POST /v1/realtime/token` with `Authorization: Bearer <device token>`. The body and query string
are ignored; every session setting comes from server config.

```json
200 OK  Cache-Control: no-store
{ "client_secret": "ek_...", "expires_at": 1796574000, "model": "gpt-realtime-2.1" }
```

| Status | Body | When |
| --- | --- | --- |
| 401 | `{"error":"unauthorized"}` | Missing, malformed or unknown device token |
| 429 | `{"error":"rate_limited"}` + `Retry-After` | Too many mints for the device, or too many failed attempts from the IP |
| 502 | `{"error":"upstream_failed"}` | OpenAI error, timeout, or unexpected response. Upstream bodies are never returned or logged. |

`GET /healthz` returns `{"ok":true}`.

The board then opens `wss://api.openai.com/v1/realtime?model=<model>` with
`Authorization: Bearer <client_secret>`. The minted session uses PCM16 at 24 kHz mono in both
directions, the configured voice, and server VAD turn detection. The client secret only has to be
valid when the socket opens; the session keeps running after it expires. Mint a fresh one for each
new connection and keep it in memory only.

## Configuration

| Variable | Default | Notes |
| --- | --- | --- |
| `OPENAI_API_KEY` | required | Server-side only |
| `DEVICE_TOKEN_HASHES` | required | Comma-separated `name:<sha256 hex>` entries, from `npm run new-device` |
| `REALTIME_MODEL` | `gpt-realtime-2.1` | |
| `REALTIME_VOICE` | `marin` | |
| `REALTIME_INSTRUCTIONS` | Otter Bot persona | System prompt for every call |
| `TURN_DETECTION` | `server_vad` | `server_vad`, `semantic_vad`, or `none` for manual commits |
| `TOKEN_TTL_SECONDS` | `60` | 10 to 7200 |
| `MINTS_PER_MINUTE` | `6` | Per device |
| `AUTH_FAILURES_PER_MINUTE` | `10` | Per client IP; further attempts get 429 |
| `UPSTREAM_TIMEOUT_MS` | `10000` | |
| `TRUST_PROXY` | off | Set to `1` behind a proxy (Railway) so the client IP comes from `X-Forwarded-For` |
| `PORT` | `8080` | |

## Run locally

```bash
cd server
npm test
npm run new-device -- otter-s3-01     # prints the board token and its hash entry
OPENAI_API_KEY=sk-... DEVICE_TOKEN_HASHES=otter-s3-01:<hash> npm start
curl -X POST -H "Authorization: Bearer <board token>" localhost:8080/v1/realtime/token
```

`npm run smoke` (Node 22+) with `TOKEN_SERVER_URL` and `DEVICE_TOKEN` set mints a secret from a running
server and opens a Realtime WebSocket with it the way the board does, printing the session's model,
audio formats, voice and turn detection.

## Deploy (Railway)

1. Create a service from this repo with root directory `server` and config file path
   `/server/railway.json` (Railway does not look for a config file inside the root directory on
   its own). The config sets the start command and the `/healthz` health check.
2. Set `OPENAI_API_KEY`, `DEVICE_TOKEN_HASHES` and `TRUST_PROXY=1` as service variables.
3. Generate a public domain. Its HTTPS URL is the token server URL for the board's `secrets.h`.

To add or revoke a board, edit `DEVICE_TOKEN_HASHES` and redeploy. The server stores only token
hashes, so a leaked variable dump does not expose board tokens.
