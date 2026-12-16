/**
 * Metrics collection middleware
 */

import { Request, Response, NextFunction } from 'express';
import { getMetricsService } from '../services/metrics/metrics-service.js';

export function metricsMiddleware(req: Request, res: Response, next: NextFunction): void {
  const start = Date.now();
  const metrics = getMetricsService();

  res.once('finish', () => {
    const duration = (Date.now() - start) / 1000;
    const status = res.statusCode.toString();
    const route = req.route?.path ?? 'unmatched';
    metrics.httpRequestsTotal.labels(req.method, route, status).inc();
    metrics.httpRequestDuration.labels(req.method, route, status).observe(duration);
  });
  next();
}
