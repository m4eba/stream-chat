/**
 * In-memory cache implementation with TTL support
 */

import { logger } from '../logger/logger.js';
import { CacheEntry, CacheStats, ICacheManager, CacheConfig } from './types.js';

export class MemoryCache implements ICacheManager {
  private cache: Map<string, CacheEntry> = new Map();
  private stats = { hits: 0, misses: 0 };

  get<T>(key: string): T | null {
    const entry = this.cache.get(key);

    // Check if entry exists and not expired
    if (!entry) {
      this.stats.misses++;
      return null;
    }

    if (entry.expiresAt <= Date.now()) {
      this.cache.delete(key);
      this.stats.misses++;
      return null;
    }

    this.stats.hits++;
    return entry.value as T;
  }

  set<T>(key: string, value: T, ttl: number = 3600000): void {
    const expiresAt = Date.now() + ttl;
    this.cache.set(key, {
      key,
      value,
      expiresAt,
    });
    logger.debug({ key: key.startsWith('oauth:') ? 'oauth:[REDACTED]' : key, ttl }, 'Cache entry set');
  }

  delete(key: string): void {
    this.cache.delete(key);
    logger.debug({ key: key.startsWith('oauth:') ? 'oauth:[REDACTED]' : key }, 'Cache entry deleted');
  }

  clear(): void {
    this.cache.clear();
    this.stats = { hits: 0, misses: 0 };
    logger.info('Cache cleared');
  }

  async load(): Promise<void> {
    // In-memory cache doesn't need to load (done by CacheManager)
  }

  async persist(): Promise<void> {
    // In-memory cache doesn't need to persist (done by CacheManager)
  }

  getStats(): CacheStats {
    return {
      hits: this.stats.hits,
      misses: this.stats.misses,
      size: this.cache.size,
      entries: this.cache.size,
    };
  }

  /**
   * Remove expired entries
   */
  cleanup(): number {
    const now = Date.now();
    let removed = 0;

    for (const [key, entry] of this.cache.entries()) {
      if (entry.expiresAt <= now) {
        this.cache.delete(key);
        removed++;
      }
    }

    if (removed > 0) {
      logger.debug({ removed }, 'Cache cleanup completed');
    }

    return removed;
  }

  /**
   * Export all valid (non-expired) entries
   */
  getAllValid(): Array<{ key: string; value: any; expiresAt: number }> {
    const now = Date.now();
    const entries = [];

    for (const [, entry] of this.cache.entries()) {
      if (entry.expiresAt > now) {
        entries.push({
          key: entry.key,
          value: entry.value,
          expiresAt: entry.expiresAt,
        });
      }
    }

    return entries;
  }

  /**
   * Import entries from persistence
   */
  importEntries(entries: Array<{ key: string; value: any; expiresAt: number }>): number {
    const now = Date.now();
    let imported = 0;

    for (const entry of entries) {
      if (entry.expiresAt > now) {
        this.cache.set(entry.key, entry);
        imported++;
      }
    }

    return imported;
  }
}
