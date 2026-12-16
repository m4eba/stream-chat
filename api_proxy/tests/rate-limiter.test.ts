import express from 'express';
import request from 'supertest';
import { beforeEach, describe, expect, it, vi } from 'vitest';

const config = vi.hoisted(() => ({
  rateLimiting: {
    enabled: true,
    globalWindowMs: 60000,
    globalMax: 2,
    oauthWindowMs: 60000,
    oauthMax: 1,
    apiWindowMs: 60000,
    apiMax: 1,
  },
}));
vi.mock('../src/config/index.js', () => ({ getConfig: () => config }));
beforeEach(() => {
  vi.resetModules();
  config.rateLimiting.enabled = true;
});

async function app() {
  const { globalRateLimiter, oauthRateLimiter, apiRateLimiter } =
    await import('../src/middleware/rate-limiter.js');
  const server = express();
  server.use(globalRateLimiter);
  server.post('/auth', oauthRateLimiter, (_, res) => res.sendStatus(200));
  server.get('/api', apiRateLimiter, (_, res) => res.sendStatus(200));
  server.get('/{*path}', (_, res) => res.sendStatus(200));
  return server;
}

describe('rate limiting', () => {
  it('exempts health and metrics from the global request budget', async () => {
    const server = await app();
    for (let i = 0; i < 3; i++) {
      await request(server).get('/health').expect(200);
      await request(server).get('/metrics').expect(200);
    }
    await request(server).get('/first').expect(200);
    await request(server).get('/second').expect(200);
    const limited = await request(server).get('/third').expect(429);
    expect(limited.text).toContain('Too many requests');
    expect(limited.headers['ratelimit-limit']).toBe('2');
    expect(limited.headers['retry-after']).toBeDefined();
  });

  it.each([
    ['post', '/auth', 'Too many auth attempts'],
    ['get', '/api', 'Too many requests'],
  ] as const)(
    'enforces the %s %s budget independently of the global budget',
    async (method, route, message) => {
      const server = await app();
      await request(server)[method](route).expect(200);
      expect((await request(server)[method](route).expect(429)).text).toContain(message);
    }
  );

  it('bypasses all budgets when disabled in configuration', async () => {
    config.rateLimiting.enabled = false;
    const server = await app();
    for (let i = 0; i < 4; i++) {
      await request(server).post('/auth').expect(200);
      await request(server).get('/api').expect(200);
    }
  });
});
