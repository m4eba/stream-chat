/**
 * Cache manager combining in-memory cache with file persistence
 */

import { logger } from '../logger/logger.js';
import { FilePersister } from './file-persister.js';
import { MemoryCache } from './memory-cache.js';
import { CacheConfig, CacheStats, ICacheManager } from './types.js';

export class CacheManager implements ICacheManager {
  private memoryCache: MemoryCache;
  private config: CacheConfig;
  private persistInterval: NodeJS.Timeout | null = null;
  private cleanupInterval: NodeJS.Timeout | null = null;

  constructor(config: CacheConfig) {
    this.memoryCache = new MemoryCache();
    this.config = config;

    // Auto-persist every N milliseconds
    this.persistInterval = setInterval(() => {
      this.persist().catch((err) => {
        logger.error({ error: err }, 'Failed to auto-persist cache');
      });
    }, config.persistInterval);

    // Cleanup expired entries every minute
    this.cleanupInterval = setInterval(() => {
      this.memoryCache.cleanup();
    }, 60000);
  }

  get<T>(key: string): T | null {
    return this.memoryCache.get<T>(key);
  }

  set<T>(key: string, value: T, ttl?: number): void {
    this.memoryCache.set<T>(key, value, ttl || this.config.ttl);
  }

  delete(key: string): void {
    this.memoryCache.delete(key);
  }

  clear(): void {
    this.memoryCache.clear();
  }

  async load(): Promise<void> {
    try {
      const data = await FilePersister.load(this.config.persistPath);

      if (data && data.entries) {
        const imported = this.memoryCache.importEntries(data.entries);
        logger.info({ imported }, 'Cache loaded from disk');
      }
    } catch (err) {
      logger.error({ error: err }, 'Failed to load cache');
    }
  }

  async persist(): Promise<void> {
    try {
      const entries = this.memoryCache.getAllValid();
      const data = {
        version: '1.0',
        timestamp: new Date().toISOString(),
        entries,
      };

      await FilePersister.save(this.config.persistPath, data);
    } catch (err) {
      logger.error({ error: err }, 'Failed to persist cache');
    }
  }

  getStats(): CacheStats {
    return this.memoryCache.getStats();
  }

  /**
   * Cleanup and shutdown
   */
  destroy(): void {
    if (this.persistInterval) {
      clearInterval(this.persistInterval);
      this.persistInterval = null;
    }

    if (this.cleanupInterval) {
      clearInterval(this.cleanupInterval);
      this.cleanupInterval = null;
    }

    // Final persist before shutdown
    this.persist().catch((err) => {
      logger.error({ error: err }, 'Failed to persist cache on shutdown');
    });
  }
}

// Global cache instance
let cacheManager: CacheManager | null = null;

export function initCacheManager(config: CacheConfig): CacheManager {
  cacheManager = new CacheManager(config);
  return cacheManager;
}

export function getCacheManager(): CacheManager {
  if (!cacheManager) {
    throw new Error('CacheManager not initialized');
  }
  return cacheManager;
}
