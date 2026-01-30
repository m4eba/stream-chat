import WebSocket, { WebSocketServer } from 'ws';
import http from 'http';
import express from 'express';
import cors from 'cors';

const PUSHER_PORT = parseInt(process.env.PUSHER_PORT || '9002', 10);
const API_PORT = parseInt(process.env.API_PORT || '9101', 10);

interface PusherClientState {
  socketId: string;
  subscribedChannels: string[];
}

class KickPusherMockServer {
  private pusherWss: WebSocketServer;
  private pusherClients: Map<WebSocket, PusherClientState> = new Map();

  constructor() {}

  start(): void {
    // Pusher WebSocket Server
    const pusherServer = http.createServer();
    this.pusherWss = new WebSocketServer({ server: pusherServer, perMessageDeflate: false });

    this.pusherWss.on('connection', (ws) => {
      const socketId = this.generateSocketId();
      console.log(`[Pusher] New client connected (socket: ${socketId})`);

      const clientState: PusherClientState = {
        socketId,
        subscribedChannels: [],
      };
      this.pusherClients.set(ws, clientState);

      // Send connection established
      ws.send(
        JSON.stringify({
          event: 'pusher:connection_established',
          data: JSON.stringify({ socket_id: socketId, activity_timeout: 120 }),
        }),
      );

      ws.on('message', (data) => this.handlePusherMessage(ws, clientState, data.toString()));
      ws.on('close', () => this.handleClientDisconnect(ws));
      ws.on('error', (err) => console.error('[Pusher] WebSocket error:', err));
    });

    pusherServer.listen(PUSHER_PORT, () => {
      console.log(`[Pusher] Mock Kick Pusher server listening on port ${PUSHER_PORT}`);
    });

    // Injection API Server
    const app = express();
    app.use(cors());
    app.use(express.json());

    app.post('/inject/message', (req, res) => {
      const { chatroomId, username, message, sender } = req.body;
      console.log(`[Injection] Injecting message to chatroom ${chatroomId}: ${username} -> ${message}`);
      this.injectMessage(chatroomId, username, message, sender);
      res.json({ success: true, injected: 1 });
    });

    app.post('/inject/sub', (req, res) => {
      const { chatroomId, username, months } = req.body;
      console.log(`[Injection] Injecting subscription to chatroom ${chatroomId}: ${username} (${months} months)`);
      this.injectSubscription(chatroomId, username, months || 1);
      res.json({ success: true, injected: 1 });
    });

    app.post('/inject/ban', (req, res) => {
      const { chatroomId, username, reason } = req.body;
      console.log(`[Injection] Injecting ban to chatroom ${chatroomId}: ${username}`);
      this.injectBan(chatroomId, username, reason || '');
      res.json({ success: true, injected: 1 });
    });

    app.get('/status', (req, res) => {
      res.json({
        status: 'running',
        connectedClients: this.pusherClients.size,
        channels: Array.from(this.pusherClients.values())
          .flatMap(c => c.subscribedChannels)
          .filter((v, i, a) => a.indexOf(v) === i),
      });
    });

    app.listen(API_PORT, () => {
      console.log(`[API] Mock Kick Pusher injection API listening on port ${API_PORT}`);
    });
  }

  private handlePusherMessage(ws: WebSocket, clientState: PusherClientState, message: string): void {
    try {
      const msg = JSON.parse(message);

      if (msg.event === 'pusher:subscribe') {
        const data = JSON.parse(msg.data);
        const channel = data.channel;

        if (!clientState.subscribedChannels.includes(channel)) {
          clientState.subscribedChannels.push(channel);
          console.log(`[Pusher] Client ${clientState.socketId} subscribed to ${channel}`);

          // Send subscription succeeded
          ws.send(
            JSON.stringify({
              event: 'pusher_internal:subscription_succeeded',
              channel,
              data: JSON.stringify({}),
            }),
          );
        }
      } else if (msg.event === 'pusher:unsubscribe') {
        const data = JSON.parse(msg.data);
        const channel = data.channel;

        const idx = clientState.subscribedChannels.indexOf(channel);
        if (idx !== -1) {
          clientState.subscribedChannels.splice(idx, 1);
          console.log(`[Pusher] Client ${clientState.socketId} unsubscribed from ${channel}`);
        }
      }
    } catch (err) {
      console.error('[Pusher] Error parsing message:', err);
    }
  }

  private injectMessage(chatroomId: string, username: string, message: string, senderData?: any): void {
    const channel = `chatrooms.${chatroomId}.v2`;
    const eventData = {
      id: Date.now().toString(),
      content: message,
      sender: {
        id: Math.floor(Math.random() * 1000000),
        slug: username,
        username,
        identity: {
          color: '#' + Math.floor(Math.random() * 16777215).toString(16),
          badges: [],
          ...senderData?.identity,
        },
        ...senderData,
      },
      created_at: new Date().toISOString(),
    };

    const ircMessage = {
      event: 'App\\Events\\ChatMessageEvent',
      channel,
      data: JSON.stringify(eventData),
    };

    // Send to all subscribed clients
    this.pusherClients.forEach((clientState, ws) => {
      if (clientState.subscribedChannels.includes(channel)) {
        ws.send(JSON.stringify(ircMessage));
      }
    });
  }

  private injectSubscription(chatroomId: string, username: string, months: number): void {
    const channel = `chatrooms.${chatroomId}.v2`;
    const eventData = {
      id: Date.now().toString(),
      type: 'subscription',
      sender: {
        id: Math.floor(Math.random() * 1000000),
        slug: username,
        username,
      },
      subscription_tier: 'tier1',
      months,
      created_at: new Date().toISOString(),
    };

    const event = {
      event: 'App\\Events\\SubscriptionEvent',
      channel,
      data: JSON.stringify(eventData),
    };

    this.pusherClients.forEach((clientState, ws) => {
      if (clientState.subscribedChannels.includes(channel)) {
        ws.send(JSON.stringify(event));
      }
    });
  }

  private injectBan(chatroomId: string, username: string, reason: string): void {
    const channel = `chatrooms.${chatroomId}.v2`;
    const eventData = {
      id: Date.now().toString(),
      type: 'ban',
      username,
      reason,
      created_at: new Date().toISOString(),
    };

    const event = {
      event: 'App\\Events\\BanEvent',
      channel,
      data: JSON.stringify(eventData),
    };

    this.pusherClients.forEach((clientState, ws) => {
      if (clientState.subscribedChannels.includes(channel)) {
        ws.send(JSON.stringify(event));
      }
    });
  }

  private generateSocketId(): string {
    const high = Math.floor(Math.random() * 1000000);
    const low = Math.floor(Math.random() * 1000000);
    return `${high}.${low}`;
  }

  private handleClientDisconnect(ws: WebSocket): void {
    const clientState = this.pusherClients.get(ws);
    if (clientState) {
      console.log(`[Pusher] Client ${clientState.socketId} disconnected`);
      this.pusherClients.delete(ws);
    }
  }
}

// Start the server
const server = new KickPusherMockServer();
server.start();

console.log('[Server] Kick Pusher Mock Server initialized');
