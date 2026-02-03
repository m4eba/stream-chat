/**
 * Kick Authentication Controller
 */

import crypto from 'crypto';
import { Request, Response } from 'express';
import { getKickAuthService } from '../../services/kick/auth.js';
import { getCacheManager } from '../../services/cache/cache-manager.js';
import { ApiError } from '../../middleware/error-handler.js';
import { logger } from '../../services/logger/logger.js';
import type { OAuthSession } from '../../types/common.js';

export default class KickAuthController {
  private authService = getKickAuthService();
  private cacheManager = getCacheManager();

  /**
   * POST /kick/auth/url
   * Generate OAuth authorization URL with PKCE
   */
  async getAuthUrl(req: Request, res: Response): Promise<void> {
    try {
      const state = crypto.randomBytes(32).toString('hex');
      const codeVerifier = this.authService.generateCodeVerifier();
      const codeChallenge = this.authService.generateCodeChallenge(codeVerifier);

      // Store OAuth session with code verifier
      const session: OAuthSession = {
        state,
        platform: 'kick',
        timestamp: Date.now(),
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

    if (error) {
      logger.warn({ error, error_description }, 'Kick OAuth error received');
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
      // Verify and get session with code verifier
      const session = this.cacheManager.get<OAuthSession>(`oauth:${state}`);

      if (!session || !session.codeVerifier) {
        throw new ApiError(400, 'Invalid or expired state', 'INVALID_STATE');
      }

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

      // Update session with tokens and user info
      const updatedSession = {
        ...session,
        tokenData: {
          ...tokenData,
          ...userInfo,
        },
      };

      this.cacheManager.set(`oauth:${state}`, updatedSession, 600000);

      // Return HTML with success message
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
      logger.error({ error: err, state }, 'Kick OAuth callback failed');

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
   * GET /kick/auth/status/:state
   * Get OAuth authorization status (for polling)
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

      if (session.tokenData) {
        logger.debug({ state }, 'Returning successful Kick OAuth status');
        res.json({
          status: 'success',
          data: session.tokenData,
        });
      } else {
        res.json({ status: 'pending' });
      }
    } catch (err) {
      logger.error({ error: err, state }, 'Failed to get Kick OAuth status');
      throw new ApiError(500, 'Failed to get authorization status', 'OAUTH_ERROR');
    }
  }

  /**
   * POST /kick/auth/refresh
   * Refresh user access token
   */
  async refreshToken(req: Request, res: Response): Promise<void> {
    const { refresh_token } = req.body;

    if (!refresh_token) {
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
