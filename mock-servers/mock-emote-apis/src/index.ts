import express from 'express';
import cors from 'cors';
import WebSocket, { WebSocketServer } from 'ws';
import http from 'http';

const BTTV_PORT = parseInt(process.env.BTTV_PORT || '9300', 10);
const SEVENTV_PORT = parseInt(process.env.SEVENTV_PORT || '9301', 10);
const FFZ_PORT = parseInt(process.env.FFZ_PORT || '9302', 10);
const SEVENTV_WS_PORT = parseInt(process.env.SEVENTV_WS_PORT || '9303', 10);

// ============================================================================
// BTTV Mock Server
// ============================================================================

class BTTVMockServer {
  private app: express.Application;

  constructor() {
    this.app = express();
    this.app.use(cors());
    this.app.use(express.json());

    // Global emotes
    this.app.get('/3/cached/emotes/global', (req, res) => {
      console.log('[BTTV] GET /3/cached/emotes/global');
      res.json(this.getGlobalEmotes());
    });

    // Channel emotes
    this.app.get('/3/cached/users/twitch/:channelId', (req, res) => {
      const { channelId } = req.params;
      console.log(`[BTTV] GET /3/cached/users/twitch/${channelId}`);
      res.json(this.getChannelEmotes(channelId));
    });

    // Status
    this.app.get('/status', (req, res) => {
      res.json({ status: 'running', provider: 'bttv' });
    });
  }

  private getGlobalEmotes() {
    return [
      {
        id: '54fa8e7e40d6d05d94e4476a',
        code: 'catJAM',
        imageType: 'gif',
        animated: true,
      },
      {
        id: '5f3e4e5e40d6d05d94e4476b',
        code: 'pepeD',
        imageType: 'png',
        animated: false,
      },
      {
        id: '5f3e4e5e40d6d05d94e4476c',
        code: 'Pog',
        imageType: 'png',
        animated: false,
      },
      {
        id: '5f3e4e5e40d6d05d94e4476d',
        code: 'KEKW',
        imageType: 'png',
        animated: false,
      },
      {
        id: '5f3e4e5e40d6d05d94e4476e',
        code: 'monkaS',
        imageType: 'png',
        animated: false,
      },
    ];
  }

  private getChannelEmotes(channelId: string) {
    // Return different emotes based on channel
    const channelEmotes: Record<string, any[]> = {
      default: [
        {
          id: '60a8d54b5f1b8c0017c00001',
          code: 'channelEmote1',
          imageType: 'png',
          animated: false,
        },
      ],
      xqc: [
        {
          id: '60a8d54b5f1b8c0017c00002',
          code: 'XQcOW',
          imageType: 'png',
          animated: false,
        },
        {
          id: '60a8d54b5f1b8c0017c00003',
          code: 'xqcK',
          imageType: 'png',
          animated: false,
        },
      ],
      shroud: [
        {
          id: '60a8d54b5f1b8c0017c00004',
          code: 'shroudView',
          imageType: 'png',
          animated: false,
        },
      ],
    };

    return {
      channelEmotes: channelEmotes[channelId] || channelEmotes.default,
      sharedEmotes: [],
    };
  }

  start(): void {
    this.app.listen(BTTV_PORT, () => {
      console.log(`[BTTV] Mock BTTV API listening on port ${BTTV_PORT}`);
    });
  }
}

// ============================================================================
// 7TV Mock Server
// ============================================================================

interface SevenTVWSClient {
  subscribedChannels: string[];
}

class SevenTVMockServer {
  private httpApp: express.Application;
  private wsServer: WebSocketServer;
  private wsClients: Map<WebSocket, SevenTVWSClient> = new Map();

  constructor() {
    this.httpApp = express();
    this.httpApp.use(cors());
    this.httpApp.use(express.json());

    // Global emotes
    this.httpApp.get('/v3/emote-sets/global', (req, res) => {
      console.log('[7TV] GET /v3/emote-sets/global');
      res.json(this.getGlobalEmotes());
    });

    // User emotes
    this.httpApp.get('/v3/users/twitch/:userId', (req, res) => {
      const { userId } = req.params;
      console.log(`[7TV] GET /v3/users/twitch/${userId}`);
      res.json(this.getUserEmotes(userId));
    });

    // Status
    this.httpApp.get('/status', (req, res) => {
      res.json({
        status: 'running',
        provider: '7tv',
        wsClients: this.wsClients.size,
      });
    });
  }

  private getGlobalEmotes() {
    return {
      emotes: [
        {
          id: '60ae8c8ec6b3984c87a07ba9',
          name: 'BANGER',
          flags: 0,
          animated: true,
          data: {
            animated: true,
            host: {
              url: '//cdn.7tv.app/emote/60ae8c8ec6b3984c87a07ba9',
              files: [
                {
                  name: '1x.webp',
                  format: 'WEBP',
                  width: 32,
                  height: 32,
                },
                {
                  name: '2x.webp',
                  format: 'WEBP',
                  width: 64,
                  height: 64,
                },
                {
                  name: '4x.webp',
                  format: 'WEBP',
                  width: 128,
                  height: 128,
                },
              ],
            },
          },
        },
        {
          id: '60ae8c8ec6b3984c87a07baa',
          name: 'BOOBA',
          flags: 0,
          animated: false,
          data: {
            animated: false,
            host: {
              url: '//cdn.7tv.app/emote/60ae8c8ec6b3984c87a07baa',
              files: [
                {
                  name: '1x.webp',
                  format: 'WEBP',
                  width: 32,
                  height: 32,
                },
                {
                  name: '2x.webp',
                  format: 'WEBP',
                  width: 64,
                  height: 64,
                },
              ],
            },
          },
        },
      ],
    };
  }

  private getUserEmotes(userId: string) {
    const userEmotes: Record<string, any> = {
      default: {
        emote_set: {
          id: 'set_' + userId,
          emotes: [
            {
              id: 'user_emote_1',
              name: 'userEmote1',
              flags: 0,
              data: {
                animated: false,
                host: {
                  url: '//cdn.7tv.app/emote/user_emote_1',
                  files: [
                    {
                      name: '1x.webp',
                      format: 'WEBP',
                      width: 32,
                      height: 32,
                    },
                  ],
                },
              },
            },
          ],
        },
      },
      xqc: {
        emote_set: {
          id: 'set_xqc',
          emotes: [
            {
              id: 'xqc_emote_1',
              name: 'xqcL',
              flags: 0,
              data: {
                animated: false,
                host: {
                  url: '//cdn.7tv.app/emote/xqc_emote_1',
                  files: [
                    {
                      name: '1x.webp',
                      format: 'WEBP',
                      width: 32,
                      height: 32,
                    },
                  ],
                },
              },
            },
          ],
        },
      },
    };

    return userEmotes[userId] || userEmotes.default;
  }

  start(): void {
    const httpServer = http.createServer(this.httpApp);

    // WebSocket server for live updates
    this.wsServer = new WebSocketServer({ server: httpServer, perMessageDeflate: false });

    this.wsServer.on('connection', (ws) => {
      console.log('[7TV] New WebSocket client connected');
      const clientState: SevenTVWSClient = { subscribedChannels: [] };
      this.wsClients.set(ws, clientState);

      ws.on('message', (data) => this.handleWSMessage(ws, clientState, data.toString()));
      ws.on('close', () => {
        console.log('[7TV] WebSocket client disconnected');
        this.wsClients.delete(ws);
      });
      ws.on('error', (err) => console.error('[7TV] WebSocket error:', err));
    });

    httpServer.listen(SEVENTV_PORT, () => {
      console.log(`[7TV] Mock 7TV API listening on port ${SEVENTV_PORT}`);
    });

    const wsServer = http.createServer();
    const wsWss = new WebSocketServer({ server: wsServer, perMessageDeflate: false });

    wsWss.on('connection', (ws) => {
      console.log('[7TV-WS] New events client connected');
      const clientState: SevenTVWSClient = { subscribedChannels: [] };
      this.wsClients.set(ws, clientState);

      ws.on('message', (data) => this.handleWSMessage(ws, clientState, data.toString()));
      ws.on('close', () => {
        console.log('[7TV-WS] Events client disconnected');
        this.wsClients.delete(ws);
      });
    });

    wsServer.listen(SEVENTV_WS_PORT, () => {
      console.log(`[7TV-WS] Mock 7TV Events WebSocket listening on port ${SEVENTV_WS_PORT}`);
    });
  }

  private handleWSMessage(ws: WebSocket, clientState: SevenTVWSClient, message: string): void {
    try {
      const msg = JSON.parse(message);

      if (msg.op === 35) {
        // SUBSCRIBE
        const data = msg.d;
        const channel = data.condition?.object_id;
        if (channel && !clientState.subscribedChannels.includes(channel)) {
          clientState.subscribedChannels.push(channel);
          console.log(`[7TV] Client subscribed to channel ${channel}`);
        }
      } else if (msg.op === 36) {
        // UNSUBSCRIBE
        const data = msg.d;
        const channel = data.condition?.object_id;
        if (channel) {
          const idx = clientState.subscribedChannels.indexOf(channel);
          if (idx !== -1) {
            clientState.subscribedChannels.splice(idx, 1);
          }
        }
      }
    } catch (err) {
      console.error('[7TV] Error parsing WebSocket message:', err);
    }
  }
}

// ============================================================================
// FFZ Mock Server
// ============================================================================

class FFZMockServer {
  private app: express.Application;

  constructor() {
    this.app = express();
    this.app.use(cors());
    this.app.use(express.json());

    // Global emotes
    this.app.get('/v1/set/global', (req, res) => {
      console.log('[FFZ] GET /v1/set/global');
      res.json(this.getGlobalEmotes());
    });

    // Room emotes
    this.app.get('/v1/room/id/:channelId', (req, res) => {
      const { channelId } = req.params;
      console.log(`[FFZ] GET /v1/room/id/${channelId}`);
      res.json(this.getRoomEmotes(channelId));
    });

    // Status
    this.app.get('/status', (req, res) => {
      res.json({ status: 'running', provider: 'ffz' });
    });
  }

  private getGlobalEmotes() {
    return {
      sets: {
        '33': {
          emoticons: [
            {
              id: 8,
              name: 'PogChamp',
              urls: {
                1: '//cdn.frankerfacez.com/emoticon/8/1',
                2: '//cdn.frankerfacez.com/emoticon/8/2',
                4: '//cdn.frankerfacez.com/emoticon/8/4',
              },
              width: 30,
              height: 30,
              animated: false,
              modifier: false,
            },
            {
              id: 12,
              name: 'FFZ',
              urls: {
                1: '//cdn.frankerfacez.com/emoticon/12/1',
                2: '//cdn.frankerfacez.com/emoticon/12/2',
                4: '//cdn.frankerfacez.com/emoticon/12/4',
              },
              width: 32,
              height: 32,
              animated: false,
              modifier: false,
            },
          ],
        },
      },
    };
  }

  private getRoomEmotes(channelId: string) {
    const roomEmotes: Record<string, any> = {
      default: {
        sets: {
          [`user_${channelId}`]: {
            emoticons: [
              {
                id: 1000,
                name: 'roomEmote1',
                urls: {
                  1: `//cdn.frankerfacez.com/emoticon/1000/1`,
                },
                width: 28,
                height: 28,
                animated: false,
                modifier: false,
              },
            ],
          },
        },
      },
      xqc: {
        sets: {
          'user_xqc': {
            emoticons: [
              {
                id: 2000,
                name: 'xqcEmote1',
                urls: {
                  1: '//cdn.frankerfacez.com/emoticon/2000/1',
                  2: '//cdn.frankerfacez.com/emoticon/2000/2',
                  4: '//cdn.frankerfacez.com/emoticon/2000/4',
                },
                width: 28,
                height: 28,
                animated: false,
                modifier: false,
              },
            ],
          },
        },
      },
    };

    return roomEmotes[channelId] || roomEmotes.default;
  }

  start(): void {
    this.app.listen(FFZ_PORT, () => {
      console.log(`[FFZ] Mock FFZ API listening on port ${FFZ_PORT}`);
    });
  }
}

// ============================================================================
// Start all servers
// ============================================================================

console.log('[Server] Starting mock emote API servers...');

const bttvServer = new BTTVMockServer();
bttvServer.start();

const seventvServer = new SevenTVMockServer();
seventvServer.start();

const ffzServer = new FFZMockServer();
ffzServer.start();

console.log('[Server] All mock emote API servers initialized');
console.log(`  BTTV: http://localhost:${BTTV_PORT}`);
console.log(`  7TV: http://localhost:${SEVENTV_PORT}, WebSocket: ws://localhost:${SEVENTV_WS_PORT}`);
console.log(`  FFZ: http://localhost:${FFZ_PORT}`);
