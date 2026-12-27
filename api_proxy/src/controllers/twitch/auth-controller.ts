/**
 * Twitch Authentication Controller
 */

import { Request, Response } from 'express';
import crypto from 'crypto';
import { getTwitchAuthProvider } from '../../services/twitch/auth-provider.js';
import { getCacheManager } from '../../services/cache/cache-manager.js';
import { ApiError } from '../../middleware/error-handler.js';
import { logger } from '../../services/logger/logger.js';
import { createLoginCode, parseAppPort, redirectToApp } from '../../services/oauth-handoff.js';
import type { OAuthSession } from '../../types/common.js';

export default class TwitchAuthController {
  private authProvider = getTwitchAuthProvider();
  private cacheManager = getCacheManager();

  /**
   * Generate OAuth authorization URL
   * POST /twitch/auth/url
   *
   * Response: { url: string, state: string }
   */
  async getAuthUrl(req: Request, res: Response): Promise<void> {
    const appPort = parseAppPort(req);

    try {
      // Generate unique state for CSRF protection
      const state = crypto.randomBytes(32).toString('hex');

      // Store OAuth session
      const session: OAuthSession = {
        state,
        platform: 'twitch',
        timestamp: Date.now(),
        appPort,
      };

      this.cacheManager.set(`oauth:${state}`, session, 600000); // 10 minutes

      // Get auth URL from provider
      const url = this.authProvider.getAuthUrl(state);

      logger.info({ state }, 'OAuth authorization URL generated');

      res.json({
        url,
        state,
      });
    } catch (err) {
      logger.error({ error: err }, 'Failed to generate OAuth URL');
      throw new ApiError(500, 'Failed to generate authorization URL', 'OAUTH_ERROR');
    }
  }

  /**
   * Handle OAuth callback
   * GET /twitch/callback?code=...&state=...
   *
   * Exchanges authorization code for access token
   */
  async handleCallback(req: Request, res: Response): Promise<void> {
    const { code, state, error, error_description } = req.query as Record<string, string>;

    const session = state ? this.cacheManager.get<OAuthSession>(`oauth:${state}`) : null;
    if (!session || session.platform !== 'twitch') {
      throw new ApiError(400, 'Invalid or expired login. Start again in Stream Chat.', 'INVALID_STATE');
    }
    this.cacheManager.delete(`oauth:${state}`);

    if (error || !code) {
      logger.warn({ error, error_description }, 'OAuth error received');
      redirectToApp(res, session, { error: error || 'login_failed' });
      return;
    }

    try {
      // Exchange code for tokens
      const tokenData = await this.authProvider.exchangeCode(code);

      logger.info({ state }, 'OAuth authorization successful');

      // Fetch user info using the new access token
      let userInfo: { user_id: string; login: string; display_name: string; profile_image_url: string } = {
        user_id: '',
        login: '',
        display_name: '',
        profile_image_url: '',
      };

      try {
        const userResponse = await fetch('https://api.twitch.tv/helix/users', {
          headers: {
            Authorization: `Bearer ${tokenData.access_token}`,
            'Client-Id': this.authProvider.getClientId(),
          },
        });

        if (userResponse.ok) {
          const userData = (await userResponse.json()) as any;
          const user = userData.data?.[0];
          if (user) {
            userInfo = {
              user_id: user.id || '',
              login: user.login || '',
              display_name: user.display_name || '',
              profile_image_url: user.profile_image_url || '',
            };
            logger.info({ userId: userInfo.user_id, login: userInfo.login }, 'Twitch user info fetched');
          }
        } else {
          logger.warn({ status: userResponse.status }, 'Failed to fetch Twitch user info');
        }
      } catch (userErr) {
        logger.warn({ error: userErr }, 'Failed to fetch Twitch user info');
      }

      const loginCode = createLoginCode({
        platform: 'twitch',
        state,
        tokenData: { ...tokenData, ...userInfo },
      });
      redirectToApp(res, session, { code: loginCode });
    } catch (err) {
      logger.error({ error: err, state }, 'OAuth callback failed');

      redirectToApp(res, session, { error: 'login_failed' });
    }
  }

  /**
   * Refresh user access token
   * POST /twitch/auth/refresh
   *
   * Body: { refresh_token: string }
   * Response: { access_token: string, refresh_token: string, expires_in: number }
   */
  async refreshToken(req: Request, res: Response): Promise<void> {
    const refresh_token = req.body?.refresh_token;

    if (typeof refresh_token !== 'string' || !refresh_token.trim()) {
      throw new ApiError(400, 'Refresh token is required', 'MISSING_PARAM');
    }

    try {
      const tokenData = await this.authProvider.refreshToken(refresh_token);

      logger.info('User token refreshed');

      res.json(tokenData);
    } catch (err) {
      logger.error({ error: err }, 'Failed to refresh token');
      throw new ApiError(401, 'Failed to refresh token', 'REFRESH_ERROR');
    }
  }
}
