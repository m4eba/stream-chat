/**
 * Kick service - handles all Kick API operations
 * Using Kick API v1 with OAuth 2.1 client credentials flow
 * Reference: https://docs.kick.com/
 */

import { logger } from '../logger/logger.js';
import { getCacheManager } from '../cache/cache-manager.js';
import { getMetricsService } from '../metrics/metrics-service.js';
import { getConfigWithRedirectUris } from '../../config/index.js';
import type { KickUser, KickChannel, KickStream } from './types.js';

const KICK_API_BASE = 'https://api.kick.com/public/v1';

export class KickService {
  private cacheManager = getCacheManager();
  private metrics = getMetricsService();
  private appToken: string | null = null;
  private appTokenExpires: number = 0;
  private appTokenRequest: Promise<string> | null = null;

  /**
   * Get app access token using client credentials
   */
  private async getAppToken(): Promise<string> {
    const now = Date.now();
    // Return cached token if still valid with 5 minute buffer
    if (this.appToken && this.appTokenExpires > now + 300000) {
      return this.appToken;
    }

    if (!this.appTokenRequest) {
      this.appTokenRequest = this.fetchAppToken().finally(() => { this.appTokenRequest = null; });
    }
    return this.appTokenRequest;
  }

  private async fetchAppToken(): Promise<string> {
    const now = Date.now();
    const config = getConfigWithRedirectUris();
    if (!config.kick?.clientId || !config.kick?.clientSecret) {
      throw new Error('Kick credentials not configured');
    }

    const response = await fetch('https://id.kick.com/oauth/token', {
      method: 'POST',
      signal: AbortSignal.timeout(30000),
      headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
      body: new URLSearchParams({
        client_id: config.kick.clientId,
        client_secret: config.kick.clientSecret,
        grant_type: 'client_credentials',
      }).toString(),
    });

    if (!response.ok) {
      const text = await response.text();
      logger.error({ status: response.status, text }, 'Failed to get Kick app token');
      throw new Error(`Failed to get Kick app token: ${response.status}`);
    }

    const data = (await response.json()) as any;
    if (typeof data.access_token !== 'string' || !data.access_token ||
        !Number.isFinite(data.expires_in) || data.expires_in <= 0)
      throw new Error('Invalid app access token response');
    const token = data.access_token;
    this.appToken = token;
    this.appTokenExpires = now + data.expires_in * 1000;
    logger.info({ expiresIn: data.expires_in }, 'Got Kick app access token');
    return token;
  }

  /**
   * Call Kick API with authentication
   */
  private async callApi(endpoint: string, params: Record<string, any> = {}): Promise<any> {
    const token = await this.getAppToken();
    const config = getConfigWithRedirectUris();
    const url = new URL(`${KICK_API_BASE}${endpoint}`);

    // Add query parameters
    for (const [key, value] of Object.entries(params)) {
      if (Array.isArray(value)) {
        value.forEach((v: string) => url.searchParams.append(key, v));
      } else if (value !== undefined && value !== null) {
        url.searchParams.set(key, String(value));
      }
    }

    logger.debug({ endpoint, url: url.toString() }, 'Calling Kick API');

    const response = await fetch(url.toString(), {
      signal: AbortSignal.timeout(30000),
      headers: {
        Authorization: `Bearer ${token}`,
        'Content-Type': 'application/json',
      },
    });

    if (!response.ok) {
      const text = await response.text();
      logger.error({ status: response.status, endpoint, text, url: url.toString() }, 'Kick API error');
      if (response.status === 401) {
        this.appToken = null;
        this.appTokenExpires = 0;
      }
      throw new Error(`Kick API error: ${response.status} - ${text}`);
    }

    const data = (await response.json()) as any;
    logger.debug({ endpoint, hasData: !!(data?.data) }, 'Kick API response');
    return data;
  }

  /**
   * Get user by username/slug (fetches channel data)
   */
  async getUserBySlug(slug: string): Promise<KickUser | null> {
    try {
      this.metrics.kickApiCalls.labels('getUserBySlug', 'pending').inc();

      // Kick API: GET /channels with slug parameter returns channel info
      const data = await this.callApi('/channels', { slug: slug.toLowerCase() });
      const channels = data.data || [];

      if (channels.length === 0) {
        this.metrics.kickApiCalls.labels('getUserBySlug', 'not_found').inc();
        return null;
      }

      const channelData = channels[0];
      const user = this.formatUser(channelData);

      this.metrics.kickApiCalls.labels('getUserBySlug', 'success').inc();
      return user;
    } catch (err) {
      logger.error({ error: err, slug }, 'Failed to fetch Kick user');
      this.metrics.kickApiCalls.labels('getUserBySlug', 'error').inc();
      throw err;
    }
  }

  /**
   * Get user by broadcaster ID
   */
  async getUserById(broadcasterId: string): Promise<KickUser | null> {
    try {
      this.metrics.kickApiCalls.labels('getUserById', 'pending').inc();

      // Kick API: GET /channels?broadcaster_user_id=id
      const data = await this.callApi('/channels', { broadcaster_user_id: [broadcasterId] });
      const channels = data.data || [];

      if (channels.length === 0) {
        this.metrics.kickApiCalls.labels('getUserById', 'not_found').inc();
        return null;
      }

      const user = this.formatUser(channels[0]);

      this.metrics.kickApiCalls.labels('getUserById', 'success').inc();
      return user;
    } catch (err) {
      logger.error({ error: err, broadcasterId }, 'Failed to fetch Kick user');
      this.metrics.kickApiCalls.labels('getUserById', 'error').inc();
      throw err;
    }
  }

  /**
   * Get channel by slug
   */
  async getChannelBySlug(slug: string): Promise<KickChannel | null> {
    const cacheKey = `kick:channel:${slug}`;
    const cached = this.cacheManager.get<KickChannel>(cacheKey);

    if (cached) {
      this.metrics.cacheHits.labels(cacheKey).inc();
      return cached;
    }

    try {
      this.metrics.kickApiCalls.labels('getChannelBySlug', 'pending').inc();

      // Kick API: GET /channels with slug parameter
      const data = await this.callApi('/channels', { slug: slug.toLowerCase() });
      const channels = data.data || [];

      if (channels.length === 0) {
        this.metrics.kickApiCalls.labels('getChannelBySlug', 'not_found').inc();
        return null;
      }

      const channel = this.formatChannel(channels[0]);

      // Cache for 5 minutes
      this.cacheManager.set(cacheKey, channel, 300000);
      this.metrics.kickApiCalls.labels('getChannelBySlug', 'success').inc();

      return channel;
    } catch (err) {
      logger.error({ error: err, slug }, 'Failed to fetch Kick channel');
      this.metrics.kickApiCalls.labels('getChannelBySlug', 'error').inc();
      throw err;
    }
  }

  /**
   * Get channel by broadcaster ID
   */
  async getChannelById(broadcasterId: string): Promise<KickChannel | null> {
    const cacheKey = `kick:channel:${broadcasterId}`;
    const cached = this.cacheManager.get<KickChannel>(cacheKey);

    if (cached) {
      this.metrics.cacheHits.labels(cacheKey).inc();
      return cached;
    }

    try {
      this.metrics.kickApiCalls.labels('getChannelById', 'pending').inc();

      // Kick API: GET /channels?broadcaster_user_id=id
      const data = await this.callApi('/channels', { broadcaster_user_id: [broadcasterId] });
      const channels = data.data || [];

      if (channels.length === 0) {
        this.metrics.kickApiCalls.labels('getChannelById', 'not_found').inc();
        return null;
      }

      const channel = this.formatChannel(channels[0]);

      // Cache for 5 minutes
      this.cacheManager.set(cacheKey, channel, 300000);
      this.metrics.kickApiCalls.labels('getChannelById', 'success').inc();

      return channel;
    } catch (err) {
      logger.error({ error: err, broadcasterId }, 'Failed to fetch Kick channel');
      this.metrics.kickApiCalls.labels('getChannelById', 'error').inc();
      throw err;
    }
  }

  /**
   * Get streams by channel slugs (bulk lookup)
   */
  async getStreamsByChannelSlugs(slugs: string[]): Promise<Record<string, KickStream | null>> {
    try {
      this.metrics.kickApiCalls.labels('getStreamsByChannelSlugs', 'pending').inc();

      // Response keys preserve the caller's spelling, so the cache key must too.
      const cacheKey = `kick:streams:${[...slugs].sort().join(',')}`;
      const cached = this.cacheManager.get<Record<string, KickStream | null>>(cacheKey);
      if (cached) {
        this.metrics.kickApiCalls.labels('getStreamsByChannelSlugs', 'cache_hit').inc();
        return cached;
      }

      const result: Record<string, KickStream | null> = {};

      // Kick doesn't have a bulk API, so fetch individually
      for (const slug of slugs) {
        try {
          const channel = await this.getChannelBySlug(slug);
          if (channel && channel.livestream) {
            result[slug] = this.formatStream(channel);
          } else {
            result[slug] = null;
          }
        } catch (err) {
          logger.debug({ error: err, slug }, 'Failed to fetch stream for channel');
          result[slug] = null;
        }
      }

      this.metrics.kickApiCalls.labels('getStreamsByChannelSlugs', 'success').inc();
      // Cache for 30 seconds since streams change frequently
      this.cacheManager.set(cacheKey, result, 30000);
      return result;
    } catch (err) {
      logger.error({ error: err, count: slugs.length }, 'Failed to fetch streams');
      this.metrics.kickApiCalls.labels('getStreamsByChannelSlugs', 'error').inc();
      throw err;
    }
  }

  /**
   * Get streams by broadcaster IDs (bulk lookup)
   */
  async getStreamsByBroadcasterIds(broadcasterIds: string[]): Promise<Record<string, KickStream | null>> {
    try {
      this.metrics.kickApiCalls.labels('getStreamsByBroadcasterIds', 'pending').inc();

      const cacheKey = `kick:streams:id:${[...broadcasterIds].sort().join(',')}`;
      const cached = this.cacheManager.get<Record<string, KickStream | null>>(cacheKey);
      if (cached) {
        this.metrics.kickApiCalls.labels('getStreamsByBroadcasterIds', 'cache_hit').inc();
        return cached;
      }

      const result: Record<string, KickStream | null> = {};

      // Kick doesn't have a bulk API, so fetch individually
      for (const broadcasterId of broadcasterIds) {
        try {
          const channel = await this.getChannelById(broadcasterId);
          if (channel && channel.livestream) {
            result[broadcasterId] = this.formatStream(channel);
          } else {
            result[broadcasterId] = null;
          }
        } catch (err) {
          logger.debug({ error: err, broadcasterId }, 'Failed to fetch stream for channel');
          result[broadcasterId] = null;
        }
      }

      this.metrics.kickApiCalls.labels('getStreamsByBroadcasterIds', 'success').inc();
      // Cache for 30 seconds since streams change frequently
      this.cacheManager.set(cacheKey, result, 30000);
      return result;
    } catch (err) {
      logger.error({ error: err, count: broadcasterIds.length }, 'Failed to fetch streams');
      this.metrics.kickApiCalls.labels('getStreamsByBroadcasterIds', 'error').inc();
      throw err;
    }
  }

  /**
   * Format user data from Kick API channel response
   */
  private formatUser(data: any): KickUser {
    return {
      id: data.broadcaster_user_id,
      username: data.slug,
      email: '',
      email_verified_at: '',
      created_at: new Date().toISOString(),
      profile_pic: '',
    };
  }

  /**
   * Format channel data from Kick API
   */
  private formatChannel(data: any): KickChannel {
    return {
      id: data.broadcaster_user_id || 0,
      user_id: data.broadcaster_user_id || 0,
      slug: data.slug || '',
      name: data.channel_description || '',
      description: data.channel_description,
      subscribe_enabled: data.subscribe_enabled || false,
      chatroom: {
        id: data.chatroom?.id || 0,
        chatable_type: data.chatroom?.chatable_type || 'channel',
        chatable_id: data.chatroom?.chatable_id || data.broadcaster_user_id || 0,
        created_at: data.chatroom?.created_at || new Date().toISOString(),
      },
      user: {
        id: data.broadcaster_user_id || 0,
        username: data.slug || '',
        profile_pic: data.banner_picture || '',
      },
      livestream: data.stream && data.stream.is_live
        ? {
            id: data.stream.id || 0,
            session_title: data.stream_title || data.stream.stream_title || '',
            category: data.category?.name || '',
            is_live: data.stream.is_live || false,
            viewer_count: data.stream.viewer_count || 0,
            started_at: data.stream.start_time || new Date().toISOString(),
            language: data.stream.language || '',
            thumbnail_url: data.stream.thumbnail,
          }
        : null,
    };
  }

  /**
   * Format stream data from channel
   */
  private formatStream(channel: KickChannel): KickStream {
    return {
      id: channel.livestream?.id || 0,
      slug: channel.slug,
      title: channel.livestream?.session_title || '',
      game_name: channel.livestream?.category || '',
      language: channel.livestream?.language || '',
      thumbnail_url: channel.livestream?.thumbnail_url || '',
      viewer_count: channel.livestream?.viewer_count || 0,
      is_live: channel.livestream?.is_live || false,
      created_at: channel.livestream?.started_at || new Date().toISOString(),
      user: {
        id: channel.user.id,
        username: channel.user.username,
        profile_pic: channel.user.profile_pic,
      },
    };
  }

}

// Global instance
let instance: KickService | null = null;

export function initKickService(): KickService {
  instance = new KickService();
  return instance;
}

export function getKickService(): KickService {
  if (!instance) {
    instance = new KickService();
  }
  return instance;
}
