/**
 * Kick Emotes Controller
 */

import { Request, Response } from 'express';
import { getKickService } from '../../services/kick/kick-service.js';
import { ApiError } from '../../middleware/error-handler.js';
import { logger } from '../../services/logger/logger.js';

export default class KickEmotesController {
  private kickService = getKickService();

  /**
   * GET /kick/emotes/global
   */
  async getGlobalEmotes(req: Request, res: Response): Promise<void> {
    try {
      const emotes = await this.kickService.getGlobalEmotes();
      res.json(emotes);
    } catch (err) {
      logger.error({ error: err }, 'Failed to get Kick global emotes');
      throw new ApiError(500, 'Failed to fetch global emotes', 'KICK_API_ERROR');
    }
  }

  /**
   * GET /kick/emotes/channel/:slug
   */
  async getChannelEmotes(req: Request, res: Response): Promise<void> {
    const slug = Array.isArray(req.params.slug) ? req.params.slug[0] : req.params.slug;

    if (!slug) {
      throw new ApiError(400, 'Channel slug is required', 'MISSING_PARAM');
    }

    try {
      const emotes = await this.kickService.getChannelEmotes(slug);
      res.json(emotes);
    } catch (err) {
      logger.error({ error: err, slug }, 'Failed to get Kick channel emotes');
      throw new ApiError(500, 'Failed to fetch channel emotes', 'KICK_API_ERROR');
    }
  }
}
