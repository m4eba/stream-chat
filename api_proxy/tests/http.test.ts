import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';
import request from 'supertest';
import { json, testProxy } from './helpers/proxy.js';

const user = { id: '42', login: 'example', display_name: 'Example' };
const emote = { id: '25', name: 'Kappa', images: { url_1x: '1x', url_2x: '2x', url_4x: '4x' } };
const channel = {
  broadcaster_user_id: 42,
  slug: 'example',
  channel_description: 'Example',
  stream_title: 'Live',
  category: { id: 15, name: 'Just Chatting' },
  stream: {
    id: 8,
    is_live: true,
    viewer_count: 21,
    language: 'en',
    thumbnail: 'https://example.test/preview.jpg',
    start_time: '2026-01-01T00:00:00Z',
  },
};

let proxy: Awaited<ReturnType<typeof testProxy>>;
let fetcher: ReturnType<typeof vi.fn<typeof fetch>>;
beforeEach(async () => {
  proxy = await testProxy();
  fetcher = vi.fn<typeof fetch>(async (input) => {
    const url = new URL(String(input));
    if (url.pathname.endsWith('/token'))
      return json({ access_token: 'test-token', expires_in: 3600 });
    if (url.pathname.includes('/badges'))
      return json({
        data: [{ set_id: 'subscriber', versions: [{ id: '1', image_url_1x: 'badge-image' }] }],
      });
    if (url.pathname.includes('/emotes')) return json({ data: [emote] });
    if (url.hostname === 'api.kick.com') return json({ data: [channel] });
    if (url.pathname.endsWith('/streams'))
      return json({
        data: [
          { id: '8', user_id: '42', user_login: 'example', user_name: 'Example', title: 'Live' },
        ],
      });
    if (url.pathname.endsWith('/videos'))
      return json({ data: [{ id: '9', title: 'Old' }], pagination: { cursor: 'next' } });
    return json({ data: [user] });
  });
  vi.stubGlobal('fetch', fetcher);
});
afterEach(async () => {
  vi.restoreAllMocks();
  vi.unstubAllGlobals();
  await proxy.close();
});

describe('HTTP API using production controllers, services and middleware', () => {
  it('reports real cache statistics, CORS and Prometheus metrics', async () => {
    proxy.cache.set('sample', true);
    proxy.cache.get('sample');
    proxy.cache.get('missing');
    const health = await request(proxy.app)
      .get('/health')
      .set('Origin', 'https://example.test')
      .expect(200);
    expect(health.headers['access-control-allow-origin']).toBe('*');
    expect(health.body).toMatchObject({
      status: 'ok',
      cache: { hits: 1, misses: 1, entries: 1 },
      twitch: { configured: true },
      kick: { configured: true },
    });
    expect(Date.parse(health.body.timestamp)).toBeGreaterThan(0);
    const metrics = await request(proxy.app).get('/metrics').expect(200);
    expect(metrics.headers['content-type']).toContain('text/plain');
    expect(metrics.text).toContain('http_requests_total');
    expect(metrics.text).toContain('route="/health"');
    expect(fetcher).not.toHaveBeenCalled();
  });

  it.each([
    '/twitch/badges/global',
    '/twitch/badges/channel/example',
    '/twitch/badges/channel/id/42',
  ])('returns flattened badge versions and caches %s', async (route) => {
    expect((await request(proxy.app).get(route).expect(200)).body).toEqual({
      'subscriber/1': 'badge-image',
    });
    const badgeCalls = () =>
      fetcher.mock.calls.filter(([url]) => String(url).includes('/badges')).length;
    expect(badgeCalls()).toBe(1);
    await request(proxy.app).get(route).expect(200);
    expect(badgeCalls()).toBe(1);
  });

  it.each(['/twitch/emotes/global', '/twitch/emotes/channel/42'])(
    'returns emote images and default metadata, then serves %s from cache',
    async (route) => {
      expect((await request(proxy.app).get(route).expect(200)).body).toEqual([
        { ...emote, format: [], scale: [], theme_mode: [] },
      ]);
      const calls = fetcher.mock.calls.length;
      await request(proxy.app).get(route).expect(200);
      expect(fetcher).toHaveBeenCalledTimes(calls);
    }
  );

  it('collects every page of a user\'s emotes with the user\'s own token', async () => {
    const page = (id: string, owner_id: string, cursor?: string) => ({
      data: [{ id, name: `emote${id}`, owner_id, format: ['static'] }],
      template: 'https://cdn.test/{{id}}/{{format}}/{{theme_mode}}/{{scale}}',
      pagination: cursor ? { cursor } : {},
    });
    fetcher.mockImplementation(async (input) => {
      const url = new URL(String(input));
      if (url.pathname.endsWith('/token'))
        return json({ access_token: 'app-token', expires_in: 3600 });
      if (url.pathname.endsWith('/chat/emotes/user'))
        return json(url.searchParams.get('after') ? page('2', '0') : page('1', '42', 'next'));
      return json({ data: [user] });
    });
    const get = () =>
      request(proxy.app).get('/twitch/emotes/user/7').set('Authorization', 'Bearer user-token');

    const result = await get().expect(200);
    expect(result.headers['cache-control']).toBe('no-store');
    expect(result.body).toMatchObject([
      {
        id: '1',
        name: 'emote1',
        owner_name: 'Example',
        images: { url_1x: 'https://cdn.test/1/static/dark/1.0', url_4x: 'https://cdn.test/1/static/dark/3.0' },
      },
      { id: '2', name: 'emote2', owner_name: '' },
    ]);
    const emoteCalls = () =>
      fetcher.mock.calls.filter(([url]) => String(url).includes('/chat/emotes/user'));
    expect(emoteCalls()).toHaveLength(2);
    for (const [url, options] of emoteCalls()) {
      expect(new URL(String(url)).searchParams.get('user_id')).toBe('7');
      expect(options?.headers).toMatchObject({ Authorization: 'Bearer user-token' });
    }
    await get().expect(200);
    expect(emoteCalls()).toHaveLength(4);
  });

  it.each([
    ['Missing scope: user:read:emotes', 403, 'MISSING_SCOPE'],
    ['Invalid OAuth token', 401, 'INVALID_TOKEN'],
  ])('reports "%s" so the app can ask for a new sign-in', async (message, status, error) => {
    fetcher.mockResolvedValue(json({ status: 401, message }, 401));
    const result = await request(proxy.app)
      .get('/twitch/emotes/user/7')
      .set('Authorization', 'Bearer user-token')
      .expect(status);
    expect(result.body.error).toBe(error);
  });

  it('refuses to list user emotes without a token', async () => {
    const result = await request(proxy.app).get('/twitch/emotes/user/7').expect(401);
    expect(result.body.error).toBe('MISSING_TOKEN');
    expect(fetcher).not.toHaveBeenCalled();
  });

  it.each(['/twitch/users/example', '/twitch/users/id/42'])(
    'looks up users through %s with authentication headers',
    async (route) => {
      expect((await request(proxy.app).get(route).expect(200)).body).toMatchObject(user);
      const [input, options] = fetcher.mock.calls.at(-1)!;
      const url = new URL(String(input));
      expect(url.pathname).toBe('/helix/users');
      expect(url.searchParams.get(route.includes('/id/') ? 'id' : 'login')).toBe(
        route.split('/').at(-1)
      );
      expect(options?.headers).toMatchObject({
        Authorization: 'Bearer test-token',
        'Client-ID': 'test-client',
      });
    }
  );

  it('looks up Kick users and channels and caches channel metadata', async () => {
    expect((await request(proxy.app).get('/kick/users/example').expect(200)).body).toMatchObject({
      id: 42,
      username: 'example',
    });
    const result = await request(proxy.app).get('/kick/channels/example').expect(200);
    expect(result.body).toMatchObject({
      id: 42,
      slug: 'example',
      livestream: { id: 8, viewer_count: 21 },
      chatroom: { id: 0, chatable_id: 42 },
    });
    const calls = fetcher.mock.calls.length;
    await request(proxy.app).get('/kick/channels/example').expect(200);
    expect(fetcher).toHaveBeenCalledTimes(calls);
  });

  it('filters offline Twitch streams and preserves requested login keys', async () => {
    const result = await request(proxy.app)
      .get('/twitch/streams')
      .query({ logins: ' Example, , offline ' })
      .expect(200);
    expect(result.body.streams).toEqual({
      Example: expect.objectContaining({ id: '8', title: 'Live' }),
    });
    expect(
      new URL(String(fetcher.mock.calls.at(-1)![0])).searchParams.getAll('user_login')
    ).toEqual(['Example', 'offline']);
    const calls = fetcher.mock.calls.length;
    await request(proxy.app)
      .get('/twitch/streams')
      .query({ logins: 'offline,Example' })
      .expect(200);
    expect(fetcher).toHaveBeenCalledTimes(calls);
  });

  it('returns pages of past broadcasts', async () => {
    const result = await request(proxy.app)
      .get('/twitch/videos')
      .query({ user_id: '42', after: 'abc' })
      .expect(200);
    expect(result.body).toEqual({
      data: [{ id: '9', title: 'Old' }],
      pagination: { cursor: 'next' },
    });
    const asked = new URL(String(fetcher.mock.calls.at(-1)![0])).searchParams;
    expect(Object.fromEntries(asked)).toEqual({
      user_id: '42',
      type: 'archive',
      first: '100',
      after: 'abc',
    });
    await request(proxy.app).get('/twitch/videos').expect(400);
    await request(proxy.app).get('/twitch/videos?user_id=example').expect(400);
  });

  it('returns live Kick streams and serves repeated requests from cache', async () => {
    const route = '/kick/streams?slugs=example';
    expect((await request(proxy.app).get(route).expect(200)).body.streams.example).toMatchObject({
      id: 8,
      title: 'Live',
      game_name: 'Just Chatting',
      viewer_count: 21,
      thumbnail_url: channel.stream.thumbnail,
    });
    const calls = fetcher.mock.calls.length;
    await request(proxy.app).get(route).expect(200);
    expect(fetcher).toHaveBeenCalledTimes(calls);
  });

  it('returns default and custom thumbnails and supports redirects', async () => {
    const result = await request(proxy.app).get('/twitch/thumbnail/example').expect(200);
    expect(result.body).toEqual({
      channel: 'example',
      url: expect.stringContaining('-320x180.jpg'),
    });
    const redirect = await request(proxy.app)
      .get('/twitch/thumbnail/example?width=640&height=360&redirect=true')
      .expect(302);
    expect(redirect.headers.location).toContain('-640x360.jpg');
  });

  it.each([
    '/twitch/users/example',
    '/twitch/users/id/42',
    '/twitch/badges/channel/example',
    '/twitch/thumbnail/example',
    '/kick/users/example',
    '/kick/channels/example',
  ])('returns 404 for absent users/channels at %s', async (route) => {
    fetcher.mockImplementation(async (input) =>
      String(input).includes('/token')
        ? json({ access_token: 'test-token', expires_in: 3600 })
        : json({ data: [] })
    );
    expect((await request(proxy.app).get(route).expect(404)).body.error).toMatch(/not found/);
  });

  it.each([
    '/twitch/badges/global',
    '/twitch/badges/channel/example',
    '/twitch/badges/channel/id/42',
    '/twitch/emotes/global',
    '/twitch/emotes/channel/42',
    '/twitch/users/example',
    '/twitch/users/id/42',
    '/twitch/streams?logins=example',
    '/twitch/thumbnail/example',
    '/kick/users/example',
    '/kick/channels/example',
  ])('maps upstream failures to a safe error response at %s', async (route) => {
    fetcher.mockResolvedValue(json({ error: 'private upstream detail' }, 503));
    const result = await request(proxy.app).get(route).expect(500);
    expect(result.body).toMatchObject({
      statusCode: 500,
      error: route.startsWith('/kick') ? 'KICK_API_ERROR' : 'TWITCH_API_ERROR',
    });
    expect(JSON.stringify(result.body)).not.toContain('private upstream detail');
  });

  it.each([
    '/twitch/streams',
    '/kick/streams',
    '/twitch/streams?logins=a&logins=b',
    '/kick/streams?slugs=a&slugs=b',
    '/twitch/streams?logins=%20,%20',
    '/kick/streams?slugs=%20,%20',
  ])(
    'rejects missing or invalid stream filters at %s before contacting upstream',
    async (route) => {
      expect((await request(proxy.app).get(route).expect(400)).body.statusCode).toBe(400);
      expect(fetcher).not.toHaveBeenCalled();
    }
  );

  it('handles malformed JSON and unmatched routes', async () => {
    expect(
      (
        await request(proxy.app)
          .post('/twitch/auth/url')
          .set('Content-Type', 'application/json')
          .send('{')
          .expect(400)
      ).body
    ).toMatchObject({ error: 'INVALID_JSON' });
    expect((await request(proxy.app).get('/unknown').expect(404)).body).toEqual({
      error: 'Not found',
      path: '/unknown',
    });
  });

  it('returns 500 if metrics generation fails', async () => {
    vi.spyOn(proxy.metrics, 'getMetrics').mockRejectedValue(new Error('metrics failed'));
    expect((await request(proxy.app).get('/metrics').expect(500)).body).toEqual({
      error: 'Failed to generate metrics',
    });
  });

  it('omits Kick routes when credentials are not configured', async () => {
    await proxy.close();
    proxy = await testProxy(false);
    expect((await request(proxy.app).get('/health').expect(200)).body.kick.configured).toBe(false);
    await request(proxy.app).get('/kick/channels/example').expect(404);
  });
});
