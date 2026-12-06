// Usage: npm run new-device -- otter-s3-01
// Prints a fresh device token for the board and the hash entry for DEVICE_TOKEN_HASHES.
import { randomBytes } from 'node:crypto';
import { hashToken } from '../src/auth.js';

const name = process.argv[2] || 'otter-s3-01';
if (!/^[A-Za-z0-9_-]{1,64}$/.test(name)) {
  console.error('Device name may only use letters, digits, - and _');
  process.exit(1);
}
const token = randomBytes(32).toString('base64url');
console.log(`Board token (put in firmware secrets.h, never commit):\n  ${token}\n`);
console.log(`Server entry (append to DEVICE_TOKEN_HASHES, comma-separated):\n  ${name}:${hashToken(token).toString('hex')}`);
