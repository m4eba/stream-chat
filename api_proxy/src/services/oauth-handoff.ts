/**
 * Hands the result of a login to the app that started it.
 *
 * The app listens on a loopback port and names it when it asks for the login URL. After
 * the login the browser is sent to that port with a one-time code, which the app exchanges
 * for the tokens. So only the computer whose browser approved the login gets them, not
 * whoever created the login URL.
 */

import crypto from 'crypto';
import type { Request, Response } from 'express';
import { ApiError } from '../middleware/error-handler.js';
import { getCacheManager } from './cache/cache-manager.js';
import type { AuthResult, Platform } from '../types/common.js';

const CODE_TTL_MS = 60000;

interface LoginResult {
  platform: Platform;
  state: string;
  tokenData: AuthResult;
}

export function parseAppPort(req: Request): number {
  const port = req.body?.app_port;
  if (!Number.isInteger(port) || port < 1024 || port > 65535) {
    throw new ApiError(400, 'app_port must be the port the app listens on', 'INVALID_APP_PORT');
  }
  return port;
}

export function redirectToApp(
  res: Response,
  session: { state: string; appPort: number },
  result: { code: string } | { error: string }
): void {
  const query = new URLSearchParams({ state: session.state, ...result });
  res.set('Cache-Control', 'no-store');
  res.redirect(`http://127.0.0.1:${session.appPort}/oauth?${query}`);
}

export function createLoginCode(result: LoginResult): string {
  const code = crypto.randomBytes(32).toString('hex');
  getCacheManager().set(`oauth:code:${code}`, result, CODE_TTL_MS);
  return code;
}

export function redeemLoginCode(platform: Platform, req: Request, res: Response): void {
  const { state, code } = req.body ?? {};
  if (typeof state !== 'string' || typeof code !== 'string') {
    throw new ApiError(400, 'state and code are required', 'MISSING_PARAM');
  }

  const key = `oauth:code:${code}`;
  const result = getCacheManager().get<LoginResult>(key);
  if (!result || result.platform !== platform || result.state !== state) {
    throw new ApiError(400, 'Invalid or expired code', 'INVALID_CODE');
  }
  getCacheManager().delete(key);
  res.set('Cache-Control', 'no-store').json(result.tokenData);
}
