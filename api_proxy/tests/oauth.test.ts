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
  return { status: vi.fn().mockReturnThis(), set: vi.fn().mockReturnThis(),
    send: vi.fn().mockReturnThis(), json: vi.fn().mockReturnThis() };
}

beforeEach(() => {
  mocks.cache.clear();
  mocks.exchangeCode.mockReset().mockResolvedValue({ access_token: 'secret-access', refresh_token: 'secret-refresh', expires_in: 3600 });
  vi.stubGlobal('fetch', vi.fn().mockResolvedValue({ ok: true, json: async () => ({ data: [{ id: '123', user_id: '123', login: 'user' }] }) }));
});
afterEach(() => vi.unstubAllGlobals());

for (const [platform, Controller] of [['kick', KickController], ['twitch', TwitchController]] as const) {
  describe(`${platform} OAuth`, () => {
    it('does not disclose credentials to the browser and consumes the polling result once', async () => {
      const controller = new Controller();
      mocks.cache.set('oauth:state', { state: 'state', platform, timestamp: Date.now(), codeVerifier: 'verifier' });
      const res = response();
      await controller.handleCallback({ query: { code: 'code', state: 'state' } } as unknown as Request, res as unknown as Response);
      expect(mocks.exchangeCode).toHaveBeenCalledTimes(1);
      const html = res.send.mock.calls[0][0] as string;
      expect(html).not.toContain('secret-access');
      expect(html).not.toContain('secret-refresh');
      expect(html).not.toContain('postMessage');
      const poll = response();
      await controller.getAuthStatus({ params: { state: 'state' } } as unknown as Request, poll as unknown as Response);
      expect(poll.json).toHaveBeenCalledWith(expect.objectContaining({ status: 'success' }));
      expect(mocks.cache.has('oauth:state')).toBe(false);
      const second = response();
      await controller.getAuthStatus({ params: { state: 'state' } } as unknown as Request, second as unknown as Response);
      expect(second.json).toHaveBeenCalledWith(expect.objectContaining({ status: 'expired' }));
    });
    it('rejects cross-platform states and callback replays', async () => {
      const controller = new Controller();
      const req = { query: { code: 'code', state: 'state' } } as unknown as Request;
      mocks.cache.set('oauth:state', { platform: platform === 'kick' ? 'twitch' : 'kick', codeVerifier: 'verifier' });
      await controller.handleCallback(req, response() as unknown as Response);
      expect(mocks.exchangeCode).not.toHaveBeenCalled();
      mocks.cache.set('oauth:state', { platform, codeVerifier: 'verifier' });
      await Promise.all([controller.handleCallback(req, response() as unknown as Response), controller.handleCallback(req, response() as unknown as Response)]);
      expect(mocks.exchangeCode).toHaveBeenCalledTimes(1);
    });
  });
}
