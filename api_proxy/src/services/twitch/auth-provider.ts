/**
 * Twitch authentication provider using twurple
 */

import { RefreshingAuthProvider, exchangeCode } from '@twurple/auth';
import { ApiClient } from '@twurple/api';
import { logger } from '../logger/logger.js';
import { getCacheManager } from '../cache/cache-manager.js';
import { getConfigWithRedirectUris } from '../../config/index.js';
import type { TwitchAuthToken } from './types.js';

export class TwitchAuthProvider {
  private appAuthProvider: RefreshingAuthProvider;
  private apiClient: ApiClient;
  private clientId: string;
  private clientSecret: string;

  constructor() {
    const config = getConfigWithRedirectUris();
    this.clientId = config.twitch.clientId;
    this.clientSecret = config.twitch.clientSecret;

    // Create app-level auth provider
    // This handles automatic token refresh for app-level access
    this.appAuthProvider = new RefreshingAuthProvider({
      clientId: this.clientId,
      clientSecret: this.clientSecret,
    });

    // Create API client
    this.apiClient = new ApiClient({
      authProvider: this.appAuthProvider,
    });

    logger.info('TwitchAuthProvider initialized');
  }

  /**
   * Get the client ID
   */
  getClientId(): string {
    return this.clientId;
  }

  /**
   * Get the OAuth authorization URL for user authentication
   */
  getAuthUrl(state: string, scopes?: string[]): string {
    const config = getConfigWithRedirectUris();
    const authScopes = scopes || config.twitch.scopes;

    const params = new URLSearchParams({
      client_id: this.clientId,
      redirect_uri: config.twitch.redirectUri,
      response_type: 'code',
      scope: authScopes.join(' '),
      state,
      claims: JSON.stringify({
        id_token: {
          email_verified: null,
        },
      }),
    });

    return `https://id.twitch.tv/oauth2/authorize?${params.toString()}`;
  }

  /**
   * Exchange authorization code for access token
   */
  async exchangeCode(code: string): Promise<TwitchAuthToken> {
    const config = getConfigWithRedirectUris();

    try {
      const token = await exchangeCode(
        this.clientId,
        this.clientSecret,
        code,
        config.twitch.redirectUri,
      );

      logger.info('Twitch auth code exchanged for tokens');
      return {
        access_token: token.accessToken,
        refresh_token: token.refreshToken || '',
        expires_in: token.expiresIn || 3600,
      };
    } catch (err) {
      logger.error({ error: err }, 'Failed to exchange Twitch auth code');
      throw err;
    }
  }

  /**
   * Refresh user access token
   */
  async refreshToken(refreshToken: string): Promise<TwitchAuthToken> {
    try {
      const response = await fetch('https://id.twitch.tv/oauth2/token', {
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

      logger.info('Twitch user token refreshed');
      return {
        access_token: data.access_token,
        refresh_token: data.refresh_token || refreshToken,
        expires_in: data.expires_in || 3600,
      };
    } catch (err) {
      logger.error({ error: err }, 'Failed to refresh Twitch token');
      throw err;
    }
  }

  /**
   * Get the API client for making authenticated requests
   */
  getApiClient(): ApiClient {
    return this.apiClient;
  }

  /**
   * Get the RefreshingAuthProvider for advanced operations
   */
  getAuthProvider(): RefreshingAuthProvider {
    return this.appAuthProvider;
  }
}

// Global instance
let instance: TwitchAuthProvider | null = null;

export function initTwitchAuthProvider(): TwitchAuthProvider {
  instance = new TwitchAuthProvider();
  return instance;
}

export function getTwitchAuthProvider(): TwitchAuthProvider {
  if (!instance) {
    instance = new TwitchAuthProvider();
  }
  return instance;
}
