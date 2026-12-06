import { createServer } from 'node:http';
import { createApp, jsonLogger } from './app.js';
import { loadConfig } from './config.js';

const log = jsonLogger();
let config;
try {
  config = loadConfig();
} catch (err) {
  log('config.invalid', { message: err.message });
  process.exit(1);
}

const server = createServer(createApp(config, { log }));
server.headersTimeout = 10000;
server.requestTimeout = 15000;
server.listen(config.port, () => {
  log('server.listening', {
    port: config.port,
    devices: config.devices.map((d) => d.name),
    model: config.model,
    turn_detection: config.turnDetection,
    token_ttl_s: config.tokenTtlSeconds,
  });
});

for (const signal of ['SIGINT', 'SIGTERM']) {
  process.on(signal, () => server.close(() => process.exit(0)));
}
