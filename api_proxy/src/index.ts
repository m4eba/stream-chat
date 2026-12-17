/**
 * API Proxy Main Server
 * TypeScript rewrite with modern architecture and twurple integration
 */

import type { Express } from 'express';
import type { Server } from 'node:http';
import { createApp } from './app.js';
import { logger } from './services/logger/logger.js';
import { loadConfig } from './config/index.js';
import { initCacheManager } from './services/cache/cache-manager.js';
import { initMetricsService } from './services/metrics/metrics-service.js';
import { initTwitchAuthProvider } from './services/twitch/auth-provider.js';
import { initTwitchService } from './services/twitch/twitch-service.js';
import { initKickAuthService } from './services/kick/auth.js';
import { initKickService } from './services/kick/kick-service.js';

let app: Express;
let server: Server | undefined;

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
  initMetricsService();
  logger.info('Metrics service initialized');

  // Initialize Twitch services
  initTwitchAuthProvider();
  initTwitchService();
  logger.info('Twitch services initialized');

  // Initialize Kick services (if configured)
  try {
    initKickAuthService();
    initKickService();
    logger.info('Kick services initialized');
  } catch (err) {
    logger.warn('Kick services not available (not configured)');
  }

  app = await createApp(config, cacheManager);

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
