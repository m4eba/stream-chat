/**
 * Kick Users Controller
 */

import { Request, Response } from 'express';
import { getKickService } from '../../services/kick/kick-service.js';
import { ApiError } from '../../middleware/error-handler.js';
import { logger } from '../../services/logger/logger.js';

export default class KickUsersController {
  private kickService = getKickService();

  /**
   * GET /kick/users/:username
   */
  async getUserByUsername(req: Request, res: Response): Promise<void> {
    const username = Array.isArray(req.params.username)
      ? req.params.username[0]
      : req.params.username;

    if (!username) {
      throw new ApiError(400, 'Username is required', 'MISSING_PARAM');
    }

    try {
      const user = await this.kickService.getUserBySlug(username);

      if (!user) {
        res.status(404).json({ error: 'User not found' });
        return;
      }

      res.json(user);
    } catch (err) {
      logger.error({ error: err, username }, 'Failed to get Kick user');
      throw new ApiError(500, 'Failed to fetch user', 'KICK_API_ERROR');
    }
  }
}
