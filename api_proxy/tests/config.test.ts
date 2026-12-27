import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

vi.mock('dotenv', () => ({ default: { config: vi.fn() } }));
vi.mock('../src/services/logger/logger.js', () => ({ logger: { info: vi.fn(), error: vi.fn() } }));

beforeEach(() => {
  vi.resetModules();
  for (const key of [
    'PORT',
    'NODE_ENV',
    'PUBLIC_URL',
    'TRUSTED_PROXIES',
    'TWITCH_SCOPES',
    'KICK_CLIENT_ID',
    'KICK_CLIENT_SECRET',
    'KICK_SCOPES',
    'CACHE_TTL',
    'CACHE_PERSIST_INTERVAL',
    'CACHE_PATH',
    'RATE_LIMITING',
    'RATE_LIMIT_GLOBAL_WINDOW',
    'RATE_LIMIT_GLOBAL_MAX',
    'RATE_LIMIT_OAUTH_WINDOW',
    'RATE_LIMIT_OAUTH_MAX',
    'RATE_LIMIT_API_WINDOW',
    'RATE_LIMIT_API_MAX',
  ])
    vi.stubEnv(key, undefined);
  vi.stubEnv('TWITCH_CLIENT_ID', 'test-client');
  vi.stubEnv('TWITCH_CLIENT_SECRET', 'test-secret');
  vi.stubEnv('LOG_LEVEL', 'info');
});
afterEach(() => {
  vi.unstubAllEnvs();
  vi.restoreAllMocks();
});

describe('environment configuration', () => {
  it('uses defaults, loads lazily and returns the same cached configuration', async () => {
    const { getConfig, getConfigWithRedirectUris } = await import('../src/config/index.js');
    const config = getConfig();
    expect(config).toMatchObject({
      port: 8688,
      nodeEnv: 'development',
      trustedProxies: 0,
      twitch: { clientId: 'test-client', scopes: ['chat:read', 'chat:edit', 'user:read:email', 'user:read:emotes'] },
      cache: { defaultTtl: 3600000, persistInterval: 300000, persistPath: './cache/cache.json' },
      rateLimiting: { enabled: true, globalMax: 100, oauthMax: 10, apiMax: 200 },
    });
    expect(config.kick).toBeUndefined();
    expect(getConfig()).toBe(config);
    expect(getConfigWithRedirectUris().twitch.redirectUri).toBe('http://localhost:8688/twitch/callback');
    expect(getConfigWithRedirectUris().kick).toBeUndefined();
  });

  it('parses overrides and derives both callback URIs from the configured port', async () => {
    for (const [key, value] of Object.entries({
      PORT: '9876',
      NODE_ENV: 'production',
      TWITCH_SCOPES: 'chat:read,chat:edit',
      KICK_CLIENT_ID: 'kick-client',
      KICK_CLIENT_SECRET: 'kick-secret',
      KICK_SCOPES: 'user:read,chat:write',
      CACHE_TTL: '1500',
      CACHE_PERSIST_INTERVAL: '2000',
      CACHE_PATH: '/test/cache.json',
      RATE_LIMITING: 'false',
      RATE_LIMIT_GLOBAL_WINDOW: '4000',
      RATE_LIMIT_GLOBAL_MAX: '5',
      RATE_LIMIT_OAUTH_WINDOW: '6000',
      RATE_LIMIT_OAUTH_MAX: '7',
      RATE_LIMIT_API_WINDOW: '8000',
      RATE_LIMIT_API_MAX: '9',
    }))
      vi.stubEnv(key, value);
    const { loadConfig, getConfigWithRedirectUris } = await import('../src/config/index.js');
    expect(loadConfig()).toMatchObject({
      port: 9876,
      nodeEnv: 'production',
      kick: { scopes: ['user:read', 'chat:write'] },
      cache: { defaultTtl: 1500, persistInterval: 2000 },
      rateLimiting: {
        enabled: false,
        globalWindowMs: 4000,
        globalMax: 5,
        oauthWindowMs: 6000,
        oauthMax: 7,
        apiWindowMs: 8000,
        apiMax: 9,
      },
    });
    expect(getConfigWithRedirectUris()).toMatchObject({
      twitch: { redirectUri: 'http://localhost:9876/twitch/callback' },
      kick: { redirectUri: 'http://localhost:9876/kick/callback' },
    });
  });

  it('derives the callback URIs from the public URL', async () => {
    vi.stubEnv('PUBLIC_URL', 'https://proxy.example/');
    vi.stubEnv('KICK_CLIENT_ID', 'kick-client');
    vi.stubEnv('TRUSTED_PROXIES', '1');
    const { loadConfig, getConfigWithRedirectUris } = await import('../src/config/index.js');
    expect(loadConfig()).toMatchObject({ port: 8688, trustedProxies: 1 });
    expect(getConfigWithRedirectUris()).toMatchObject({
      twitch: { redirectUri: 'https://proxy.example/twitch/callback' },
      kick: { redirectUri: 'https://proxy.example/kick/callback' },
    });
  });

  it.each([
    ['PUBLIC_URL', 'proxy.example'],
    ['TRUSTED_PROXIES', 'all'],
    ['TWITCH_CLIENT_ID', ''],
    ['TWITCH_CLIENT_SECRET', ''],
    ['PORT', 'invalid'],
    ['CACHE_TTL', '-1'],
    ['CACHE_PERSIST_INTERVAL', '0'],
    ['RATE_LIMITING', 'yes'],
    ['NODE_ENV', 'unknown'],
    ['LOG_LEVEL', 'unknown'],
    ['RATE_LIMIT_API_MAX', '-1'],
  ])('rejects invalid %s before starting the server', async (key, value) => {
    vi.stubEnv(key, value);
    const exit = vi.spyOn(process, 'exit').mockImplementation(() => {
      throw new Error('configuration exit');
    });
    const { loadConfig } = await import('../src/config/index.js');
    expect(() => loadConfig()).toThrow('configuration exit');
    expect(exit).toHaveBeenCalledWith(1);
  });
});
