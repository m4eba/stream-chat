/**
 * Request/response logging middleware
 */

import { Request, Response, NextFunction } from 'express';
import { logger } from '../services/logger/logger.js';

export function requestLoggerMiddleware(req: Request, res: Response, next: NextFunction): void {
  const start = Date.now();

  // Log incoming request
  logger.info(
    {
      method: req.method,
      path: req.path,
      query: req.query,
      ip: req.ip,
    },
    'Incoming request',
  );

  // Capture response
  const originalSend = res.send;

  res.send = function (data: any) {
    const duration = Date.now() - start;
    const statusCode = res.statusCode;

    logger.info(
      {
        method: req.method,
        path: req.path,
        statusCode,
        duration,
        ip: req.ip,
      },
      'Request completed',
    );

    // Call original send
    return originalSend.call(this, data);
  };

  next();
}
