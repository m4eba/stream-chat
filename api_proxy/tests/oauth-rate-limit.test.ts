import { expect, it } from 'vitest';
import request from 'supertest';
import { testProxy } from './helpers/proxy.js';

it('applies the OAuth attempt budget to both Twitch and Kick authorization routes', async () => {
  const proxy = await testProxy(true, true);
  try {
    await request(proxy.app).post('/twitch/auth/url').expect(200);
    await request(proxy.app).post('/twitch/auth/url').expect(429);
    await request(proxy.app).post('/kick/auth/url').expect(429);
    await request(proxy.app).get('/health').expect(200);
  } finally {
    await proxy.close();
  }
});
