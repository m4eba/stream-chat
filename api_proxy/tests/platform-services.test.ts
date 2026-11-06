import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

const state = vi.hoisted(() => ({ cache: new Map<string, unknown>() }));
vi.mock('../src/services/cache/cache-manager.js', () => ({
  getCacheManager: () => ({ get: (key: string) => state.cache.get(key),
    set: (key: string, value: unknown) => state.cache.set(key, value) }),
}));
vi.mock('../src/config/index.js', () => ({ getConfigWithRedirectUris: () => ({
  twitch: { clientId: 'test-client', clientSecret: 'test-secret' },
  kick: { clientId: 'test-client', clientSecret: 'test-secret' },
}) }));
vi.mock('../src/services/metrics/metrics-service.js', () => ({ getMetricsService: () =>
  new Proxy({}, { get: () => ({ labels: () => ({ inc: () => {} }) }) }),
}));
import { TwitchService } from '../src/services/twitch/twitch-service.js';
import { KickService } from '../src/services/kick/kick-service.js';

beforeEach(() => state.cache.clear());
afterEach(() => vi.unstubAllGlobals());
const json = (data: unknown, status = 200) => new Response(JSON.stringify(data), {
  status, headers: { 'Content-Type': 'application/json' },
});

for (const [platform, create] of [
  ['twitch', () => { const service = new TwitchService(); return (name: string) => service.getUserByName(name); }],
  ['kick', () => { const service = new KickService(); return (name: string) => service.getUserBySlug(name); }],
] as const) {
  describe(`${platform} API service`, () => {
    it('shares an app-token request across concurrent API lookups', async () => {
      const fetcher = vi.fn(async (input: string | URL | Request) => String(input).includes('/token')
        ? json({ access_token: 'app-test-token', expires_in: 3600 })
        : json({ data: [{ id: '123', login: 'example', broadcaster_user_id: 123, slug: 'example' }] }));
      vi.stubGlobal('fetch', fetcher);
      const lookup = create();
      const users = await Promise.all(Array.from({ length: 5 }, () => lookup('example')));
      expect(users.every(Boolean)).toBe(true);
      expect(fetcher.mock.calls.filter(([url]) => String(url).includes('/token'))).toHaveLength(1);
      expect(fetcher).toHaveBeenCalledTimes(6);
    });
    it('allows retry after a failed token request', async () => {
      let requests = 0;
      vi.stubGlobal('fetch', vi.fn(async (input: string | URL | Request) => {
        if (String(input).includes('/token')) return ++requests === 1
          ? json({ error: 'temporary-error' }, 503)
          : json({ access_token: 'app-test-token', expires_in: 3600 });
        return json({ data: [] });
      }));
      const lookup = create();
      await expect(lookup('example')).rejects.toThrow();
      await expect(lookup('example')).resolves.toBeNull();
      expect(requests).toBe(2);
    });
    it('rejects malformed token responses before calling the platform API', async () => {
      const fetcher = vi.fn(async () => json({ expires_in: 3600 }));
      vi.stubGlobal('fetch', fetcher);
      await expect(create()('example')).rejects.toThrow('Invalid app access token response');
      expect(fetcher).toHaveBeenCalledTimes(1);
    });
  });
}

it('does not reorder the caller\'s Kick broadcaster list', async () => {
  vi.stubGlobal('fetch', vi.fn(async (input: string | URL | Request) => String(input).includes('/token')
    ? json({ access_token: 'test-token', expires_in: 3600 }) : json({ data: [] })));
  const ids = ['20', '10'];
  await new KickService().getStreamsByBroadcasterIds(ids);
  expect(ids).toEqual(['20', '10']);
});
