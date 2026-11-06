/**
 * Request/response logging middleware
 */

import { Request, Response, NextFunction } from 'express';
import { logger } from '../services/logger/logger.js';

export function requestLoggerMiddleware(req: Request, res: Response, next: NextFunction): void {
  const start = Date.now();

  res.once('finish', () => {
    logger.info({
      method: req.method,
      route: req.route?.path ?? 'unmatched',
      statusCode: res.statusCode,
      duration: Date.now() - start,
    }, 'Request completed');
  });
  next();
}
