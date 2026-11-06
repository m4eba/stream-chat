import { describe, expect, it } from 'vitest';
import express from 'express';
import request from 'supertest';
import { initMetricsService } from '../src/services/metrics/metrics-service.js';
import { metricsMiddleware } from '../src/middleware/metrics.js';

describe('HTTP metrics', () => {
  it('counts each JSON response once and uses bounded route labels', async () => {
    const metrics = initMetricsService();
    const app = express();
    app.use(metricsMiddleware);
    app.get('/users/:name', (_req, res) => { res.json({ ok: true }); });
    await request(app).get('/users/alice').expect(200);
    await request(app).get('/users/bob').expect(200);
    await request(app).get('/unknown-one').expect(404);
    await request(app).get('/unknown-two').expect(404);
    const result = await metrics.httpRequestsTotal.get();
    expect(result.values).toHaveLength(2);
    expect(result.values).toEqual(expect.arrayContaining([
      expect.objectContaining({ labels: { method: 'GET', route: '/users/:name', status: '200' }, value: 2 }),
      expect.objectContaining({ labels: { method: 'GET', route: 'unmatched', status: '404' }, value: 2 }),
    ]));
  });
});
