/** Build the HTTP app without opening a listening socket or process handlers. */
import express, { type Express, type Request, type Response } from 'express';
import cors from 'cors';
import type { Config } from './config/index.js';
import type { ICacheManager } from './services/cache/types.js';
import { logger } from './services/logger/logger.js';
import { getMetricsService } from './services/metrics/metrics-service.js';
import { requestLoggerMiddleware } from './middleware/request-logger.js';
import { errorHandlerMiddleware } from './middleware/error-handler.js';
import { globalRateLimiter, oauthRateLimiter, apiRateLimiter } from './middleware/rate-limiter.js';
import { metricsMiddleware } from './middleware/metrics.js';
import { redeemLoginCode } from './services/oauth-handoff.js';

export async function createApp(config: Config, cacheManager: ICacheManager): Promise<Express> {
  // Create Express app
  const app = express();
  app.set('trust proxy', config.trustedProxies);

  // Middleware
  app.use(cors());
  app.use(express.json());
  app.use(metricsMiddleware);
  app.use(requestLoggerMiddleware);
  app.use(globalRateLimiter);

  // Health endpoint
  app.get('/health', (req: Request, res: Response) => {
    const cacheStats = cacheManager.getStats();
    const uptime = Math.floor(process.uptime());

    res.json({
      status: 'ok',
      timestamp: new Date().toISOString(),
      uptime,
      cache: {
        hits: cacheStats.hits,
        misses: cacheStats.misses,
        entries: cacheStats.entries,
      },
      twitch: { configured: !!config.twitch },
      kick: { configured: !!config.kick },
    });
  });

  // Metrics endpoint
  app.get('/metrics', async (req: Request, res: Response) => {
    try {
      const metricsService = getMetricsService();
      const metrics = await metricsService.getMetrics();
      res.set('Content-Type', metricsService.getContentType());
      res.send(metrics);
    } catch (err) {
      logger.error({ error: err }, 'Failed to generate metrics');
      res.status(500).json({ error: 'Failed to generate metrics' });
    }
  });

  // ========== TWITCH ROUTES ==========

  // Twitch Auth
  const TwitchAuthController = (await import('./controllers/twitch/auth-controller.js')).default;
  const twitchAuthController = new TwitchAuthController();

  app.post('/twitch/auth/url', oauthRateLimiter, async (req: Request, res: Response, next) => {
    try {
      return await twitchAuthController.getAuthUrl(req, res);
    } catch (err) {
      next(err);
    }
  });

  app.get('/twitch/callback', async (req: Request, res: Response, next) => {
    try {
      return await twitchAuthController.handleCallback(req, res);
    } catch (err) {
      next(err);
    }
  });

  app.post('/twitch/auth/token', async (req: Request, res: Response, next) => {
    try {
      return redeemLoginCode('twitch', req, res);
    } catch (err) {
      next(err);
    }
  });

  app.post('/twitch/auth/refresh', async (req: Request, res: Response, next) => {
    try {
      return await twitchAuthController.refreshToken(req, res);
    } catch (err) {
      next(err);
    }
  });

  // Twitch Badges
  const TwitchBadgesController = (await import('./controllers/twitch/badges-controller.js'))
    .default;
  const badgesController = new TwitchBadgesController();

  app.get('/twitch/badges/global', apiRateLimiter, async (req: Request, res: Response, next) => {
    try {
      return await badgesController.getGlobalBadges(req, res);
    } catch (err) {
      next(err);
    }
  });

  app.get(
    '/twitch/badges/channel/:channelName',
    apiRateLimiter,
    async (req: Request, res: Response, next) => {
      try {
        return await badgesController.getChannelBadgesByName(req, res);
      } catch (err) {
        next(err);
      }
    }
  );

  app.get(
    '/twitch/badges/channel/id/:broadcasterId',
    apiRateLimiter,
    async (req: Request, res: Response, next) => {
      try {
        return await badgesController.getChannelBadgesById(req, res);
      } catch (err) {
        next(err);
      }
    }
  );

  // Twitch Emotes
  const TwitchEmotesController = (await import('./controllers/twitch/emotes-controller.js'))
    .default;
  const emotesController = new TwitchEmotesController();

  app.get('/twitch/emotes/global', apiRateLimiter, async (req: Request, res: Response, next) => {
    try {
      return await emotesController.getGlobalEmotes(req, res);
    } catch (err) {
      next(err);
    }
  });

  app.get(
    '/twitch/emotes/channel/:broadcasterId',
    apiRateLimiter,
    async (req: Request, res: Response, next) => {
      try {
        return await emotesController.getChannelEmotes(req, res);
      } catch (err) {
        next(err);
      }
    }
  );

  app.get('/twitch/emotes/user/:userId', apiRateLimiter, async (req: Request, res: Response, next) => {
    try {
      return await emotesController.getUserEmotes(req, res);
    } catch (err) {
      next(err);
    }
  });

  // Twitch Users
  const TwitchUsersController = (await import('./controllers/twitch/users-controller.js')).default;
  const usersController = new TwitchUsersController();

  app.get('/twitch/users/:username', apiRateLimiter, async (req: Request, res: Response, next) => {
    try {
      return await usersController.getUserByName(req, res);
    } catch (err) {
      next(err);
    }
  });

  app.get('/twitch/users/id/:userId', apiRateLimiter, async (req: Request, res: Response, next) => {
    try {
      return await usersController.getUserById(req, res);
    } catch (err) {
      next(err);
    }
  });

  // Twitch Streams
  const TwitchStreamsController = (await import('./controllers/twitch/streams-controller.js'))
    .default;
  const streamsController = new TwitchStreamsController();

  app.get('/twitch/streams', apiRateLimiter, async (req: Request, res: Response, next) => {
    try {
      return await streamsController.getStreams(req, res);
    } catch (err) {
      next(err);
    }
  });

  // Twitch Videos
  const TwitchVideosController = (await import('./controllers/twitch/videos-controller.js')).default;
  const videosController = new TwitchVideosController();

  app.get('/twitch/videos', apiRateLimiter, async (req: Request, res: Response, next) => {
    try {
      return await videosController.getVideos(req, res);
    } catch (err) {
      next(err);
    }
  });

  // Twitch Thumbnails
  const TwitchThumbnailController = (await import('./controllers/twitch/thumbnail-controller.js'))
    .default;
  const thumbnailController = new TwitchThumbnailController();

  app.get(
    '/twitch/thumbnail/:channelName',
    apiRateLimiter,
    async (req: Request, res: Response, next) => {
      try {
        return await thumbnailController.getThumbnail(req, res);
      } catch (err) {
        next(err);
      }
    }
  );

  // ========== KICK ROUTES ==========

  if (config.kick) {
    // Kick Auth
    const KickAuthController = (await import('./controllers/kick/auth-controller.js')).default;
    const kickAuthController = new KickAuthController();

    app.post('/kick/auth/url', oauthRateLimiter, async (req: Request, res: Response, next) => {
      try {
        return await kickAuthController.getAuthUrl(req, res);
      } catch (err) {
        next(err);
      }
    });

    app.get('/kick/callback', async (req: Request, res: Response, next) => {
      try {
        return await kickAuthController.handleCallback(req, res);
      } catch (err) {
        next(err);
      }
    });

    app.post('/kick/auth/token', async (req: Request, res: Response, next) => {
      try {
        return redeemLoginCode('kick', req, res);
      } catch (err) {
        next(err);
      }
    });

    app.post('/kick/auth/refresh', async (req: Request, res: Response, next) => {
      try {
        return await kickAuthController.refreshToken(req, res);
      } catch (err) {
        next(err);
      }
    });

    // Kick Users
    const KickUsersController = (await import('./controllers/kick/users-controller.js')).default;
    const kickUsersController = new KickUsersController();

    app.get('/kick/users/:username', apiRateLimiter, async (req: Request, res: Response, next) => {
      try {
        return await kickUsersController.getUserByUsername(req, res);
      } catch (err) {
        next(err);
      }
    });

    // Kick Channels
    const KickChannelsController = (await import('./controllers/kick/channels-controller.js'))
      .default;
    const kickChannelsController = new KickChannelsController();

    app.get('/kick/channels/:slug', apiRateLimiter, async (req: Request, res: Response, next) => {
      try {
        return await kickChannelsController.getChannelBySlug(req, res);
      } catch (err) {
        next(err);
      }
    });

    // Kick Streams
    const KickStreamsController = (await import('./controllers/kick/streams-controller.js'))
      .default;
    const kickStreamsController = new KickStreamsController();

    app.get('/kick/streams', apiRateLimiter, async (req: Request, res: Response, next) => {
      try {
        return await kickStreamsController.getStreams(req, res);
      } catch (err) {
        next(err);
      }
    });
  }

  // 404 handler
  app.use((req: Request, res: Response) => {
    res.status(404).json({ error: 'Not found', path: req.path });
  });

  // Error handler (must be last)
  app.use(errorHandlerMiddleware);

  return app;
}
