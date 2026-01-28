/**
 * Twitch Thumbnail Controller
 */

import { Request, Response } from 'express';
import { getTwitchService } from '../../services/twitch/twitch-service.js';
import { ApiError } from '../../middleware/error-handler.js';
import { logger } from '../../services/logger/logger.js';

export default class TwitchThumbnailController {
  private twitchService = getTwitchService();

  /**
   * GET /twitch/thumbnail/:channelName
   * Redirects to the thumbnail URL or returns the URL as JSON
   */
  async getThumbnail(req: Request, res: Response): Promise<void> {
    const channelName = Array.isArray(req.params.channelName)
      ? req.params.channelName[0]
      : req.params.channelName;

    if (!channelName) {
      throw new ApiError(400, 'Channel name is required', 'MISSING_PARAM');
    }

    try {
      // Get user to find broadcaster ID
      const user = await this.twitchService.getUserByName(channelName);

      if (!user) {
        res.status(404).json({ error: 'Channel not found' });
        return;
      }

      // Build thumbnail URL
      const width = req.query.width ? parseInt(req.query.width as string) : 320;
      const height = req.query.height ? parseInt(req.query.height as string) : 180;
      const url = this.twitchService.getStreamThumbnailUrl(user.id, width, height);

      // Check if redirect is requested
      if (req.query.redirect === 'true') {
        res.redirect(url);
      } else {
        res.json({ url, channel: channelName });
      }
    } catch (err) {
      logger.error({ error: err, channelName }, 'Failed to get thumbnail');
      throw new ApiError(500, 'Failed to fetch thumbnail', 'TWITCH_API_ERROR');
    }
  }
}
