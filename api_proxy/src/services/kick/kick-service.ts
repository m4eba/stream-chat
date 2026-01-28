/**
 * Kick service - handles all Kick API operations
 */

import { logger } from '../logger/logger.js';
import { getCacheManager } from '../cache/cache-manager.js';
import { getMetricsService } from '../metrics/metrics-service.js';
import type { KickUser, KickChannel, KickEmote, KickStream } from './types.js';

const KICK_API_BASE = 'https://kick.com/api/v2';

export class KickService {
  private cacheManager = getCacheManager();
  private metrics = getMetricsService();

  /**
   * Get user by username/slug
   */
  async getUserBySlug(slug: string): Promise<KickUser | null> {
    try {
      this.metrics.kickApiCalls.labels('getUserBySlug', 'pending').inc();

      const response = await fetch(`${KICK_API_BASE}/users/${slug}`);

      if (response.status === 404) {
        this.metrics.kickApiCalls.labels('getUserBySlug', 'not_found').inc();
        return null;
      }

      if (!response.ok) {
        throw new Error(`Failed to fetch user: ${response.status}`);
      }

      const data = (await response.json()) as any;
      const user = this.formatUser(data.user || data);

      this.metrics.kickApiCalls.labels('getUserBySlug', 'success').inc();
      return user;
    } catch (err) {
      logger.error({ error: err, slug }, 'Failed to fetch Kick user');
      this.metrics.kickApiCalls.labels('getUserBySlug', 'error').inc();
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
      logger.debug({ slug }, 'Returning cached channel');
      this.metrics.cacheHits.labels(cacheKey).inc();
      return cached;
    }

    try {
      this.metrics.kickApiCalls.labels('getChannelBySlug', 'pending').inc();

      const response = await fetch(`${KICK_API_BASE}/channels/${slug}`);

      if (response.status === 404) {
        this.metrics.kickApiCalls.labels('getChannelBySlug', 'not_found').inc();
        return null;
      }

      if (!response.ok) {
        throw new Error(`Failed to fetch channel: ${response.status}`);
      }

      const data = (await response.json()) as any;
      const channel = this.formatChannel(data);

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
   * Get streams by channel slugs (bulk lookup)
   */
  async getStreamsByChannelSlugs(slugs: string[]): Promise<Record<string, KickStream | null>> {
    try {
      this.metrics.kickApiCalls.labels('getStreamsByChannelSlugs', 'pending').inc();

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
      return result;
    } catch (err) {
      logger.error({ error: err, count: slugs.length }, 'Failed to fetch streams');
      this.metrics.kickApiCalls.labels('getStreamsByChannelSlugs', 'error').inc();
      throw err;
    }
  }

  /**
   * Get global emotes
   */
  async getGlobalEmotes(): Promise<KickEmote[]> {
    const cacheKey = 'kick:emotes:global';
    const cached = this.cacheManager.get<KickEmote[]>(cacheKey);

    if (cached) {
      logger.debug('Returning cached global Kick emotes');
      this.metrics.cacheHits.labels(cacheKey).inc();
      return cached;
    }

    try {
      this.metrics.kickApiCalls.labels('getGlobalEmotes', 'pending').inc();

      const response = await fetch(`${KICK_API_BASE}/emotes/global`);

      if (!response.ok) {
        throw new Error(`Failed to fetch emotes: ${response.status}`);
      }

      const data = (await response.json()) as any;
      const emotes = (data.emotes || []).map((e: any) => this.formatEmote(e));

      // Cache for 1 hour
      this.cacheManager.set(cacheKey, emotes, 3600000);
      this.metrics.kickApiCalls.labels('getGlobalEmotes', 'success').inc();

      return emotes;
    } catch (err) {
      logger.error({ error: err }, 'Failed to fetch Kick global emotes');
      this.metrics.kickApiCalls.labels('getGlobalEmotes', 'error').inc();
      throw err;
    }
  }

  /**
   * Get channel emotes by channel slug
   */
  async getChannelEmotes(slug: string): Promise<KickEmote[]> {
    const cacheKey = `kick:emotes:channel:${slug}`;
    const cached = this.cacheManager.get<KickEmote[]>(cacheKey);

    if (cached) {
      logger.debug({ slug }, 'Returning cached channel Kick emotes');
      this.metrics.cacheHits.labels(cacheKey).inc();
      return cached;
    }

    try {
      this.metrics.kickApiCalls.labels('getChannelEmotes', 'pending').inc();

      const response = await fetch(`${KICK_API_BASE}/channels/${slug}/emotes`);

      if (!response.ok) {
        throw new Error(`Failed to fetch emotes: ${response.status}`);
      }

      const data = (await response.json()) as any;
      const emotes = (data.emotes || []).map((e: any) => this.formatEmote(e));

      // Cache for 1 hour
      this.cacheManager.set(cacheKey, emotes, 3600000);
      this.metrics.kickApiCalls.labels('getChannelEmotes', 'success').inc();

      return emotes;
    } catch (err) {
      logger.error({ error: err, slug }, 'Failed to fetch Kick channel emotes');
      this.metrics.kickApiCalls.labels('getChannelEmotes', 'error').inc();
      throw err;
    }
  }

  /**
   * Send chat message (requires user auth token)
   */
  async sendChatMessage(
    chatroomId: number,
    content: string,
    accessToken: string,
  ): Promise<boolean> {
    try {
      this.metrics.kickApiCalls.labels('sendChatMessage', 'pending').inc();

      const response = await fetch(`${KICK_API_BASE}/chatrooms/${chatroomId}/messages`, {
        method: 'POST',
        headers: {
          'Content-Type': 'application/json',
          Authorization: `Bearer ${accessToken}`,
        },
        body: JSON.stringify({ content }),
      });

      if (!response.ok) {
        throw new Error(`Failed to send message: ${response.status}`);
      }

      this.metrics.kickApiCalls.labels('sendChatMessage', 'success').inc();
      return true;
    } catch (err) {
      logger.error({ error: err, chatroomId }, 'Failed to send Kick chat message');
      this.metrics.kickApiCalls.labels('sendChatMessage', 'error').inc();
      throw err;
    }
  }

  /**
   * Format user data from Kick API
   */
  private formatUser(data: any): KickUser {
    return {
      id: data.id,
      username: data.username,
      email: data.email,
      email_verified_at: data.email_verified_at,
      created_at: data.created_at,
      profile_pic: data.profile_pic || '',
    };
  }

  /**
   * Format channel data from Kick API
   */
  private formatChannel(data: any): KickChannel {
    return {
      id: data.id,
      user_id: data.user_id,
      slug: data.slug,
      name: data.name || '',
      description: data.description,
      subscribe_enabled: data.subscribe_enabled || false,
      emotes_enabled: data.emotes_enabled || false,
      chatroom: {
        id: data.chatroom?.id || 0,
        chatable_type: data.chatroom?.chatable_type || 'channel',
        chatable_id: data.chatroom?.chatable_id || data.id,
        created_at: data.chatroom?.created_at || new Date().toISOString(),
      },
      user: {
        id: data.user?.id || 0,
        username: data.user?.username || '',
        profile_pic: data.user?.profile_pic || '',
      },
      livestream: data.livestream
        ? {
            id: data.livestream.id,
            session_title: data.livestream.session_title || '',
            is_live: data.livestream.is_live || false,
            viewer_count: data.livestream.viewer_count || 0,
            started_at: data.livestream.started_at || new Date().toISOString(),
            language: data.livestream.language || '',
            thumbnail_url: data.livestream.thumbnail_url,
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

  /**
   * Format emote data from Kick API
   */
  private formatEmote(data: any): KickEmote {
    return {
      id: data.id,
      name: data.name,
      liked: data.liked || false,
      source: data.source || 'kick',
      urls: {
        url_1x: data.urls?.url_1x || data.url_1x || '',
        url_2x: data.urls?.url_2x || data.url_2x || '',
        url_4x: data.urls?.url_4x || data.url_4x || '',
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
