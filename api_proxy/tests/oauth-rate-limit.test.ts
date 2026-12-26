import { expect, it, vi } from 'vitest';
import request from 'supertest';
import { testProxy } from './helpers/proxy.js';

it('applies the OAuth attempt budget to both Twitch and Kick authorization routes', async () => {
  const proxy = await testProxy(true, true);
  try {
    await request(proxy.app).post('/twitch/auth/url').send({ app_port: 45678 }).expect(200);
    await request(proxy.app).post('/twitch/auth/url').expect(429);
    await request(proxy.app).post('/kick/auth/url').expect(429);
    await request(proxy.app).get('/health').expect(200);
  } finally {
    await proxy.close();
  }
});

it('gives every client behind a trusted proxy its own budget', async () => {
  vi.stubEnv('TRUSTED_PROXIES', '1');
  const proxy = await testProxy(true, true);
  const login = (forwardedFor: string) =>
    request(proxy.app)
      .post('/twitch/auth/url')
      .set('X-Forwarded-For', forwardedFor)
      .send({ app_port: 45678 });
  try {
    await login('203.0.113.1').expect(200);
    await login('203.0.113.2').expect(200);
    // Only the trusted proxy's own entry counts, the client can send any others
    await login('198.51.100.7, 203.0.113.1').expect(429);
  } finally {
    await proxy.close();
  }
});
