/**
 * Kick Chat Controller
 */

import { Request, Response } from 'express';
import { getKickService } from '../../services/kick/kick-service.js';
import { ApiError } from '../../middleware/error-handler.js';
import { logger } from '../../services/logger/logger.js';

export default class KickChatController {
  private kickService = getKickService();

  /**
   * POST /kick/chat/message
   * Send a message to Kick chat
   *
   * Body: {
   *   chatroom_id: number,
   *   content: string,
   *   access_token: string
   * }
   */
  async sendMessage(req: Request, res: Response): Promise<void> {
    const { chatroom_id, content, access_token } = req.body;

    if (!chatroom_id || !content || !access_token) {
      throw new ApiError(400, 'chatroom_id, content, and access_token are required', 'MISSING_PARAM');
    }

    if (typeof content !== 'string' || content.length === 0) {
      throw new ApiError(400, 'Message content cannot be empty', 'INVALID_PARAM');
    }

    if (content.length > 500) {
      throw new ApiError(400, 'Message content is too long (max 500 characters)', 'INVALID_PARAM');
    }

    try {
      const success = await this.kickService.sendChatMessage(chatroom_id, content, access_token);

      if (success) {
        logger.info({ chatroom_id }, 'Kick chat message sent');
        res.json({ success: true, message: 'Message sent' });
      } else {
        throw new Error('Failed to send message');
      }
    } catch (err) {
      logger.error({ error: err, chatroom_id }, 'Failed to send Kick chat message');
      throw new ApiError(500, 'Failed to send message', 'KICK_API_ERROR');
    }
  }
}
