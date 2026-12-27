/**
 * Kick Authentication Controller
 */

import crypto from 'crypto';
import { Request, Response } from 'express';
import { getKickAuthService } from '../../services/kick/auth.js';
import { getCacheManager } from '../../services/cache/cache-manager.js';
import { ApiError } from '../../middleware/error-handler.js';
import { logger } from '../../services/logger/logger.js';
import { createLoginCode, parseAppPort, redirectToApp } from '../../services/oauth-handoff.js';
import type { OAuthSession } from '../../types/common.js';

export default class KickAuthController {
  private authService = getKickAuthService();
  private cacheManager = getCacheManager();

  /**
   * POST /kick/auth/url
   * Generate OAuth authorization URL with PKCE
   */
  async getAuthUrl(req: Request, res: Response): Promise<void> {
    const appPort = parseAppPort(req);

    try {
      const state = crypto.randomBytes(32).toString('hex');
      const codeVerifier = this.authService.generateCodeVerifier();
      const codeChallenge = this.authService.generateCodeChallenge(codeVerifier);

      // Store OAuth session with code verifier
      const session: OAuthSession = {
        state,
        platform: 'kick',
        timestamp: Date.now(),
        appPort,
        codeVerifier,
      };

      this.cacheManager.set(`oauth:${state}`, session, 600000); // 10 minutes

      // Get auth URL
      const url = this.authService.getAuthUrl(state, codeChallenge);

      logger.info({ state }, 'Kick OAuth authorization URL generated');

      res.json({
        url,
        state,
      });
    } catch (err) {
      logger.error({ error: err }, 'Failed to generate Kick OAuth URL');
      throw new ApiError(500, 'Failed to generate authorization URL', 'OAUTH_ERROR');
    }
  }

  /**
   * GET /kick/callback
   * Handle OAuth callback
   */
  async handleCallback(req: Request, res: Response): Promise<void> {
    const { code, state, error, error_description } = req.query as Record<string, string>;

    const session = state ? this.cacheManager.get<OAuthSession>(`oauth:${state}`) : null;
    if (!session || session.platform !== 'kick' || !session.codeVerifier) {
      throw new ApiError(400, 'Invalid or expired login. Start again in Stream Chat.', 'INVALID_STATE');
    }
    this.cacheManager.delete(`oauth:${state}`);

    if (error || !code) {
      logger.warn({ error, error_description }, 'Kick OAuth error received');
      redirectToApp(res, session, { error: error || 'login_failed' });
      return;
    }

    try {
      // Exchange code for tokens
      const tokenData = await this.authService.exchangeCode(code, session.codeVerifier);

      logger.info({ state }, 'Kick OAuth authorization successful');

      // Fetch user info using the new access token
      let userInfo: { user_id: string; login: string; display_name: string; profile_image_url: string } = {
        user_id: '',
        login: '',
        display_name: '',
        profile_image_url: '',
      };

      try {
        const userResponse = await fetch('https://api.kick.com/public/v1/users', {
          headers: {
            Authorization: `Bearer ${tokenData.access_token}`,
            'Content-Type': 'application/json',
          },
        });

        if (userResponse.ok) {
          const userData = (await userResponse.json()) as any;
          const user = userData.data?.[0] || userData.data || userData;
          userInfo = {
            user_id: String(user.user_id || user.id || ''),
            login: user.slug || user.username || '',
            display_name: user.name || user.slug || user.username || '',
            profile_image_url: user.profile_pic || user.profile_picture || '',
          };
          logger.info({ userId: userInfo.user_id, login: userInfo.login }, 'Kick user info fetched');
        } else {
          logger.warn({ status: userResponse.status }, 'Failed to fetch Kick user info');
        }
      } catch (userErr) {
        logger.warn({ error: userErr }, 'Failed to fetch Kick user info');
      }

      const loginCode = createLoginCode({
        platform: 'kick',
        state,
        tokenData: { ...tokenData, ...userInfo },
      });
      redirectToApp(res, session, { code: loginCode });
    } catch (err) {
      logger.error({ error: err, state }, 'Kick OAuth callback failed');

      redirectToApp(res, session, { error: 'login_failed' });
    }
  }

  /**
   * POST /kick/auth/refresh
   * Refresh user access token
   */
  async refreshToken(req: Request, res: Response): Promise<void> {
    const refresh_token = req.body?.refresh_token;

    if (typeof refresh_token !== 'string' || !refresh_token.trim()) {
      throw new ApiError(400, 'Refresh token is required', 'MISSING_PARAM');
    }

    try {
      const tokenData = await this.authService.refreshToken(refresh_token);

      logger.info('Kick user token refreshed');

      res.json(tokenData);
    } catch (err) {
      logger.error({ error: err }, 'Failed to refresh Kick token');
      throw new ApiError(401, 'Failed to refresh token', 'REFRESH_ERROR');
    }
  }
}
