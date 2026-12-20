/**
 * Twitch Videos Controller
 */

import { Request, Response } from 'express';
import { getTwitchService } from '../../services/twitch/twitch-service.js';
import { ApiError } from '../../middleware/error-handler.js';
import { logger } from '../../services/logger/logger.js';

export default class TwitchVideosController {
  private twitchService = getTwitchService();

  /**
   * GET /twitch/videos?user_id=123&after=cursor
   */
  async getVideos(req: Request, res: Response): Promise<void> {
    const { user_id: userId, after } = req.query;

    if (typeof userId !== 'string' || !/^\d+$/.test(userId)) {
      throw new ApiError(400, 'user_id parameter is required (a number)', 'MISSING_PARAM');
    }
    if (after !== undefined && typeof after !== 'string') {
      throw new ApiError(400, 'after must be a cursor', 'INVALID_PARAM');
    }

    try {
      res.json(await this.twitchService.getPastBroadcasts(userId, after));
    } catch (err) {
      logger.error({ error: err, userId }, 'Failed to get videos');
      throw new ApiError(500, 'Failed to fetch videos', 'TWITCH_API_ERROR');
    }
  }
}
