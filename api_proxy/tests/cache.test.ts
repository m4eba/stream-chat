import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';
import { mkdtemp, mkdir, readFile, writeFile, rm, readdir } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { MemoryCache } from '../src/services/cache/memory-cache.js';
import {
  CacheManager,
  getCacheManager,
  initCacheManager,
} from '../src/services/cache/cache-manager.js';
import { FilePersister } from '../src/services/cache/file-persister.js';

beforeEach(() => vi.useFakeTimers());
afterEach(() => {
  vi.clearAllTimers();
  vi.restoreAllMocks();
  vi.useRealTimers();
});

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
  it('requires initialization before global access and preserves memory after disk failures', async () => {
    expect(() => getCacheManager()).toThrow('not initialized');
    const cache = initCacheManager({ ttl: 5000, persistInterval: 60000, persistPath: '/unused' });
    expect(getCacheManager()).toBe(cache);
    cache.set('retained', 42);
    vi.spyOn(FilePersister, 'load').mockRejectedValue(new Error('disk read failed'));
    vi.spyOn(FilePersister, 'save').mockRejectedValue(new Error('disk write failed'));
    await expect(cache.load()).resolves.toBeUndefined();
    await expect(cache.persist()).resolves.toBeUndefined();
    expect(cache.get('retained')).toBe(42);
  });

  it('creates nested directories and atomically replaces persisted entries', async () => {
    const directory = await mkdtemp(path.join(tmpdir(), 'stream-chat-cache-'));
    const persistPath = path.join(directory, 'nested', 'cache.json');
    const data = { version: '1.0', timestamp: new Date().toISOString(), entries: [] };
    try {
      expect(await FilePersister.load(persistPath)).toBeNull();
      await FilePersister.save(persistPath, data);
      expect(await FilePersister.load(persistPath)).toEqual(data);
      expect(await readdir(path.dirname(persistPath))).toEqual(['cache.json']);
      await writeFile(persistPath, '{invalid');
      expect(await FilePersister.load(persistPath)).toBeNull();
      await FilePersister.save(persistPath, data);
      await mkdir(`${persistPath}.tmp`);
      await expect(
        FilePersister.save(persistPath, { ...data, version: 'replacement' })
      ).resolves.toBeUndefined();
      expect(await FilePersister.load(persistPath)).toEqual(data);
    } finally {
      await rm(directory, { recursive: true, force: true });
    }
  });

  it('cleans expired entries, persists on schedule and stops timers on destroy', async () => {
    const cache = new CacheManager({ ttl: 100, persistInterval: 1000, persistPath: '/unused' });
    const persist = vi.spyOn(cache, 'persist').mockResolvedValue();
    cache.set('expired', true);
    cache.set('retained', true, 120000);
    vi.advanceTimersByTime(60000);
    expect(persist).toHaveBeenCalledTimes(60);
    expect(cache.getStats().entries).toBe(1);
    cache.delete('retained');
    expect(cache.get('retained')).toBeNull();
    cache.set('other', true);
    cache.clear();
    expect(cache.getStats()).toMatchObject({ entries: 0, hits: 0, misses: 0 });
    cache.destroy();
    expect(persist).toHaveBeenCalledTimes(61);
    vi.advanceTimersByTime(60000);
    expect(persist).toHaveBeenCalledTimes(61);
    persist.mockRestore();
  });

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
      await writeFile(
        persistPath,
        JSON.stringify({
          entries: [
            {
              key: 'oauth:old',
              value: { access_token: 'old-secret' },
              expiresAt: Date.now() + 5000,
            },
            { key: 'kick:channel:old', value: 12, expiresAt: Date.now() + 5000 },
          ],
        })
      );
      await cache.load();
      expect(cache.get('oauth:old')).toBeNull();
      expect(cache.get('kick:channel:old')).toBe(12);
    } finally {
      vi.clearAllTimers();
      await rm(directory, { recursive: true, force: true });
    }
  });
});
