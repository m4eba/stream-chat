/**
 * Twitch Authentication Controller
 */

import { Request, Response } from 'express';
import crypto from 'crypto';
import { getTwitchAuthProvider } from '../../services/twitch/auth-provider.js';
import { getCacheManager } from '../../services/cache/cache-manager.js';
import { ApiError } from '../../middleware/error-handler.js';
import { logger } from '../../services/logger/logger.js';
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
    try {
      // Generate unique state for CSRF protection
      const state = crypto.randomBytes(32).toString('hex');

      // Store OAuth session
      const session: OAuthSession = {
        state,
        platform: 'twitch',
        timestamp: Date.now(),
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
   * GET /callback?code=...&state=...
   *
   * Exchanges authorization code for access token
   */
  async handleCallback(req: Request, res: Response): Promise<void> {
    const { code, state, error, error_description } = req.query as Record<string, string>;

    if (error) {
      logger.warn({ error, error_description }, 'OAuth error received');
      res.status(400).json({
        error,
        message: error_description || 'Authorization failed',
      });
      return;
    }

    if (!code || !state) {
      res.status(400).json({
        error: 'MISSING_PARAMS',
        message: 'Missing code or state',
      });
      return;
    }

    try {
      // Verify state matches
      const session = this.cacheManager.get<OAuthSession>(`oauth:${state}`);

      if (!session) {
        throw new ApiError(400, 'Invalid or expired state', 'INVALID_STATE');
      }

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

      // Update session with tokens and user info
      const updatedSession = {
        ...session,
        tokenData: {
          ...tokenData,
          ...userInfo,
        },
      };

      this.cacheManager.set(`oauth:${state}`, updatedSession, 600000);

      // Return HTML page to communicate back to Qt app
      const html = `
        <html>
          <head>
            <title>Authorization Success</title>
            <script>
              window.close();
            </script>
          </head>
          <body>
            <h1>Authorization successful</h1>
            <p>You can close this window.</p>
            <script>
              // Notify parent window of success
              if (window.opener) {
                window.opener.postMessage({
                  type: 'oauth_success',
                  state: '${state}',
                  data: ${JSON.stringify(tokenData)}
                }, '*');
              }
              setTimeout(() => window.close(), 1000);
            </script>
          </body>
        </html>
      `;

      res.set('Content-Type', 'text/html').send(html);
    } catch (err) {
      logger.error({ error: err, state }, 'OAuth callback failed');

      const html = `
        <html>
          <head>
            <title>Authorization Failed</title>
          </head>
          <body>
            <h1>Authorization failed</h1>
            <p>An error occurred during authorization. Please try again.</p>
            <p><a href="javascript:window.close()">Close</a></p>
          </body>
        </html>
      `;

      res.status(500).set('Content-Type', 'text/html').send(html);
    }
  }

  /**
   * Get OAuth authorization status (for polling)
   * GET /twitch/auth/status/:state
   *
   * Response: { status: 'pending' | 'success' | 'error', data?: {...} }
   */
  async getAuthStatus(req: Request, res: Response): Promise<void> {
    const { state } = req.params;

    if (!state) {
      throw new ApiError(400, 'State parameter is required', 'MISSING_PARAM');
    }

    try {
      const session = this.cacheManager.get<any>(`oauth:${state}`);

      if (!session) {
        res.json({ status: 'expired', message: 'Authorization session expired' });
        return;
      }

      // Check if tokens are available
      if (session.tokenData) {
        logger.debug({ state }, 'Returning successful OAuth status');
        res.json({
          status: 'success',
          data: session.tokenData,
        });
      } else {
        res.json({ status: 'pending' });
      }
    } catch (err) {
      logger.error({ error: err, state }, 'Failed to get OAuth status');
      throw new ApiError(500, 'Failed to get authorization status', 'OAUTH_ERROR');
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
    const { refresh_token } = req.body;

    if (!refresh_token) {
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
