/**
 * Global error handling middleware
 */

import { Request, Response, NextFunction } from 'express';
import { logger } from '../services/logger/logger.js';
import { ErrorResponse } from '../types/common.js';

export class ApiError extends Error {
  constructor(
    public statusCode: number,
    message: string,
    public code: string = 'INTERNAL_ERROR',
  ) {
    super(message);
    this.name = 'ApiError';
  }
}

export function errorHandlerMiddleware(
  err: Error,
  req: Request,
  res: Response,
  next: NextFunction,
): void {
  logger.error({ error: err, path: req.path, method: req.method }, 'Request error');

  let statusCode = 500;
  let message = 'Internal server error';
  let code = 'INTERNAL_ERROR';

  if (err instanceof ApiError) {
    statusCode = err.statusCode;
    message = err.message;
    code = err.code;
  } else if (err instanceof SyntaxError) {
    statusCode = 400;
    message = 'Invalid JSON';
    code = 'INVALID_JSON';
  }

  const response: ErrorResponse = {
    error: code,
    message,
    statusCode,
    timestamp: new Date().toISOString(),
  };

  res.status(statusCode).json(response);
}

export function asyncHandler(fn: (req: Request, res: Response, next: NextFunction) => Promise<any>) {
  return (req: Request, res: Response, next: NextFunction) => {
    Promise.resolve(fn(req, res, next)).catch(next);
  };
}
