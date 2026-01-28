/**
 * Twitch Emotes Controller
 */

import { Request, Response } from 'express';
import { getTwitchService } from '../../services/twitch/twitch-service.js';
import { ApiError } from '../../middleware/error-handler.js';
import { logger } from '../../services/logger/logger.js';

export default class TwitchEmotesController {
  private twitchService = getTwitchService();

  /**
   * GET /twitch/emotes/global
   */
  async getGlobalEmotes(req: Request, res: Response): Promise<void> {
    try {
      const emotes = await this.twitchService.getGlobalEmotes();
      res.json(emotes);
    } catch (err) {
      logger.error({ error: err }, 'Failed to get global emotes');
      throw new ApiError(500, 'Failed to fetch global emotes', 'TWITCH_API_ERROR');
    }
  }

  /**
   * GET /twitch/emotes/channel/:broadcasterId
   */
  async getChannelEmotes(req: Request, res: Response): Promise<void> {
    const broadcasterId = Array.isArray(req.params.broadcasterId)
      ? req.params.broadcasterId[0]
      : req.params.broadcasterId;

    if (!broadcasterId) {
      throw new ApiError(400, 'Broadcaster ID is required', 'MISSING_PARAM');
    }

    try {
      const emotes = await this.twitchService.getChannelEmotes(broadcasterId);
      res.json(emotes);
    } catch (err) {
      logger.error({ error: err, broadcasterId }, 'Failed to get channel emotes');
      throw new ApiError(500, 'Failed to fetch channel emotes', 'TWITCH_API_ERROR');
    }
  }
}
