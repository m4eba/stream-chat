/**
 * Twitch Users Controller
 */

import { Request, Response } from 'express';
import { getTwitchService } from '../../services/twitch/twitch-service.js';
import { ApiError } from '../../middleware/error-handler.js';
import { logger } from '../../services/logger/logger.js';

export default class TwitchUsersController {
  private twitchService = getTwitchService();

  /**
   * GET /twitch/users/:username
   */
  async getUserByName(req: Request, res: Response): Promise<void> {
    const username = Array.isArray(req.params.username)
      ? req.params.username[0]
      : req.params.username;

    if (!username) {
      throw new ApiError(400, 'Username is required', 'MISSING_PARAM');
    }

    try {
      const user = await this.twitchService.getUserByName(username);

      if (!user) {
        res.status(404).json({ error: 'User not found' });
        return;
      }

      res.json(user);
    } catch (err) {
      logger.error({ error: err, username }, 'Failed to get user by name');
      throw new ApiError(500, 'Failed to fetch user', 'TWITCH_API_ERROR');
    }
  }

  /**
   * GET /twitch/users/id/:userId
   */
  async getUserById(req: Request, res: Response): Promise<void> {
    const userId = Array.isArray(req.params.userId) ? req.params.userId[0] : req.params.userId;

    if (!userId) {
      throw new ApiError(400, 'User ID is required', 'MISSING_PARAM');
    }

    try {
      const user = await this.twitchService.getUserById(userId);

      if (!user) {
        res.status(404).json({ error: 'User not found' });
        return;
      }

      res.json(user);
    } catch (err) {
      logger.error({ error: err, userId }, 'Failed to get user by ID');
      throw new ApiError(500, 'Failed to fetch user', 'TWITCH_API_ERROR');
    }
  }
}
