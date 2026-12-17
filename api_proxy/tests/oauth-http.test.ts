import { createHash } from 'node:crypto';
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';
import request from 'supertest';
import { json, testProxy } from './helpers/proxy.js';

const exchange = vi.hoisted(() => vi.fn());
// Twurple uses its own HTTP transport. All other code, including its provider, is real.
vi.mock('@twurple/auth', async (importOriginal) => ({
  ...(await importOriginal<typeof import('@twurple/auth')>()),
  exchangeCode: exchange,
}));

const tokens = {
  access_token: 'private-access',
  refresh_token: 'private-refresh',
  expires_in: 7200,
};
let proxy: Awaited<ReturnType<typeof testProxy>>;
let fetcher: ReturnType<typeof vi.fn<typeof fetch>>;
beforeEach(async () => {
  proxy = await testProxy();
  exchange.mockReset().mockResolvedValue({
    accessToken: tokens.access_token,
    refreshToken: tokens.refresh_token,
    expiresIn: tokens.expires_in,
  });
  fetcher = vi.fn<typeof fetch>(async (input) =>
    String(input).includes('/token')
      ? json(tokens)
      : json({
          data: [
            {
              id: '42',
              user_id: 42,
              login: 'example',
              slug: 'example',
              display_name: 'Example',
              name: 'Example',
            },
          ],
        })
  );
  vi.stubGlobal('fetch', fetcher);
});
afterEach(async () => {
  vi.restoreAllMocks();
  vi.unstubAllGlobals();
  await proxy.close();
});

for (const platform of ['twitch', 'kick'] as const) {
  const callback = platform === 'kick' ? '/kick/callback' : '/callback';
  const authorize = async () =>
    (await request(proxy.app).post(`/${platform}/auth/url`).expect(200)).body;
  const poll = (state: string) => request(proxy.app).get(`/${platform}/auth/status/${state}`);

  describe(`${platform} OAuth over HTTP`, () => {
    it('generates unique states and keeps PKCE verifiers on the server', async () => {
      const { state, url } = await authorize();
      expect(state).toMatch(/^[a-f0-9]{64}$/);
      expect((await authorize()).state).not.toBe(state);
      const params = new URL(url).searchParams;
      expect(params.get('state')).toBe(state);
      expect(params.get('response_type')).toBe('code');
      expect(params.get('redirect_uri')).toMatch(new RegExp(`${callback}$`));
      expect(params.get('scope')).toContain('chat:');
      const session = proxy.cache.get<{ codeVerifier: string }>(`oauth:${state}`)!;
      if (platform === 'kick') {
        expect(session.codeVerifier).toMatch(/^[A-Za-z0-9_-]{43}$/);
        expect(params.get('code_challenge_method')).toBe('S256');
        expect(params.get('code_challenge')).toBe(
          createHash('sha256').update(session.codeVerifier).digest('base64url')
        );
        expect(url).not.toContain(session.codeVerifier);
      }
      expect((await poll(state).expect(200)).body).toEqual({ status: 'pending' });
      expect(fetcher).not.toHaveBeenCalled();
    });

    it('exchanges the code, returns credentials to the app once, and rejects callback replay', async () => {
      const { state } = await authorize();
      const result = await request(proxy.app)
        .get(callback)
        .query({ code: 'test-code', state })
        .expect(200);
      expect(result.headers['content-type']).toContain('text/html');
      expect(result.text).toContain('Authorization successful');
      expect(result.text).not.toContain(tokens.access_token);
      expect(result.text).not.toContain(tokens.refresh_token);
      if (platform === 'kick') {
        const [url, options] = fetcher.mock.calls[0];
        expect(String(url)).toBe('https://id.kick.com/oauth/token');
        const body = new URLSearchParams(String(options?.body));
        expect(body.get('code')).toBe('test-code');
        expect(body.get('grant_type')).toBe('authorization_code');
        expect(body.get('code_verifier')).toMatch(/^[A-Za-z0-9_-]{43}$/);
      } else {
        expect(exchange).toHaveBeenCalledWith(
          'test-client',
          'test-secret',
          'test-code',
          expect.stringContaining('/callback')
        );
      }
      const calls = fetcher.mock.calls.length;
      await request(proxy.app).get(callback).query({ code: 'test-code', state }).expect(500);
      expect(fetcher).toHaveBeenCalledTimes(calls);
      expect((await poll(state).expect(200)).body).toMatchObject({
        status: 'success',
        data: { ...tokens, user_id: '42', login: 'example' },
      });
      expect((await poll(state).expect(200)).body.status).toBe('expired');
    });

    it.each(['denied', 'missing', 'unknown', 'cross-platform', 'expired'])(
      'rejects %s callbacks without token exchange',
      async (scenario) => {
        const { state } = await authorize();
        const query: Record<string, string> = { code: 'test-code', state };
        if (scenario === 'denied')
          Object.assign(query, { error: 'access_denied', error_description: 'User declined' });
        if (scenario === 'missing') delete query.code;
        if (scenario === 'unknown') query.state = 'unknown';
        if (scenario === 'cross-platform')
          proxy.cache.set(`oauth:${state}`, { platform: platform === 'kick' ? 'twitch' : 'kick' });
        if (scenario === 'expired') {
          const now = Date.now();
          vi.spyOn(Date, 'now').mockReturnValue(now + 600000);
        }
        await request(proxy.app)
          .get(callback)
          .query(query)
          .expect(['denied', 'missing'].includes(scenario) ? 400 : 500);
        expect(fetcher).not.toHaveBeenCalled();
        expect(exchange).not.toHaveBeenCalled();
      }
    );

    it.each(['http-error', 'network-error'])(
      'keeps authentication usable when user profile lookup has a %s',
      async (failure) => {
        const { state } = await authorize();
        fetcher.mockImplementation(async (input) => {
          if (String(input).includes('/token')) return json(tokens);
          if (failure === 'network-error') throw new Error('offline');
          return json({ error: 'unavailable' }, 503);
        });
        await request(proxy.app).get(callback).query({ code: 'test-code', state }).expect(200);
        expect((await poll(state).expect(200)).body).toMatchObject({
          status: 'success',
          data: { ...tokens, user_id: '', login: '' },
        });
      }
    );

    it('consumes state after a failed token exchange and allows a new attempt', async () => {
      const { state } = await authorize();
      exchange.mockRejectedValue(new Error('invalid code'));
      fetcher.mockResolvedValue(json({ error: 'invalid_grant' }, 400));
      const result = await request(proxy.app)
        .get(callback)
        .query({ code: 'bad-code', state })
        .expect(500);
      expect(result.text).not.toContain('invalid_grant');
      expect((await poll(state).expect(200)).body.status).toBe('expired');
      expect((await poll((await authorize()).state).expect(200)).body.status).toBe('pending');
    });

    it('refreshes tokens and preserves a refresh token when the provider omits it', async () => {
      fetcher.mockResolvedValue(json({ access_token: 'new-access', expires_in: 1200 }));
      const result = await request(proxy.app)
        .post(`/${platform}/auth/refresh`)
        .send({ refresh_token: 'old-refresh' })
        .expect(200);
      expect(result.body).toEqual({
        access_token: 'new-access',
        refresh_token: 'old-refresh',
        expires_in: 1200,
      });
      const [input, options] = fetcher.mock.calls[0];
      expect(String(input)).toMatch(platform === 'kick' ? /id.kick.com/ : /id.twitch.tv/);
      const body = new URLSearchParams(String(options?.body));
      expect(body.get('grant_type')).toBe('refresh_token');
      expect(body.get('refresh_token')).toBe('old-refresh');
    });

    it('returns 401 for a rejected refresh', async () => {
      fetcher.mockResolvedValue(json({ error: 'invalid_grant' }, 400));
      expect(
        (
          await request(proxy.app)
            .post(`/${platform}/auth/refresh`)
            .send({ refresh_token: 'bad' })
            .expect(401)
        ).body
      ).toMatchObject({ error: 'REFRESH_ERROR', statusCode: 401 });
    });

    it.each([
      undefined,
      {},
      { refresh_token: 123 },
      { refresh_token: ['bad'] },
      { refresh_token: ' ' },
    ])('rejects invalid refresh request %j before contacting the provider', async (body) => {
      const req = request(proxy.app).post(`/${platform}/auth/refresh`);
      await (body === undefined ? req : req.send(body)).expect(400);
      expect(fetcher).not.toHaveBeenCalled();
    });
  });
}
