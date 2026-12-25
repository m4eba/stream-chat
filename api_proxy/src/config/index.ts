/**
 * Configuration loader and validator
 */

import dotenv from 'dotenv';
import { z } from 'zod';
import { logger } from '../services/logger/logger.js';

// Load environment variables
dotenv.config();

const configSchema = z.object({
  port: z.coerce.number().positive().default(8688),
  nodeEnv: z.enum(['development', 'production', 'test']).default('development'),
  // Where browsers reach this server, for the redirect URIs
  publicUrl: z.url({ protocol: /^https?$/ }).transform((url) => url.replace(/\/+$/, '')),
  // Reverse proxies in front of this server, which add the client to X-Forwarded-For
  trustedProxies: z.coerce.number().int().nonnegative(),

  twitch: z.object({
    clientId: z.string().min(1, 'TWITCH_CLIENT_ID is required'),
    clientSecret: z.string().min(1, 'TWITCH_CLIENT_SECRET is required'),
    scopes: z.array(z.string()).default(['chat:read', 'chat:edit', 'user:read:email', 'user:read:emotes']),
  }),

  kick: z
    .object({
      clientId: z.string().min(1).optional(),
      clientSecret: z.string().min(1).optional(),
      scopes: z.array(z.string()).default(['user:read', 'channel:read']),
    })
    .optional(),

  cache: z.object({
    defaultTtl: z.coerce.number().positive().default(3600000), // 1 hour
    persistInterval: z.coerce.number().positive().default(300000), // 5 minutes
    persistPath: z.string().default('./cache/cache.json'),
  }),

  logging: z.object({
    level: z.enum(['debug', 'info', 'warn', 'error']).default('info'),
  }),

  rateLimiting: z.object({
    enabled: z
      .enum(['true', 'false'])
      .transform((v) => v === 'true')
      .default(true),
    globalWindowMs: z.coerce.number().positive().default(60000), // 1 minute
    globalMax: z.coerce.number().positive().default(100),
    oauthWindowMs: z.coerce.number().positive().default(300000), // 5 minutes
    oauthMax: z.coerce.number().positive().default(10),
    apiWindowMs: z.coerce.number().positive().default(60000),
    apiMax: z.coerce.number().positive().default(200),
  }),
});

export type Config = z.infer<typeof configSchema>;

function buildConfig(): Config {
  const port = parseInt(process.env.PORT || '8688', 10);

  const rawConfig = {
    port,
    nodeEnv: process.env.NODE_ENV || 'development',
    publicUrl: process.env.PUBLIC_URL || `http://localhost:${port}`,
    trustedProxies: process.env.TRUSTED_PROXIES || '0',

    twitch: {
      clientId: process.env.TWITCH_CLIENT_ID,
      clientSecret: process.env.TWITCH_CLIENT_SECRET,
      scopes: (process.env.TWITCH_SCOPES || 'chat:read,chat:edit,user:read:email,user:read:emotes').split(','),
    },

    kick: process.env.KICK_CLIENT_ID
      ? {
          clientId: process.env.KICK_CLIENT_ID,
          clientSecret: process.env.KICK_CLIENT_SECRET,
          scopes: (process.env.KICK_SCOPES || 'user:read,channel:read').split(','),
        }
      : undefined,

    cache: {
      defaultTtl: parseInt(process.env.CACHE_TTL || '3600000', 10),
      persistInterval: parseInt(process.env.CACHE_PERSIST_INTERVAL || '300000', 10),
      persistPath: process.env.CACHE_PATH || './cache/cache.json',
    },

    logging: {
      level: (process.env.LOG_LEVEL || 'info') as 'debug' | 'info' | 'warn' | 'error',
    },

    rateLimiting: {
      enabled: process.env.RATE_LIMITING || 'true',
      globalWindowMs: parseInt(process.env.RATE_LIMIT_GLOBAL_WINDOW || '60000', 10),
      globalMax: parseInt(process.env.RATE_LIMIT_GLOBAL_MAX || '100', 10),
      oauthWindowMs: parseInt(process.env.RATE_LIMIT_OAUTH_WINDOW || '300000', 10),
      oauthMax: parseInt(process.env.RATE_LIMIT_OAUTH_MAX || '10', 10),
      apiWindowMs: parseInt(process.env.RATE_LIMIT_API_WINDOW || '60000', 10),
      apiMax: parseInt(process.env.RATE_LIMIT_API_MAX || '200', 10),
    },
  };

  return configSchema.parse(rawConfig);
}

let config: Config | null = null;

export function loadConfig(): Config {
  try {
    config = buildConfig();
    logger.info({ port: config.port, env: config.nodeEnv }, 'Configuration loaded');
    return config;
  } catch (err) {
    if (err instanceof z.ZodError) {
      const errors = err.issues.map((e) => `${e.path.join('.')}: ${e.message}`);
      logger.error({ errors }, 'Configuration validation failed');
      process.exit(1);
    }
    throw err;
  }
}

export function getConfig(): Config {
  if (!config) {
    return loadConfig();
  }
  return config;
}

// Helper to extend config type with redirect URIs
export interface ConfigWithRedirectUris {
  port: number;
  nodeEnv: 'development' | 'production' | 'test';
  twitch: {
    clientId: string;
    clientSecret: string;
    scopes: string[];
    redirectUri: string;
  };
  kick?: {
    clientId?: string;
    clientSecret?: string;
    scopes: string[];
    redirectUri: string;
  };
  cache: {
    defaultTtl: number;
    persistInterval: number;
    persistPath: string;
  };
  logging: {
    level: 'debug' | 'info' | 'warn' | 'error';
  };
  rateLimiting: {
    enabled: boolean;
    globalWindowMs: number;
    globalMax: number;
    oauthWindowMs: number;
    oauthMax: number;
    apiWindowMs: number;
    apiMax: number;
  };
}

export function getConfigWithRedirectUris(): ConfigWithRedirectUris {
  const cfg = getConfig();

  const result: ConfigWithRedirectUris = {
    port: cfg.port,
    nodeEnv: cfg.nodeEnv,
    twitch: {
      clientId: cfg.twitch.clientId,
      clientSecret: cfg.twitch.clientSecret,
      scopes: cfg.twitch.scopes,
      redirectUri: `${cfg.publicUrl}/twitch/callback`,
    },
    cache: cfg.cache,
    logging: cfg.logging,
    rateLimiting: cfg.rateLimiting,
  };

  if (cfg.kick) {
    result.kick = {
      clientId: cfg.kick.clientId,
      clientSecret: cfg.kick.clientSecret,
      scopes: cfg.kick.scopes,
      redirectUri: `${cfg.publicUrl}/kick/callback`,
    };
  }

  return result;
}
