/**
 * File-based cache persistence
 */

import fs from 'fs/promises';
import path from 'path';
import { logger } from '../logger/logger.js';
import { CacheData } from './types.js';

export class FilePersister {
  static async load(persistPath: string): Promise<CacheData | null> {
    try {
      // Create cache directory if it doesn't exist
      const dir = path.dirname(persistPath);
      await fs.mkdir(dir, { recursive: true });

      // Try to read cache file
      const data = await fs.readFile(persistPath, 'utf-8');
      const parsed = JSON.parse(data) as CacheData;

      logger.info({ persistPath }, 'Cache loaded from disk');
      return parsed;
    } catch (err) {
      if ((err as NodeJS.ErrnoException).code === 'ENOENT') {
        logger.debug({ persistPath }, 'Cache file does not exist (first run)');
        return null;
      }
      logger.error({ error: err, persistPath }, 'Failed to load cache from disk');
      return null;
    }
  }

  static async save(persistPath: string, data: CacheData): Promise<void> {
    try {
      // Create cache directory if it doesn't exist
      const dir = path.dirname(persistPath);
      await fs.mkdir(dir, { recursive: true });

      // Write cache file atomically
      const tmpPath = `${persistPath}.tmp`;
      await fs.writeFile(tmpPath, JSON.stringify(data, null, 2), 'utf-8');
      await fs.rename(tmpPath, persistPath);

      logger.debug({ persistPath, entries: data.entries.length }, 'Cache persisted to disk');
    } catch (err) {
      logger.error({ error: err, persistPath }, 'Failed to persist cache to disk');
    }
  }
}
