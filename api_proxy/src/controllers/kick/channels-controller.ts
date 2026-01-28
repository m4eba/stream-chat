/**
 * Kick Channels Controller
 */

import { Request, Response } from 'express';
import { getKickService } from '../../services/kick/kick-service.js';
import { ApiError } from '../../middleware/error-handler.js';
import { logger } from '../../services/logger/logger.js';

export default class KickChannelsController {
  private kickService = getKickService();

  /**
   * GET /kick/channels/:slug
   */
  async getChannelBySlug(req: Request, res: Response): Promise<void> {
    const slug = Array.isArray(req.params.slug) ? req.params.slug[0] : req.params.slug;

    if (!slug) {
      throw new ApiError(400, 'Channel slug is required', 'MISSING_PARAM');
    }

    try {
      const channel = await this.kickService.getChannelBySlug(slug);

      if (!channel) {
        res.status(404).json({ error: 'Channel not found' });
        return;
      }

      res.json(channel);
    } catch (err) {
      logger.error({ error: err, slug }, 'Failed to get Kick channel');
      throw new ApiError(500, 'Failed to fetch channel', 'KICK_API_ERROR');
    }
  }
}
