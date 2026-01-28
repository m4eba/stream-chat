/**
 * Cache service types and interfaces
 */

export interface CacheEntry<T = any> {
  value: T;
  expiresAt: number;
  key: string;
}

export interface CacheConfig {
  ttl: number; // in milliseconds
  persistInterval: number; // how often to save to disk
  persistPath: string; // file path for persistence
}

export interface CacheData {
  version: string;
  timestamp: string;
  entries: Array<{
    key: string;
    value: any;
    expiresAt: number;
  }>;
}

export interface CacheStats {
  hits: number;
  misses: number;
  size: number;
  entries: number;
}

export interface ICacheManager {
  get<T>(key: string): T | null;
  set<T>(key: string, value: T, ttl?: number): void;
  delete(key: string): void;
  clear(): void;
  load(): Promise<void>;
  persist(): Promise<void>;
  getStats(): CacheStats;
}
