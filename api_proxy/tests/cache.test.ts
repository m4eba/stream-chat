import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';
import { mkdtemp, readFile, writeFile, rm } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { MemoryCache } from '../src/services/cache/memory-cache.js';
import { CacheManager } from '../src/services/cache/cache-manager.js';

beforeEach(() => vi.useFakeTimers());
afterEach(() => vi.useRealTimers());

describe('cache expiration', () => {
  it('expires exactly at the TTL boundary', () => {
    const cache = new MemoryCache();
    cache.set('key', 'value', 100);
    vi.advanceTimersByTime(99);
    expect(cache.get('key')).toBe('value');
    vi.advanceTimersByTime(1);
    expect(cache.get('key')).toBeNull();
    expect(cache.getStats()).toMatchObject({ hits: 1, misses: 1, entries: 0 });
  });
  it('does not export or import expired entries', () => {
    const cache = new MemoryCache();
    cache.set('expired', true, 0);
    expect(cache.getAllValid()).toEqual([]);
    expect(cache.importEntries([{ key: 'expired', value: true, expiresAt: Date.now() }])).toBe(0);
    expect(cache.cleanup()).toBe(1);
  });
  it('honors an explicit zero TTL', () => {
    const cache = new CacheManager({ ttl: 5000, persistInterval: 60000, persistPath: '/unused' });
    cache.set('key', 'value', 0);
    expect(cache.get('key')).toBeNull();
    vi.clearAllTimers();
  });
});

describe('cache persistence', () => {
  it('never persists OAuth sessions and rejects old persisted sessions', async () => {
    const directory = await mkdtemp(path.join(tmpdir(), 'stream-chat-cache-'));
    const persistPath = path.join(directory, 'cache.json');
    const cache = new CacheManager({ ttl: 5000, persistInterval: 60000, persistPath });
    try {
      cache.set('oauth:state', { access_token: 'sensitive-token', codeVerifier: 'verifier' });
      cache.set('kick:channel:example', { id: 668 });
      await cache.persist();
      const text = await readFile(persistPath, 'utf8');
      expect(text).not.toContain('sensitive-token');
      expect(text).not.toContain('verifier');
      expect(JSON.parse(text).entries).toHaveLength(1);
      await writeFile(persistPath, JSON.stringify({ entries: [
        { key: 'oauth:old', value: { access_token: 'old-secret' }, expiresAt: Date.now() + 5000 },
        { key: 'kick:channel:old', value: 12, expiresAt: Date.now() + 5000 },
      ] }));
      await cache.load();
      expect(cache.get('oauth:old')).toBeNull();
      expect(cache.get('kick:channel:old')).toBe(12);
    } finally {
      vi.clearAllTimers();
      await rm(directory, { recursive: true, force: true });
    }
  });
});
