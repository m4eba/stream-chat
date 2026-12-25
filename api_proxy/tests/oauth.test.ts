import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';
import type { Request, Response } from 'express';

const mocks = vi.hoisted(() => ({
  cache: new Map<string, unknown>(),
  exchangeCode: vi.fn(),
}));
vi.mock('../src/services/cache/cache-manager.js', () => ({
  getCacheManager: () => ({
    get: (key: string) => mocks.cache.get(key),
    set: (key: string, value: unknown) => mocks.cache.set(key, value),
    delete: (key: string) => mocks.cache.delete(key),
  }),
}));
vi.mock('../src/services/kick/auth.js', () => ({ getKickAuthService: () => ({ exchangeCode: mocks.exchangeCode }) }));
vi.mock('../src/services/twitch/auth-provider.js', () => ({
  getTwitchAuthProvider: () => ({ exchangeCode: mocks.exchangeCode, getClientId: () => 'test-client' }),
}));
import KickController from '../src/controllers/kick/auth-controller.js';
import TwitchController from '../src/controllers/twitch/auth-controller.js';

function response() {
  return { set: vi.fn().mockReturnThis(), redirect: vi.fn() };
}

beforeEach(() => {
  mocks.cache.clear();
  mocks.exchangeCode.mockReset().mockResolvedValue({ access_token: 'secret-access', refresh_token: 'secret-refresh', expires_in: 3600 });
  vi.stubGlobal('fetch', vi.fn().mockResolvedValue({ ok: true, json: async () => ({ data: [{ id: '123', user_id: '123', login: 'user' }] }) }));
});
afterEach(() => vi.unstubAllGlobals());

for (const [platform, Controller] of [['kick', KickController], ['twitch', TwitchController]] as const) {
  describe(`${platform} OAuth`, () => {
    it('exchanges the code once for simultaneous callbacks and keeps tokens from the browser', async () => {
      const controller = new Controller();
      const req = { query: { code: 'code', state: 'state' } } as unknown as Request;
      mocks.cache.set('oauth:state', { state: 'state', platform, appPort: 45678, codeVerifier: 'verifier' });
      const res = response();
      const callback = () => controller.handleCallback(req, res as unknown as Response);
      const results = await Promise.allSettled([callback(), callback()]);
      expect(results.map((result) => result.status)).toEqual(['fulfilled', 'rejected']);
      expect(mocks.exchangeCode).toHaveBeenCalledTimes(1);
      expect(res.redirect).toHaveBeenCalledTimes(1);
      const url = res.redirect.mock.calls[0][0] as string;
      expect(url).toMatch(/^http:\/\/127\.0\.0\.1:45678\/oauth\?/);
      expect(url).not.toContain('secret-');
    });
  });
}
