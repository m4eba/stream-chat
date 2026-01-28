/**
 * Twitch Badges Controller
 */

import { Request, Response } from 'express';
import { getTwitchService } from '../../services/twitch/twitch-service.js';
import { ApiError, asyncHandler } from '../../middleware/error-handler.js';
import { logger } from '../../services/logger/logger.js';

export default class TwitchBadgesController {
  private twitchService = getTwitchService();

  /**
   * GET /twitch/badges/global
   * Get global Twitch badges
   */
  async getGlobalBadges(req: Request, res: Response): Promise<void> {
    try {
      const badges = await this.twitchService.getGlobalBadges();
      res.json(badges);
    } catch (err) {
      logger.error({ error: err }, 'Failed to get global badges');
      throw new ApiError(500, 'Failed to fetch global badges', 'TWITCH_API_ERROR');
    }
  }

  /**
   * GET /twitch/badges/channel/:channelName
   * Get channel badges by channel name (requires username->ID lookup)
   */
  async getChannelBadgesByName(req: Request, res: Response): Promise<void> {
    const channelName = Array.isArray(req.params.channelName)
      ? req.params.channelName[0]
      : req.params.channelName;

    if (!channelName) {
      throw new ApiError(400, 'Channel name is required', 'MISSING_PARAM');
    }

    try {
      // First, get the user ID from the username
      const user = await this.twitchService.getUserByName(channelName);

      if (!user) {
        res.status(404).json({ error: 'Channel not found' });
        return;
      }

      // Then get the badges for this channel
      const badges = await this.twitchService.getChannelBadges(user.id);
      res.json(badges);
    } catch (err) {
      logger.error({ error: err, channelName }, 'Failed to get channel badges by name');
      throw new ApiError(500, 'Failed to fetch channel badges', 'TWITCH_API_ERROR');
    }
  }

  /**
   * GET /twitch/badges/channel/id/:broadcasterId
   * Get channel badges by broadcaster ID (direct, no lookup needed)
   */
  async getChannelBadgesById(req: Request, res: Response): Promise<void> {
    const broadcasterId = Array.isArray(req.params.broadcasterId)
      ? req.params.broadcasterId[0]
      : req.params.broadcasterId;

    if (!broadcasterId) {
      throw new ApiError(400, 'Broadcaster ID is required', 'MISSING_PARAM');
    }

    try {
      const badges = await this.twitchService.getChannelBadges(broadcasterId);
      res.json(badges);
    } catch (err) {
      logger.error({ error: err, broadcasterId }, 'Failed to get channel badges by ID');
      throw new ApiError(500, 'Failed to fetch channel badges', 'TWITCH_API_ERROR');
    }
  }
}
