import { spawn } from 'node:child_process';
import { mkdtemp, rm } from 'node:fs/promises';
import { createServer } from 'node:net';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { expect, it } from 'vitest';

async function unusedPort() {
  const server = createServer();
  await new Promise<void>((resolve, reject) => {
    server.once('error', reject);
    server.listen(0, '127.0.0.1', resolve);
  });
  const address = server.address();
  if (!address || typeof address === 'string') throw new Error('No TCP port assigned');
  await new Promise<void>((resolve, reject) =>
    server.close((err) => (err ? reject(err) : resolve()))
  );
  return address.port;
}

async function launch(kick: boolean, valid = true) {
  const directory = await mkdtemp(path.join(tmpdir(), 'stream-chat-server-'));
  const port = await unusedPort();
  const child = spawn(process.execPath, ['--import', 'tsx', 'src/index.ts'], {
    cwd: fileURLToPath(new URL('../', import.meta.url)),
    env: {
      ...process.env,
      PORT: String(port),
      NODE_ENV: 'test',
      LOG_LEVEL: 'info',
      TWITCH_CLIENT_ID: valid ? 'test-client' : '',
      TWITCH_CLIENT_SECRET: 'test-secret',
      KICK_CLIENT_ID: kick ? 'test-kick-client' : '',
      KICK_CLIENT_SECRET: 'test-kick-secret',
      CACHE_PATH: path.join(directory, 'cache.json'),
      RATE_LIMITING: 'false',
    },
    timeout: 10000,
    killSignal: 'SIGKILL',
  });
  let output = '';
  let listening!: () => void;
  const ready = new Promise<void>((resolve) => {
    listening = resolve;
  });
  for (const stream of [child.stdout, child.stderr])
    stream.on('data', (chunk) => {
      output += chunk.toString();
      if (output.includes('Server listening')) listening();
    });
  const exit = new Promise<number | null>((resolve, reject) => {
    child.once('error', reject);
    child.once('exit', resolve);
  });
  return {
    child,
    port,
    exit,
    ready: Promise.race([
      ready,
      exit.then((code) => {
        throw new Error(`Server exited (${code}): ${output}`);
      }),
    ]),
    async close() {
      if (child.exitCode === null) child.kill('SIGKILL');
      await exit;
      await rm(directory, { recursive: true, force: true });
    },
  };
}

it.each([true, false])(
  'starts with Kick configured=%s and shuts down cleanly on SIGTERM',
  async (kick) => {
    const server = await launch(kick);
    try {
      await server.ready;
      const response = await fetch(`http://127.0.0.1:${server.port}/health`);
      expect(response.status).toBe(200);
      expect(await response.json()).toMatchObject({ status: 'ok', kick: { configured: kick } });
      server.child.kill('SIGTERM');
      expect(await server.exit).toBe(0);
    } finally {
      await server.close();
    }
  },
  15000
);

it('exits with a failure status when required credentials are absent', async () => {
  const server = await launch(false, false);
  // Observe the rejected readiness promise before the child can exit.
  const ready = expect(server.ready).rejects.toThrow('Server exited (1)');
  try {
    expect(await server.exit).toBe(1);
    await ready;
  } finally {
    await server.close();
  }
}, 15000);
