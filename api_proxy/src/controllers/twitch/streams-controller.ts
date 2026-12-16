/**
 * Twitch Streams Controller
 */

import { Request, Response } from 'express';
import { getTwitchService } from '../../services/twitch/twitch-service.js';
import { ApiError } from '../../middleware/error-handler.js';
import { logger } from '../../services/logger/logger.js';

export default class TwitchStreamsController {
  private twitchService = getTwitchService();

  /**
   * GET /twitch/streams?logins=login1,login2
   */
  async getStreams(req: Request, res: Response): Promise<void> {
    const { logins } = req.query;

    if (!logins || typeof logins !== 'string') {
      throw new ApiError(400, 'logins parameter is required (comma-separated)', 'MISSING_PARAM');
    }

    const usernames = logins.split(',').map((u) => u.trim()).filter(Boolean);

    if (usernames.length === 0) {
      throw new ApiError(400, 'At least one login is required', 'INVALID_PARAM');
    }

    try {
      const allStreams = await this.twitchService.getStreamsByUserNames(usernames);
      // Filter out null entries (offline users)
      const streams = Object.fromEntries(
        Object.entries(allStreams).filter(([_, stream]) => stream !== null)
      );
      res.json({ streams });
    } catch (err) {
      logger.error({ error: err, logins }, 'Failed to get streams');
      throw new ApiError(500, 'Failed to fetch streams', 'TWITCH_API_ERROR');
    }
  }
}
