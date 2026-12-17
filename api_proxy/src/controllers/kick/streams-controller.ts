/**
 * Kick Streams Controller
 */

import { Request, Response } from 'express';
import { getKickService } from '../../services/kick/kick-service.js';
import { ApiError } from '../../middleware/error-handler.js';
import { logger } from '../../services/logger/logger.js';

export default class KickStreamsController {
  private kickService = getKickService();

  /**
   * GET /kick/streams?slugs=slug1,slug2
   */
  async getStreams(req: Request, res: Response): Promise<void> {
    const { slugs } = req.query;

    if (!slugs || typeof slugs !== 'string') {
      throw new ApiError(400, 'slugs parameter is required (comma-separated)', 'MISSING_PARAM');
    }

    const channelSlugs = slugs.split(',').map((s) => s.trim()).filter(Boolean);

    if (channelSlugs.length === 0) {
      throw new ApiError(400, 'At least one slug is required', 'INVALID_PARAM');
    }

    try {
      const allStreams = await this.kickService.getStreamsByChannelSlugs(channelSlugs);
      // Filter out null entries (offline channels)
      const streams = Object.fromEntries(
        Object.entries(allStreams).filter(([_, stream]) => stream !== null)
      );
      res.json({ streams });
    } catch (err) {
      logger.error({ error: err, slugs }, 'Failed to get Kick streams');
      throw new ApiError(500, 'Failed to fetch streams', 'KICK_API_ERROR');
    }
  }
}
