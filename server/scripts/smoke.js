// Live check: mint a token from a running server, then open a Realtime WebSocket with it
// the way the board does (openai-insecure-api-key subprotocol) and wait for session.created.
// Usage: TOKEN_SERVER_URL=https://... DEVICE_TOKEN=... npm run smoke
if (typeof WebSocket !== 'function') {
  console.error('npm run smoke needs Node 22+ (global WebSocket)');
  process.exit(1);
}
const base = process.env.TOKEN_SERVER_URL || 'http://localhost:8080';
const deviceToken = process.env.DEVICE_TOKEN;
if (!deviceToken) {
  console.error('Set DEVICE_TOKEN');
  process.exit(1);
}

const res = await fetch(`${base}/v1/realtime/token`, {
  method: 'POST',
  headers: { Authorization: `Bearer ${deviceToken}` },
});
const body = await res.json();
console.log(`mint: HTTP ${res.status}, cache-control=${res.headers.get('cache-control')}`);
if (!res.ok) process.exit(1);
console.log(`model=${body.model}, expires in ${body.expires_at - Math.floor(Date.now() / 1000)} s, secret prefix=${body.client_secret.slice(0, 3)}`);

// Board path: Authorization header with ?model=. The subprotocol variant is checked for reference.
async function connect({ withModel, auth }) {
  const url = 'wss://api.openai.com/v1/realtime' + (withModel ? `?model=${encodeURIComponent(body.model)}` : '');
  const init = auth === 'header'
    ? { headers: { Authorization: `Bearer ${body.client_secret}` } }
    : { protocols: ['realtime', `openai-insecure-api-key.${body.client_secret}`] };
  return new Promise((resolve) => {
    const ws = new WebSocket(url, init);
    const timer = setTimeout(() => { ws.close(); resolve('timeout'); }, 10000);
    ws.onmessage = (ev) => {
      const msg = JSON.parse(ev.data);
      clearTimeout(timer);
      ws.close();
      if (msg.type === 'session.created') {
        const a = msg.session?.audio;
        resolve(`session.created model=${msg.session?.model} in=${a?.input?.format?.type}@${a?.input?.format?.rate} out=${a?.output?.format?.type}@${a?.output?.format?.rate} voice=${a?.output?.voice} turn=${a?.input?.turn_detection?.type ?? 'none'}`);
      } else {
        resolve(`${msg.type}: ${msg.error?.code ?? ''} ${msg.error?.message ?? ''}`);
      }
    };
    ws.onerror = () => { clearTimeout(timer); resolve('websocket error'); };
  });
}

let boardPathOk = false;
for (const auth of ['header', 'subprotocol']) {
  for (const withModel of [true, false]) {
    const result = await connect({ withModel, auth });
    if (auth === 'header' && withModel) boardPathOk = result.startsWith('session.created');
    console.log(`wss ${auth}${withModel ? ' + ?model' : ''}: ${result}`);
  }
}
if (!boardPathOk) {
  console.error('FAIL: the board path (Authorization header + ?model) did not create a session');
  process.exit(1);
}
