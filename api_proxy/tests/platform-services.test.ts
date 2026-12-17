import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

const state = vi.hoisted(() => ({ cache: new Map<string, unknown>() }));
vi.mock('../src/services/cache/cache-manager.js', () => ({
  getCacheManager: () => ({
    get: (key: string) => state.cache.get(key),
    set: (key: string, value: unknown) => state.cache.set(key, value),
  }),
}));
vi.mock('../src/config/index.js', () => ({
  getConfigWithRedirectUris: () => ({
    twitch: { clientId: 'test-client', clientSecret: 'test-secret' },
    kick: { clientId: 'test-client', clientSecret: 'test-secret' },
  }),
}));
vi.mock('../src/services/metrics/metrics-service.js', () => ({
  getMetricsService: () => new Proxy({}, { get: () => ({ labels: () => ({ inc: () => {} }) }) }),
}));
import { TwitchService } from '../src/services/twitch/twitch-service.js';
import { KickService } from '../src/services/kick/kick-service.js';

beforeEach(() => state.cache.clear());
afterEach(() => vi.unstubAllGlobals());
const json = (data: unknown, status = 200) =>
  new Response(JSON.stringify(data), {
    status,
    headers: { 'Content-Type': 'application/json' },
  });

for (const [platform, create] of [
  [
    'twitch',
    () => {
      const service = new TwitchService();
      return (name: string) => service.getUserByName(name);
    },
  ],
  [
    'kick',
    () => {
      const service = new KickService();
      return (name: string) => service.getUserBySlug(name);
    },
  ],
] as const) {
  describe(`${platform} API service`, () => {
    it('replaces rejected app tokens on the next request', async () => {
      let tokens = 0;
      const fetcher = vi.fn(async (input: string | URL | Request, options?: RequestInit) => {
        if (String(input).includes('/token'))
          return json({ access_token: `token-${++tokens}`, expires_in: 3600 });
        return (options?.headers as Record<string, string>).Authorization === 'Bearer token-1'
          ? json({ error: 'revoked' }, 401)
          : json({ data: [] });
      });
      vi.stubGlobal('fetch', fetcher);
      const lookup = create();
      await expect(lookup('example')).rejects.toThrow('401');
      await expect(lookup('example')).resolves.toBeNull();
      expect(tokens).toBe(2);
    });
    it('renews app tokens within the five-minute expiry buffer', async () => {
      let tokens = 0;
      const now = Date.now();
      const clock = vi.spyOn(Date, 'now').mockReturnValue(now);
      vi.stubGlobal(
        'fetch',
        vi.fn(async (input: string | URL | Request) =>
          String(input).includes('/token')
            ? json({ access_token: `token-${++tokens}`, expires_in: 3600 })
            : json({ data: [] })
        )
      );
      try {
        const lookup = create();
        await lookup('first');
        clock.mockReturnValue(now + 3299000);
        await lookup('second');
        expect(tokens).toBe(1);
        clock.mockReturnValue(now + 3300000);
        await lookup('third');
        expect(tokens).toBe(2);
      } finally {
        clock.mockRestore();
      }
    });
    it('shares an app-token request across concurrent API lookups', async () => {
      const fetcher = vi.fn(async (input: string | URL | Request) =>
        String(input).includes('/token')
          ? json({ access_token: 'app-test-token', expires_in: 3600 })
          : json({
              data: [{ id: '123', login: 'example', broadcaster_user_id: 123, slug: 'example' }],
            })
      );
      vi.stubGlobal('fetch', fetcher);
      const lookup = create();
      const users = await Promise.all(Array.from({ length: 5 }, () => lookup('example')));
      expect(users.every(Boolean)).toBe(true);
      expect(fetcher.mock.calls.filter(([url]) => String(url).includes('/token'))).toHaveLength(1);
      expect(fetcher).toHaveBeenCalledTimes(6);
    });
    it('allows retry after a failed token request', async () => {
      let requests = 0;
      vi.stubGlobal(
        'fetch',
        vi.fn(async (input: string | URL | Request) => {
          if (String(input).includes('/token'))
            return ++requests === 1
              ? json({ error: 'temporary-error' }, 503)
              : json({ access_token: 'app-test-token', expires_in: 3600 });
          return json({ data: [] });
        })
      );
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

for (const [platform, create] of [
  [
    'twitch',
    () => {
      const service = new TwitchService();
      return (names: string[]) => service.getStreamsByUserNames(names);
    },
  ],
  [
    'kick',
    () => {
      const service = new KickService();
      return (names: string[]) => service.getStreamsByChannelSlugs(names);
    },
  ],
] as const) {
  it(`${platform} stream cache returns keys matching each caller's capitalization`, async () => {
    const fetcher = vi.fn(async (input: string | URL | Request) =>
      String(input).includes('/token')
        ? json({ access_token: 'test-token', expires_in: 3600 })
        : json({ data: [] })
    );
    vi.stubGlobal('fetch', fetcher);
    const streams = create();
    expect(await streams(['Example'])).toEqual({ Example: null });
    expect(await streams(['example'])).toEqual({ example: null });
  });
}

it('batches Twitch stream lookups at 100 logins without mutating input', async () => {
  const fetcher = vi.fn(async (input: string | URL | Request) =>
    String(input).includes('/token')
      ? json({ access_token: 'test-token', expires_in: 3600 })
      : json({ data: [] })
  );
  vi.stubGlobal('fetch', fetcher);
  const names = Array.from({ length: 205 }, (_, i) => `user${i}`);
  const original = [...names];
  const result = await new TwitchService().getStreamsByUserNames(names);
  const batches = fetcher.mock.calls.filter(([url]) => String(url).includes('/streams'));
  expect(
    batches.map(([url]) => new URL(String(url)).searchParams.getAll('user_login').length)
  ).toEqual([100, 100, 5]);
  expect(Object.keys(result)).toEqual(names);
  expect(Object.values(result).every((value) => value === null)).toBe(true);
  expect(names).toEqual(original);
});

it('keeps Kick partial stream results when one upstream lookup fails', async () => {
  vi.stubGlobal(
    'fetch',
    vi.fn(async (input: string | URL | Request) => {
      const url = new URL(String(input));
      if (url.pathname.endsWith('/token'))
        return json({ access_token: 'test-token', expires_in: 3600 });
      if (url.searchParams.get('broadcaster_user_id') === '20')
        return json({ error: 'unavailable' }, 503);
      return json({
        data: [{ broadcaster_user_id: 10, slug: 'live', stream: { is_live: true, id: 8 } }],
      });
    })
  );
  const service = new KickService();
  expect(await service.getStreamsByBroadcasterIds(['10', '20'])).toMatchObject({
    10: { id: 8, slug: 'live' },
    20: null,
  });
  expect(await service.getUserById('10')).toMatchObject({ id: 10, username: 'live' });
});

for (const method of ['getUserById', 'getChannelById'] as const) {
  it(`Kick ${method} handles missing users and propagates upstream errors`, async () => {
    let status = 200;
    vi.stubGlobal(
      'fetch',
      vi.fn(async (input: string | URL | Request) =>
        String(input).includes('/token')
          ? json({ access_token: 'test-token', expires_in: 3600 })
          : json({ data: [] }, status)
      )
    );
    const service = new KickService();
    expect(await service[method]('42')).toBeNull();
    status = 503;
    await expect(service[method]('42')).rejects.toThrow('503');
  });
}

it('caches Kick channels by broadcaster ID and tolerates per-slug stream failures', async () => {
  const fetcher = vi.fn(async (input: string | URL | Request) => {
    const url = new URL(String(input));
    if (url.pathname.endsWith('/token'))
      return json({ access_token: 'test-token', expires_in: 3600 });
    if (url.searchParams.get('slug') === 'broken') return json({ error: 'unavailable' }, 503);
    return json({ data: [{ broadcaster_user_id: 42, slug: 'example' }] });
  });
  vi.stubGlobal('fetch', fetcher);
  const service = new KickService();
  const channel = await service.getChannelById('42');
  expect(channel).toMatchObject({ id: 42, slug: 'example', livestream: null });
  expect(await service.getChannelById('42')).toEqual(channel);
  expect(fetcher).toHaveBeenCalledTimes(2);
  expect(await service.getStreamsByChannelSlugs(['example', 'broken'])).toEqual({
    example: null,
    broken: null,
  });
});

it("does not reorder the caller's Kick broadcaster list", async () => {
  vi.stubGlobal(
    'fetch',
    vi.fn(async (input: string | URL | Request) =>
      String(input).includes('/token')
        ? json({ access_token: 'test-token', expires_in: 3600 })
        : json({ data: [] })
    )
  );
  const ids = ['20', '10'];
  await new KickService().getStreamsByBroadcasterIds(ids);
  expect(ids).toEqual(['20', '10']);
});
