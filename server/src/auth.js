import { createHash, timingSafeEqual } from 'node:crypto';

export function hashToken(token) {
  return createHash('sha256').update(token, 'utf8').digest();
}

// Returns the device name for a valid "Bearer <token>" header, otherwise null.
export function authenticate(header, devices) {
  const match = /^Bearer +([A-Za-z0-9._~+/=-]{16,512}) *$/i.exec(header ?? '');
  if (!match) return null;
  const digest = hashToken(match[1]);
  let found = null;
  for (const device of devices) {
    if (timingSafeEqual(digest, device.hash) && !found) found = device.name;
  }
  return found;
}
