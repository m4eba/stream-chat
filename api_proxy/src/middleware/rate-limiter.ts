/**
 * Rate limiting middleware using express-rate-limit
 */

import rateLimit from 'express-rate-limit';
import { Request, Response, NextFunction } from 'express';
import { getConfig } from '../config/index.js';

const config = getConfig();

const noOpMiddleware = (req: Request, res: Response, next: NextFunction) => next();

/**
 * Global rate limiter - 100 requests per minute per IP
 */
const globalLimiter = config.rateLimiting.enabled
  ? rateLimit({
      windowMs: config.rateLimiting.globalWindowMs,
      max: config.rateLimiting.globalMax,
      message: 'Too many requests, please try again later',
      standardHeaders: true,
      legacyHeaders: false,
      skip: (req) => {
        return req.path === '/health' || req.path === '/metrics';
      },
    })
  : noOpMiddleware;

/**
 * OAuth rate limiter - 10 attempts per 5 minutes
 */
const oauthLimiter = config.rateLimiting.enabled
  ? rateLimit({
      windowMs: config.rateLimiting.oauthWindowMs,
      max: config.rateLimiting.oauthMax,
      message: 'Too many auth attempts, please try again later',
      standardHeaders: true,
      legacyHeaders: false,
      skipSuccessfulRequests: false,
    })
  : noOpMiddleware;

/**
 * API rate limiter - 200 requests per minute
 */
const apiLimiter = config.rateLimiting.enabled
  ? rateLimit({
      windowMs: config.rateLimiting.apiWindowMs,
      max: config.rateLimiting.apiMax,
      message: 'Too many requests, please try again later',
      standardHeaders: true,
      legacyHeaders: false,
    })
  : noOpMiddleware;

export const globalRateLimiter = globalLimiter;
export const oauthRateLimiter = oauthLimiter;
export const apiRateLimiter = apiLimiter;
