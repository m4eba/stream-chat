/**
 * Kick authentication service with OAuth 2.1 + PKCE
 */

import crypto from 'crypto';
import { logger } from '../logger/logger.js';
import { getConfigWithRedirectUris } from '../../config/index.js';
import type { KickAuthToken } from './types.js';

export class KickAuthService {
  private clientId: string;
  private clientSecret: string;
  private redirectUri: string;

  constructor() {
    const config = getConfigWithRedirectUris();

    if (!config.kick) {
      throw new Error('Kick is not configured');
    }

    this.clientId = config.kick.clientId || '';
    this.clientSecret = config.kick.clientSecret || '';
    this.redirectUri = config.kick.redirectUri;

    if (!this.clientId || !this.clientSecret) {
      throw new Error('Kick client ID and secret are required');
    }

    logger.info('KickAuthService initialized');
  }

  /**
   * Generate PKCE code verifier
   */
  generateCodeVerifier(): string {
    return crypto.randomBytes(32).toString('base64url');
  }

  /**
   * Generate PKCE code challenge from verifier
   */
  generateCodeChallenge(verifier: string): string {
    return crypto.createHash('sha256').update(verifier).digest('base64url');
  }

  /**
   * Get the OAuth authorization URL for Kick
   */
  getAuthUrl(state: string, codeChallenge: string, scopes?: string[]): string {
    const authScopes = scopes || ['user:read', 'channel:read', 'chat:write'];

    const params = new URLSearchParams({
      client_id: this.clientId,
      redirect_uri: this.redirectUri,
      response_type: 'code',
      scope: authScopes.join(' '),
      state,
      code_challenge: codeChallenge,
      code_challenge_method: 'S256',
    });

    return `https://id.kick.com/oauth/authorize?${params.toString()}`;
  }

  /**
   * Exchange authorization code for access token
   */
  async exchangeCode(code: string, codeVerifier: string): Promise<KickAuthToken> {
    try {
      const response = await fetch('https://id.kick.com/oauth/token', {
        method: 'POST',
        headers: {
          'Content-Type': 'application/x-www-form-urlencoded',
        },
        body: new URLSearchParams({
          client_id: this.clientId,
          client_secret: this.clientSecret,
          grant_type: 'authorization_code',
          code,
          redirect_uri: this.redirectUri,
          code_verifier: codeVerifier,
        }).toString(),
      });

      if (!response.ok) {
        const errorData = (await response.json()) as any;
        throw new Error(`Token exchange failed: ${errorData.error}`);
      }

      const data = (await response.json()) as any;

      logger.info('Kick auth code exchanged for tokens');
      return {
        access_token: data.access_token,
        refresh_token: data.refresh_token,
        expires_in: data.expires_in || 3600,
      };
    } catch (err) {
      logger.error({ error: err }, 'Failed to exchange Kick auth code');
      throw err;
    }
  }

  /**
   * Refresh access token
   */
  async refreshToken(refreshToken: string): Promise<KickAuthToken> {
    try {
      const response = await fetch('https://id.kick.com/oauth/token', {
        method: 'POST',
        headers: {
          'Content-Type': 'application/x-www-form-urlencoded',
        },
        body: new URLSearchParams({
          client_id: this.clientId,
          client_secret: this.clientSecret,
          grant_type: 'refresh_token',
          refresh_token: refreshToken,
        }).toString(),
      });

      if (!response.ok) {
        const errorData = (await response.json()) as any;
        throw new Error(`Token refresh failed: ${errorData.error}`);
      }

      const data = (await response.json()) as any;

      logger.info('Kick user token refreshed');
      return {
        access_token: data.access_token,
        refresh_token: data.refresh_token || refreshToken,
        expires_in: data.expires_in || 3600,
      };
    } catch (err) {
      logger.error({ error: err }, 'Failed to refresh Kick token');
      throw err;
    }
  }
}

// Global instance
let instance: KickAuthService | null = null;

export function initKickAuthService(): KickAuthService {
  try {
    instance = new KickAuthService();
    return instance;
  } catch (err) {
    logger.warn({ error: err }, 'Kick auth service not available (not configured)');
    throw err;
  }
}

export function getKickAuthService(): KickAuthService {
  if (!instance) {
    instance = new KickAuthService();
  }
  return instance;
}
