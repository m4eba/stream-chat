/**
 * Metrics collection middleware
 */

import { Request, Response, NextFunction } from 'express';
import { getMetricsService } from '../services/metrics/metrics-service.js';

export function metricsMiddleware(req: Request, res: Response, next: NextFunction): void {
  const start = Date.now();
  const metrics = getMetricsService();

  // Capture the original send function
  const originalSend = res.send;

  res.send = function (data: any) {
    const duration = (Date.now() - start) / 1000; // Convert to seconds
    const status = res.statusCode.toString();

    // Normalize route path to avoid cardinality explosion
    const route = normalizeRoute(req.path);

    // Record metrics
    metrics.httpRequestsTotal.labels(req.method, route, status).inc();
    metrics.httpRequestDuration.labels(req.method, route, status).observe(duration);

    // Call original send
    return originalSend.call(this, data);
  };

  next();
}

/**
 * Normalize route path to avoid metrics cardinality explosion
 * e.g., /twitch/users/123 -> /twitch/users/:id
 */
function normalizeRoute(path: string): string {
  // Remove trailing slashes
  path = path.replace(/\/$/, '');

  // Replace numeric IDs with :id
  path = path.replace(/\/\d+(?=\/|$)/g, '/:id');

  // Replace UUID-like patterns with :uuid
  path = path.replace(/\/[\w-]{36}(?=\/|$)/g, '/:uuid');

  return path || '/';
}
