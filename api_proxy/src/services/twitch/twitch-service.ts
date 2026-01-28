/**
 * Twitch service - handles all Twitch API operations
 */

import { logger } from '../logger/logger.js';
import { getCacheManager } from '../cache/cache-manager.js';
import { getTwitchAuthProvider } from './auth-provider.js';
import { getMetricsService } from '../metrics/metrics-service.js';
import type {
  BadgeMap,
  TwitchEmote,
  TwitchUser,
  TwitchStream,
} from './types.js';

export class TwitchService {
  private authProvider = getTwitchAuthProvider();
  private apiClient = this.authProvider.getApiClient();
  private cacheManager = getCacheManager();
  private metrics = getMetricsService();

  /**
   * Get global badges
   */
  async getGlobalBadges(): Promise<BadgeMap> {
    const cacheKey = 'twitch:badges:global';
    const cached = this.cacheManager.get<BadgeMap>(cacheKey);

    if (cached) {
      logger.debug('Returning cached global badges');
      this.metrics.cacheHits.labels(cacheKey).inc();
      return cached;
    }

    try {
      this.metrics.twitchApiCalls.labels('getGlobalBadges', 'pending').inc();

      const badges = await this.apiClient.chat.getGlobalBadges();
      const badgeMap = this.formatBadges(badges);

      // Cache for 1 hour
      this.cacheManager.set(cacheKey, badgeMap, 3600000);
      this.metrics.twitchApiCalls.labels('getGlobalBadges', 'success').inc();

      return badgeMap;
    } catch (err) {
      logger.error({ error: err }, 'Failed to fetch global badges');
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

      const badges = await this.apiClient.chat.getChannelBadges(broadcasterId);
      const badgeMap = this.formatBadges(badges);

      // Cache for 1 hour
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

      const emotes = await this.apiClient.chat.getGlobalEmotes();
      const formatted = emotes.map((e) => this.formatEmote(e));

      // Cache for 1 hour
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

      const emotes = await this.apiClient.chat.getChannelEmotes(broadcasterId);
      const formatted = emotes.map((e) => this.formatEmote(e));

      // Cache for 1 hour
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

      const user = await this.apiClient.users.getUserByName(username);

      if (user) {
        const formatted = this.formatUser(user);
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

      const user = await this.apiClient.users.getUserById(userId);

      if (user) {
        const formatted = this.formatUser(user);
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
        const streams = await this.apiClient.streams.getStreamsByUserNames(batch);

        for (const username of batch) {
          const stream = streams.find((s) => s.userName.toLowerCase() === username.toLowerCase());
          result[username] = stream ? this.formatStream(stream) : null;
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

  /**
   * Format badge data from twurple
   */
  private formatBadges(badges: any): BadgeMap {
    const result: BadgeMap = {};

    if (badges) {
      for (const [badgeId, badgeSet] of Object.entries(badges)) {
        if (badgeSet && typeof badgeSet === 'object') {
          const set = badgeSet as any;
          // Use the latest version if available
          const versions = Object.keys(set).filter((k) => k !== 'versions');
          if (versions.length > 0) {
            const latestVersion = set[versions[versions.length - 1]];
            if (latestVersion && latestVersion.image_url_1x) {
              result[`${badgeId}/${versions[versions.length - 1]}`] = latestVersion.image_url_1x;
            }
          }
        }
      }
    }

    return result;
  }

  /**
   * Format emote data from twurple
   */
  private formatEmote(emote: any): TwitchEmote {
    return {
      id: emote.id,
      name: emote.name,
      images: {
        url_1x: emote.getImageUrl('1.0', 'dark'),
        url_2x: emote.getImageUrl('2.0', 'dark'),
        url_4x: emote.getImageUrl('3.0', 'dark'),
      },
      format: emote.format || [],
      scale: emote.scale || [],
      theme_mode: emote.themeMode || [],
    };
  }

  /**
   * Format user data from twurple
   */
  private formatUser(user: any): TwitchUser {
    return {
      id: user.id,
      login: user.name,
      display_name: user.displayName,
      type: user.type || '',
      broadcaster_type: user.broadcasterType || '',
      description: user.description || '',
      profile_image_url: user.profilePictureUrl || '',
      offline_image_url: user.offlineImageUrl || '',
      created_at: user.createdAt?.toISOString() || '',
    };
  }

  /**
   * Format stream data from twurple
   */
  private formatStream(stream: any): TwitchStream {
    return {
      id: stream.id,
      user_id: stream.userId,
      user_login: stream.userName,
      user_name: stream.displayName || stream.userName,
      game_id: stream.gameId || '',
      game_name: stream.gameName || '',
      type: stream.isLive ? 'live' : 'offline',
      title: stream.title || '',
      viewer_count: stream.viewers || 0,
      started_at: stream.startDate?.toISOString() || '',
      language: stream.language || '',
      thumbnail_url: stream.thumbnailUrl || '',
      is_mature: stream.isMature || false,
    };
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
