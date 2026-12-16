import { mkdtemp, rm } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { vi } from 'vitest';
import { loadConfig } from '../../src/config/index.js';
import { initCacheManager } from '../../src/services/cache/cache-manager.js';
import { initMetricsService } from '../../src/services/metrics/metrics-service.js';
import { initTwitchService } from '../../src/services/twitch/twitch-service.js';
import { initTwitchAuthProvider } from '../../src/services/twitch/auth-provider.js';
import { initKickService } from '../../src/services/kick/kick-service.js';
import { initKickAuthService } from '../../src/services/kick/auth.js';

export const json = (data: unknown, status = 200) => Response.json(data, { status });

export async function testProxy(kick = true, rateLimiting = false) {
  const directory = await mkdtemp(path.join(tmpdir(), 'stream-chat-http-'));
  for (const [key, value] of Object.entries({
    TWITCH_CLIENT_ID: 'test-client',
    TWITCH_CLIENT_SECRET: 'test-secret',
    KICK_CLIENT_ID: kick ? 'test-kick-client' : '',
    KICK_CLIENT_SECRET: 'test-kick-secret',
    LOG_LEVEL: 'info',
    NODE_ENV: 'test',
    RATE_LIMITING: String(rateLimiting),
    RATE_LIMIT_GLOBAL_MAX: '1000',
    RATE_LIMIT_API_MAX: '1000',
    RATE_LIMIT_OAUTH_MAX: '1',
    CACHE_PATH: path.join(directory, 'cache.json'),
  }))
    vi.stubEnv(key, value);
  const config = loadConfig();
  const cache = initCacheManager({
    ttl: 3600000,
    persistInterval: 300000,
    persistPath: config.cache.persistPath,
  });
  const metrics = initMetricsService();
  initTwitchAuthProvider();
  if (kick) initKickAuthService();
  initTwitchService();
  initKickService();
  const { createApp } = await import('../../src/app.js');
  const app = await createApp(config, cache);
  return {
    app,
    cache,
    metrics,
    async close() {
      // destroy's final persist must finish before deleting the temporary directory.
      const persist = vi.spyOn(cache, 'persist');
      cache.destroy();
      await persist.mock.results[0].value;
      persist.mockRestore();
      vi.unstubAllEnvs();
      await rm(directory, { recursive: true, force: true });
    },
  };
}
