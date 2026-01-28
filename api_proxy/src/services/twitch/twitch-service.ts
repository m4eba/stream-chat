/**
 * Twitch service - handles all Twitch API operations
 * Using direct Helix API calls (not twurple for app-level access)
 */

import { logger } from '../logger/logger.js';
import { getCacheManager } from '../cache/cache-manager.js';
import { getMetricsService } from '../metrics/metrics-service.js';
import { getConfigWithRedirectUris } from '../../config/index.js';
import type {
  BadgeMap,
  TwitchEmote,
  TwitchUser,
  TwitchStream,
} from './types.js';

export class TwitchService {
  private cacheManager = getCacheManager();
  private metrics = getMetricsService();
  private appToken: string | null = null;
  private appTokenExpires: number = 0;

  /**
   * Get app access token using client credentials
   */
  private async getAppToken(): Promise<string> {
    const now = Date.now();
    // Return cached token if still valid with 5 minute buffer
    if (this.appToken && this.appTokenExpires > now + 300000) {
      logger.debug('Using cached app token');
      return this.appToken;
    }

    logger.info('Getting new app access token from Twitch');
    const config = getConfigWithRedirectUris();

    logger.debug('Making token request to Twitch');
    const response = await fetch('https://id.twitch.tv/oauth2/token', {
      method: 'POST',
      headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
      body: new URLSearchParams({
        client_id: config.twitch.clientId,
        client_secret: config.twitch.clientSecret,
        grant_type: 'client_credentials',
      }).toString(),
    });

    logger.debug({ status: response.status }, 'Token response received');
    if (!response.ok) {
      const text = await response.text();
      logger.error({ status: response.status, text }, 'Failed to get app token');
      throw new Error(`Failed to get app token: ${response.status}`);
    }

    const data = (await response.json()) as any;
    const token = data.access_token as string;
    this.appToken = token;
    this.appTokenExpires = now + data.expires_in * 1000;
    logger.info({ expiresIn: data.expires_in }, 'Got app access token');
    return token;
  }

  /**
   * Call Twitch Helix API
   */
  private async callApi(endpoint: string, params: Record<string, any> = {}): Promise<any> {
    logger.debug({ endpoint }, 'callApi: Getting token');
    const token = await this.getAppToken();
    logger.debug({ endpoint }, 'callApi: Got token, building URL');
    const config = getConfigWithRedirectUris();
    const url = new URL(`https://api.twitch.tv/helix${endpoint}`);

    // Add query parameters
    for (const [key, value] of Object.entries(params)) {
      if (Array.isArray(value)) {
        value.forEach((v: string) => url.searchParams.append(key, v));
      } else if (value !== undefined && value !== null) {
        url.searchParams.set(key, String(value));
      }
    }

    logger.debug({ endpoint, url: url.toString() }, 'callApi: Making request');
    const response = await fetch(url.toString(), {
      headers: {
        Authorization: `Bearer ${token}`,
        'Client-ID': config.twitch.clientId,
      },
    });

    logger.debug({ endpoint, status: response.status }, 'callApi: Got response');
    if (!response.ok) {
      const text = await response.text();
      logger.error({ status: response.status, endpoint, text }, 'Twitch API error');
      if (response.status === 401) {
        this.appToken = null;
        this.appTokenExpires = 0;
      }
      throw new Error(`Twitch API error: ${response.status}`);
    }

    logger.debug({ endpoint }, 'callApi: Parsing JSON');
    const data = await response.json();
    logger.debug({ endpoint }, 'callApi: Returning data');
    return data;
  }

  /**
   * Get global badges
   */
  async getGlobalBadges(): Promise<BadgeMap> {
    const cacheKey = 'twitch:badges:global';
    logger.debug('getGlobalBadges called');
    const cached = this.cacheManager.get<BadgeMap>(cacheKey);

    if (cached) {
      logger.debug('Cache hit for global badges');
      this.metrics.cacheHits.labels(cacheKey).inc();
      return cached;
    }

    try {
      this.metrics.twitchApiCalls.labels('getGlobalBadges', 'pending').inc();
      logger.info('Fetching global badges from Twitch');
      logger.debug('About to call Twitch API');

      const data = await this.callApi('/chat/badges/global');
      logger.debug({ dataLength: data.data?.length }, 'Got API response');
      const badgeMap: BadgeMap = {};

      for (const badge of data.data || []) {
        for (const version of badge.versions || []) {
          badgeMap[`${badge.set_id}/${version.id}`] = version.image_url_1x;
        }
      }

      logger.info({ count: Object.keys(badgeMap).length }, 'Cached global badges');
      this.cacheManager.set(cacheKey, badgeMap, 3600000);
      this.metrics.twitchApiCalls.labels('getGlobalBadges', 'success').inc();
      return badgeMap;
    } catch (err) {
      logger.error({ error: err, stack: (err as Error).stack }, 'Failed to fetch global badges');
      this.metrics.twitchApiCalls.labels('getGlobalBadges', 'error').inc();
      throw err;
    }
  }

  /**
   * Get channel badges by broadcaster ID
   */
  async getChannelBadges(broadcasterId: string): Promise<BadgeMap> {
    const cacheKey = `twitch:badges:channel:${broadcasterId}`;
    const cached = this.cacheManager.get<BadgeMap>(cacheKey);

    if (cached) {
      logger.debug({ broadcasterId }, 'Returning cached channel badges');
      this.metrics.cacheHits.labels(cacheKey).inc();
      return cached;
    }

    try {
      this.metrics.twitchApiCalls.labels('getChannelBadges', 'pending').inc();

      const data = await this.callApi('/chat/badges', { broadcaster_id: broadcasterId });
      const badgeMap: BadgeMap = {};

      for (const badge of data.data || []) {
        for (const version of badge.versions || []) {
          badgeMap[`${badge.set_id}/${version.id}`] = version.image_url_1x;
        }
      }

      logger.info({ broadcasterId, count: Object.keys(badgeMap).length }, 'Cached channel badges');
      this.cacheManager.set(cacheKey, badgeMap, 3600000);
      this.metrics.twitchApiCalls.labels('getChannelBadges', 'success').inc();

      return badgeMap;
    } catch (err) {
      logger.error({ error: err, broadcasterId }, 'Failed to fetch channel badges');
      this.metrics.twitchApiCalls.labels('getChannelBadges', 'error').inc();
      throw err;
    }
  }

  /**
   * Get global emotes
   */
  async getGlobalEmotes(): Promise<TwitchEmote[]> {
    const cacheKey = 'twitch:emotes:global';
    const cached = this.cacheManager.get<TwitchEmote[]>(cacheKey);

    if (cached) {
      logger.debug('Returning cached global emotes');
      this.metrics.cacheHits.labels(cacheKey).inc();
      return cached;
    }

    try {
      this.metrics.twitchApiCalls.labels('getGlobalEmotes', 'pending').inc();

      const data = await this.callApi('/emotes/global');
      const formatted: TwitchEmote[] = [];

      for (const emote of data.data || []) {
        formatted.push({
          id: emote.id,
          name: emote.name,
          images: {
            url_1x: emote.images['url_1x'],
            url_2x: emote.images['url_2x'],
            url_4x: emote.images['url_4x'],
          },
          format: emote.format || [],
          scale: emote.scale || [],
          theme_mode: emote.theme_mode || [],
        });
      }

      logger.info({ count: formatted.length }, 'Cached global emotes');
      this.cacheManager.set(cacheKey, formatted, 3600000);
      this.metrics.twitchApiCalls.labels('getGlobalEmotes', 'success').inc();

      return formatted;
    } catch (err) {
      logger.error({ error: err }, 'Failed to fetch global emotes');
      this.metrics.twitchApiCalls.labels('getGlobalEmotes', 'error').inc();
      throw err;
    }
  }

  /**
   * Get channel emotes by broadcaster ID
   */
  async getChannelEmotes(broadcasterId: string): Promise<TwitchEmote[]> {
    const cacheKey = `twitch:emotes:channel:${broadcasterId}`;
    const cached = this.cacheManager.get<TwitchEmote[]>(cacheKey);

    if (cached) {
      logger.debug({ broadcasterId }, 'Returning cached channel emotes');
      this.metrics.cacheHits.labels(cacheKey).inc();
      return cached;
    }

    try {
      this.metrics.twitchApiCalls.labels('getChannelEmotes', 'pending').inc();

      const data = await this.callApi('/emotes', { broadcaster_id: broadcasterId });
      const formatted: TwitchEmote[] = [];

      for (const emote of data.data || []) {
        formatted.push({
          id: emote.id,
          name: emote.name,
          images: {
            url_1x: emote.images['url_1x'],
            url_2x: emote.images['url_2x'],
            url_4x: emote.images['url_4x'],
          },
          format: emote.format || [],
          scale: emote.scale || [],
          theme_mode: emote.theme_mode || [],
        });
      }

      logger.info({ broadcasterId, count: formatted.length }, 'Cached channel emotes');
      this.cacheManager.set(cacheKey, formatted, 3600000);
      this.metrics.twitchApiCalls.labels('getChannelEmotes', 'success').inc();

      return formatted;
    } catch (err) {
      logger.error({ error: err, broadcasterId }, 'Failed to fetch channel emotes');
      this.metrics.twitchApiCalls.labels('getChannelEmotes', 'error').inc();
      throw err;
    }
  }

  /**
   * Get user by username
   */
  async getUserByName(username: string): Promise<TwitchUser | null> {
    try {
      this.metrics.twitchApiCalls.labels('getUserByName', 'pending').inc();

      const data = await this.callApi('/users', { login: username });

      if (data.data && data.data.length > 0) {
        const user = data.data[0];
        const formatted: TwitchUser = {
          id: user.id,
          login: user.login,
          display_name: user.display_name,
          type: user.type || '',
          broadcaster_type: user.broadcaster_type || '',
          description: user.description || '',
          profile_image_url: user.profile_image_url || '',
          offline_image_url: user.offline_image_url || '',
          created_at: user.created_at || '',
        };
        this.metrics.twitchApiCalls.labels('getUserByName', 'success').inc();
        return formatted;
      }

      this.metrics.twitchApiCalls.labels('getUserByName', 'not_found').inc();
      return null;
    } catch (err) {
      logger.error({ error: err, username }, 'Failed to fetch user by name');
      this.metrics.twitchApiCalls.labels('getUserByName', 'error').inc();
      throw err;
    }
  }

  /**
   * Get user by ID
   */
  async getUserById(userId: string): Promise<TwitchUser | null> {
    try {
      this.metrics.twitchApiCalls.labels('getUserById', 'pending').inc();

      const data = await this.callApi('/users', { id: userId });

      if (data.data && data.data.length > 0) {
        const user = data.data[0];
        const formatted: TwitchUser = {
          id: user.id,
          login: user.login,
          display_name: user.display_name,
          type: user.type || '',
          broadcaster_type: user.broadcaster_type || '',
          description: user.description || '',
          profile_image_url: user.profile_image_url || '',
          offline_image_url: user.offline_image_url || '',
          created_at: user.created_at || '',
        };
        this.metrics.twitchApiCalls.labels('getUserById', 'success').inc();
        return formatted;
      }

      this.metrics.twitchApiCalls.labels('getUserById', 'not_found').inc();
      return null;
    } catch (err) {
      logger.error({ error: err, userId }, 'Failed to fetch user by ID');
      this.metrics.twitchApiCalls.labels('getUserById', 'error').inc();
      throw err;
    }
  }

  /**
   * Get streams by usernames (bulk lookup)
   */
  async getStreamsByUserNames(usernames: string[]): Promise<Record<string, TwitchStream | null>> {
    try {
      this.metrics.twitchApiCalls.labels('getStreamsByUserNames', 'pending').inc();

      const result: Record<string, TwitchStream | null> = {};

      // Process in batches to avoid hitting rate limits
      const batchSize = 100;
      for (let i = 0; i < usernames.length; i += batchSize) {
        const batch = usernames.slice(i, i + batchSize);
        const data = await this.callApi('/streams', { user_login: batch });

        // Create a map of login -> stream for fast lookup
        const streamMap = new Map<string, any>();
        for (const stream of data.data || []) {
          streamMap.set(stream.user_login.toLowerCase(), stream);
        }

        // Map each username to its stream data
        for (const username of batch) {
          const stream = streamMap.get(username.toLowerCase());
          if (stream) {
            result[username] = {
              id: stream.id,
              user_id: stream.user_id,
              user_login: stream.user_login,
              user_name: stream.user_name,
              game_id: stream.game_id || '',
              game_name: stream.game_name || '',
              type: stream.type || 'live',
              title: stream.title || '',
              viewer_count: stream.viewer_count || 0,
              started_at: stream.started_at || '',
              language: stream.language || '',
              thumbnail_url: stream.thumbnail_url || '',
              is_mature: stream.is_mature || false,
            };
          } else {
            result[username] = null;
          }
        }
      }

      this.metrics.twitchApiCalls.labels('getStreamsByUserNames', 'success').inc();
      return result;
    } catch (err) {
      logger.error({ error: err, count: usernames.length }, 'Failed to fetch streams');
      this.metrics.twitchApiCalls.labels('getStreamsByUserNames', 'error').inc();
      throw err;
    }
  }

  /**
   * Get stream thumbnail URL
   */
  getStreamThumbnailUrl(broadcasterId: string, width: number = 320, height: number = 180): string {
    return `https://static-cdn.jtvnw.net/previews-ttv/live_user_${broadcasterId}-${width}x${height}.jpg`;
  }

}

// Global instance
let instance: TwitchService | null = null;

export function initTwitchService(): TwitchService {
  instance = new TwitchService();
  return instance;
}

export function getTwitchService(): TwitchService {
  if (!instance) {
    instance = new TwitchService();
  }
  return instance;
}
