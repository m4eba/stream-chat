/**
 * API Proxy Main Server
 * TypeScript rewrite with modern architecture and twurple integration
 */

import express, { Express, Request, Response } from 'express';
import cors from 'cors';
import { logger } from './services/logger/logger.js';
import { loadConfig, getConfig } from './config/index.js';
import { initCacheManager } from './services/cache/cache-manager.js';
import { initMetricsService, getMetricsService } from './services/metrics/metrics-service.js';
import { initTwitchAuthProvider } from './services/twitch/auth-provider.js';
import { initTwitchService } from './services/twitch/twitch-service.js';
import { requestLoggerMiddleware } from './middleware/request-logger.js';
import { errorHandlerMiddleware } from './middleware/error-handler.js';
import { globalRateLimiter, oauthRateLimiter, apiRateLimiter } from './middleware/rate-limiter.js';
import { metricsMiddleware } from './middleware/metrics.js';

let app: Express;
let server: any;

async function initializeApp(): Promise<void> {
  // Load configuration
  const config = loadConfig();
  logger.info({ port: config.port, env: config.nodeEnv }, 'Starting API Proxy');

  // Initialize cache manager
  const cacheManager = initCacheManager({
    ttl: config.cache.defaultTtl,
    persistInterval: config.cache.persistInterval,
    persistPath: config.cache.persistPath,
  });
  await cacheManager.load();
  logger.info('Cache manager initialized');

  // Initialize metrics
  const metricsService = initMetricsService();
  logger.info('Metrics service initialized');

  // Initialize Twitch services
  initTwitchAuthProvider();
  initTwitchService();
  logger.info('Twitch services initialized');

  // Create Express app
  app = express();

  // Middleware
  app.use(cors());
  app.use(express.json());
  app.use(metricsMiddleware);
  app.use(requestLoggerMiddleware);
  app.use(globalRateLimiter);

  // Health endpoint (no rate limiting)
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
      twitch: {
        configured: !!config.twitch,
      },
      kick: {
        configured: !!config.kick,
      },
    });
  });

  // Metrics endpoint (Prometheus format)
  app.get('/metrics', async (req: Request, res: Response) => {
    try {
      const metrics = await metricsService.getMetrics();
      res.set('Content-Type', metricsService.getContentType());
      res.send(metrics);
    } catch (err) {
      logger.error({ error: err }, 'Failed to generate metrics');
      res.status(500).json({ error: 'Failed to generate metrics' });
    }
  });

  // Twitch OAuth endpoints
  const TwitchAuthController = (await import('./controllers/twitch/auth-controller.js')).default;
  const twitchAuthController = new TwitchAuthController();

  app.post('/twitch/auth/url', async (req: Request, res: Response, next) => {
    try {
      return await twitchAuthController.getAuthUrl(req, res);
    } catch (err) {
      next(err);
    }
  });

  app.get('/callback', async (req: Request, res: Response, next) => {
    try {
      return await twitchAuthController.handleCallback(req, res);
    } catch (err) {
      next(err);
    }
  });

  app.get('/twitch/auth/status/:state', async (req: Request, res: Response, next) => {
    try {
      return await twitchAuthController.getAuthStatus(req, res);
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

  // Twitch API endpoints
  const TwitchBadgesController = (await import('./controllers/twitch/badges-controller.js'))
    .default;
  const badgesController = new TwitchBadgesController();

  app.get(
    '/twitch/badges/global',
    apiRateLimiter,
    async (req: Request, res: Response, next) => {
      try {
        return await badgesController.getGlobalBadges(req, res);
      } catch (err) {
        next(err);
      }
    },
  );

  app.get(
    '/twitch/badges/channel/:channelName',
    apiRateLimiter,
    async (req: Request, res: Response, next) => {
      try {
        return await badgesController.getChannelBadgesByName(req, res);
      } catch (err) {
        next(err);
      }
    },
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
    },
  );

  // Placeholder routes for other endpoints
  app.get('/twitch/emotes/global', apiRateLimiter, (req: Request, res: Response) => {
    res.json({ message: 'Not yet implemented' });
  });

  app.get('/twitch/emotes/channel/:broadcasterId', apiRateLimiter, (req: Request, res: Response) => {
    res.json({ message: 'Not yet implemented' });
  });

  app.get('/twitch/users/:username', apiRateLimiter, (req: Request, res: Response) => {
    res.json({ message: 'Not yet implemented' });
  });

  app.get('/twitch/users/id/:userId', apiRateLimiter, (req: Request, res: Response) => {
    res.json({ message: 'Not yet implemented' });
  });

  app.get('/twitch/streams', apiRateLimiter, (req: Request, res: Response) => {
    res.json({ message: 'Not yet implemented' });
  });

  app.get('/twitch/thumbnail/:channelName', apiRateLimiter, (req: Request, res: Response) => {
    res.json({ message: 'Not yet implemented' });
  });

  // Kick routes (placeholders for now)
  app.get('/kick/auth/url', oauthRateLimiter, (req: Request, res: Response) => {
    res.json({ message: 'Kick not yet implemented' });
  });

  app.get('/kick/callback', (req: Request, res: Response) => {
    res.json({ message: 'Kick not yet implemented' });
  });

  app.get('/kick/auth/status/:state', (req: Request, res: Response) => {
    res.json({ message: 'Kick not yet implemented' });
  });

  app.post('/kick/auth/refresh', (req: Request, res: Response) => {
    res.json({ message: 'Kick not yet implemented' });
  });

  app.get('/kick/users/:username', apiRateLimiter, (req: Request, res: Response) => {
    res.json({ message: 'Kick not yet implemented' });
  });

  app.get('/kick/channels/:slug', apiRateLimiter, (req: Request, res: Response) => {
    res.json({ message: 'Kick not yet implemented' });
  });

  app.get('/kick/streams', apiRateLimiter, (req: Request, res: Response) => {
    res.json({ message: 'Kick not yet implemented' });
  });

  app.get('/kick/emotes/global', apiRateLimiter, (req: Request, res: Response) => {
    res.json({ message: 'Kick not yet implemented' });
  });

  app.get('/kick/emotes/channel/:slug', apiRateLimiter, (req: Request, res: Response) => {
    res.json({ message: 'Kick not yet implemented' });
  });

  app.post('/kick/chat/message', apiRateLimiter, (req: Request, res: Response) => {
    res.json({ message: 'Kick not yet implemented' });
  });

  // 404 handler
  app.use((req: Request, res: Response) => {
    res.status(404).json({ error: 'Not found', path: req.path });
  });

  // Error handler (must be last)
  app.use(errorHandlerMiddleware);

  // Start server
  const port = config.port;
  server = app.listen(port, () => {
    logger.info({ port }, 'Server listening');
  });

  // Graceful shutdown
  process.on('SIGTERM', () => {
    logger.info('SIGTERM received, shutting down gracefully');
    shutdown();
  });

  process.on('SIGINT', () => {
    logger.info('SIGINT received, shutting down gracefully');
    shutdown();
  });

  process.on('uncaughtException', (err) => {
    logger.error({ error: err }, 'Uncaught exception');
    shutdown();
  });

  process.on('unhandledRejection', (reason, promise) => {
    logger.error({ reason, promise }, 'Unhandled rejection');
  });
}

function shutdown(): void {
  logger.info('Shutting down');

  if (server) {
    server.close(() => {
      logger.info('Server closed');
      process.exit(0);
    });

    // Force shutdown after 10 seconds
    setTimeout(() => {
      logger.error('Forced shutdown');
      process.exit(1);
    }, 10000);
  } else {
    process.exit(0);
  }
}

// Start application
initializeApp().catch((err) => {
  logger.error({ error: err }, 'Failed to initialize application');
  process.exit(1);
});

export { app };
