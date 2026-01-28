/**
 * Prometheus metrics service
 */

import * as client from 'prom-client';

export class MetricsService {
  private register: client.Registry;

  // HTTP metrics
  public httpRequestsTotal: client.Counter<string>;
  public httpRequestDuration: client.Histogram<string>;

  // Cache metrics
  public cacheHits: client.Counter<string>;
  public cacheMisses: client.Counter<string>;

  // API call metrics
  public twitchApiCalls: client.Counter<string>;
  public kickApiCalls: client.Counter<string>;

  // OAuth session metrics
  public activeOAuthSessions: client.Gauge<string>;

  constructor() {
    this.register = new client.Registry();

    // Collect default metrics
    client.collectDefaultMetrics({ register: this.register });

    // HTTP metrics
    this.httpRequestsTotal = new client.Counter({
      name: 'http_requests_total',
      help: 'Total HTTP requests',
      labelNames: ['method', 'route', 'status'],
      registers: [this.register],
    });

    this.httpRequestDuration = new client.Histogram({
      name: 'http_request_duration_seconds',
      help: 'HTTP request duration in seconds',
      labelNames: ['method', 'route', 'status'],
      buckets: [0.01, 0.05, 0.1, 0.5, 1, 2, 5],
      registers: [this.register],
    });

    // Cache metrics
    this.cacheHits = new client.Counter({
      name: 'cache_hits_total',
      help: 'Total cache hits',
      labelNames: ['cache_key'],
      registers: [this.register],
    });

    this.cacheMisses = new client.Counter({
      name: 'cache_misses_total',
      help: 'Total cache misses',
      labelNames: ['cache_key'],
      registers: [this.register],
    });

    // API call metrics
    this.twitchApiCalls = new client.Counter({
      name: 'twitch_api_calls_total',
      help: 'Total Twitch API calls',
      labelNames: ['endpoint', 'status'],
      registers: [this.register],
    });

    this.kickApiCalls = new client.Counter({
      name: 'kick_api_calls_total',
      help: 'Total Kick API calls',
      labelNames: ['endpoint', 'status'],
      registers: [this.register],
    });

    // OAuth session metrics
    this.activeOAuthSessions = new client.Gauge({
      name: 'active_oauth_sessions',
      help: 'Number of active OAuth sessions',
      labelNames: ['platform'],
      registers: [this.register],
    });
  }

  /**
   * Get metrics in Prometheus format
   */
  async getMetrics(): Promise<string> {
    return this.register.metrics();
  }

  /**
   * Get content type for metrics endpoint
   */
  getContentType(): string {
    return this.register.contentType;
  }
}

// Global metrics instance
let metricsService: MetricsService | null = null;

export function initMetricsService(): MetricsService {
  metricsService = new MetricsService();
  return metricsService;
}

export function getMetricsService(): MetricsService {
  if (!metricsService) {
    metricsService = new MetricsService();
  }
  return metricsService;
}
