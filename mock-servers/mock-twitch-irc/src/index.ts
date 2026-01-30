import WebSocket, { WebSocketServer } from 'ws';
import http from 'http';
import express from 'express';
import cors from 'cors';
import { IRCProtocolHandler } from './irc-protocol';
import { InjectionAPI } from './injection-api';

const IRC_PORT = parseInt(process.env.IRC_PORT || '9001', 10);
const API_PORT = parseInt(process.env.API_PORT || '9100', 10);

class TwitchIRCMockServer {
  private ircWss: WebSocketServer;
  private ircClients: Map<WebSocket, IRCClientState> = new Map();
  private protocolHandler: IRCProtocolHandler;
  private injectionAPI: InjectionAPI;

  constructor() {
    this.protocolHandler = new IRCProtocolHandler();
    this.injectionAPI = new InjectionAPI();
  }

  start(): void {
    // IRC WebSocket Server
    const ircServer = http.createServer();
    this.ircWss = new WebSocketServer({ server: ircServer, perMessageDeflate: false });

    this.ircWss.on('connection', (ws) => {
      console.log('[IRC] New client connected');
      const clientState: IRCClientState = {
        nick: null,
        subscribedChannels: [],
        authState: 'waiting_pass',
      };
      this.ircClients.set(ws, clientState);

      ws.on('message', (data) => this.handleIRCMessage(ws, clientState, data.toString()));
      ws.on('close', () => this.handleClientDisconnect(ws));
      ws.on('error', (err) => console.error('[IRC] WebSocket error:', err));
    });

    ircServer.listen(IRC_PORT, () => {
      console.log(`[IRC] Mock Twitch IRC server listening on port ${IRC_PORT}`);
    });

    // Injection API Server
    const app = express();
    app.use(cors());
    app.use(express.json());

    app.post('/inject/message', (req, res) => {
      const { channel, username, message, badges, color, emotes } = req.body;
      console.log(`[Injection] Injecting message to #${channel}: ${username} -> ${message}`);
      this.injectMessage(channel, username, message, { badges, color, emotes });
      res.json({ success: true, injected: 1 });
    });

    app.post('/inject/sub', (req, res) => {
      const { channel, username, subType, duration } = req.body;
      console.log(`[Injection] Injecting subscription to #${channel}: ${username} (${subType})`);
      this.injectSubscription(channel, username, subType || 'tier1', duration || 1);
      res.json({ success: true, injected: 1 });
    });

    app.post('/inject/timeout', (req, res) => {
      const { channel, username, duration } = req.body;
      console.log(`[Injection] Injecting timeout to #${channel}: ${username} (${duration}s)`);
      this.injectTimeout(channel, username, duration || 300);
      res.json({ success: true, injected: 1 });
    });

    app.get('/status', (req, res) => {
      res.json({
        status: 'running',
        connectedClients: this.ircClients.size,
        channels: Array.from(this.ircClients.values())
          .flatMap(c => c.subscribedChannels)
          .filter((v, i, a) => a.indexOf(v) === i),
      });
    });

    app.listen(API_PORT, () => {
      console.log(`[API] Mock Twitch IRC injection API listening on port ${API_PORT}`);
    });
  }

  private handleIRCMessage(ws: WebSocket, clientState: IRCClientState, message: string): void {
    const lines = message.split('\r\n').filter(l => l.trim());
    for (const line of lines) {
      this.protocolHandler.handleCommand(line, (response) => {
        this.handleIRCCommand(ws, clientState, response);
      });
    }
  }

  private handleIRCCommand(
    ws: WebSocket,
    clientState: IRCClientState,
    command: IRCCommand,
  ): void {
    switch (command.type) {
      case 'CAP':
        // Client requests capabilities
        ws.send(
          `:tmi.twitch.tv CAP * ACK :twitch.tv/membership twitch.tv/tags twitch.tv/commands\r\n`,
        );
        clientState.authState = 'waiting_pass';
        break;

      case 'PASS':
        // Client provides OAuth token
        if (command.args[0]?.startsWith('oauth:')) {
          clientState.authState = 'waiting_nick';
          console.log('[IRC] Client authenticated with OAuth token');
        }
        break;

      case 'NICK':
        // Client provides nickname
        const nick = command.args[0];
        clientState.nick = nick;
        clientState.authState = 'waiting_join';
        ws.send(`:tmi.twitch.tv 001 ${nick} :Welcome to Twitch IRC\r\n`);
        ws.send(`:tmi.twitch.tv 002 ${nick} :Your host is tmi.twitch.tv\r\n`);
        ws.send(`:tmi.twitch.tv 003 ${nick} :This server was created 2024-01-01\r\n`);
        ws.send(`:tmi.twitch.tv 004 ${nick} :tmi.twitch.tv 0.0.1 w n\r\n`);
        console.log(`[IRC] Client identified as ${nick}`);
        break;

      case 'JOIN':
        // Client joins a channel
        const channel = command.args[0].toLowerCase();
        if (!clientState.subscribedChannels.includes(channel)) {
          clientState.subscribedChannels.push(channel);
          ws.send(`:${clientState.nick}!${clientState.nick}@${clientState.nick}.tmi.twitch.tv JOIN ${channel}\r\n`);
          console.log(`[IRC] Client ${clientState.nick} joined ${channel}`);
        }
        break;

      case 'PRIVMSG':
        // Client sends a message (echo it back for testing)
        const text = command.args[command.args.length - 1];
        const targetChannel = command.args[0];
        console.log(`[IRC] ${clientState.nick} -> ${targetChannel}: ${text}`);
        break;

      case 'PING':
        // Respond to PING
        ws.send(`PONG :tmi.twitch.tv\r\n`);
        break;

      case 'PONG':
        // Acknowledge PONG
        break;
    }
  }

  private injectMessage(
    channel: string,
    username: string,
    message: string,
    opts?: { badges?: string[]; color?: string; emotes?: any[] },
  ): void {
    const ch = `#${channel.toLowerCase()}`;
    let tags = '';

    if (opts?.badges) {
      const badgeParts = opts.badges.map(b => `${b}=1`).join(',');
      tags += `badges=${badgeParts};`;
    }

    if (opts?.color) {
      tags += `color=${opts.color};`;
    }

    if (opts?.emotes) {
      const emoteParts = opts.emotes.map((e: any) => `${e.id}:${e.start}-${e.end}`).join('/');
      tags += `emotes=${emoteParts};`;
    }

    tags += `id=${Date.now()};`;
    tags += `tmi-sent-ts=${Date.now()};`;
    tags += `user-id=${Math.floor(Math.random() * 1000000)};`;
    tags += `display-name=${username};`;

    const ircMessage = `@${tags} :${username}!${username}@${username}.tmi.twitch.tv PRIVMSG ${ch} :${message}\r\n`;

    // Send to all connected clients subscribed to this channel
    this.ircClients.forEach((clientState, ws) => {
      if (clientState.subscribedChannels.includes(ch)) {
        ws.send(ircMessage);
      }
    });
  }

  private injectSubscription(
    channel: string,
    username: string,
    subType: string,
    duration: number,
  ): void {
    const ch = `#${channel.toLowerCase()}`;
    const msgId = `${Date.now()}`;
    const tags = `@badge-info=subscriber/${duration};badges=subscriber/${duration};display-name=${username};id=${msgId};login=${username};system=false;user-id=${Math.floor(Math.random() * 1000000)};`;

    const message = `${username} just subscribed with Prime Gaming!`;
    const ircMessage = `${tags} :tmi.twitch.tv USERNOTICE ${ch} :${message}\r\n`;

    this.ircClients.forEach((clientState, ws) => {
      if (clientState.subscribedChannels.includes(ch)) {
        ws.send(ircMessage);
      }
    });
  }

  private injectTimeout(channel: string, username: string, duration: number): void {
    const ch = `#${channel.toLowerCase()}`;
    const ircMessage = `@ban-duration=${duration};ban-reason=;room-id=${Date.now()};target-user-id=${Math.floor(Math.random() * 1000000)};tmi-sent-ts=${Date.now()} :tmi.twitch.tv CLEARCHAT ${ch} :${username}\r\n`;

    this.ircClients.forEach((clientState, ws) => {
      if (clientState.subscribedChannels.includes(ch)) {
        ws.send(ircMessage);
      }
    });
  }

  private handleClientDisconnect(ws: WebSocket): void {
    const clientState = this.ircClients.get(ws);
    if (clientState) {
      console.log(`[IRC] Client ${clientState.nick} disconnected`);
      this.ircClients.delete(ws);
    }
  }
}

interface IRCClientState {
  nick: string | null;
  subscribedChannels: string[];
  authState: 'waiting_pass' | 'waiting_nick' | 'waiting_join' | 'authenticated';
}

interface IRCCommand {
  type: string;
  args: string[];
}

// Start the server
const server = new TwitchIRCMockServer();
server.start();

console.log('[Server] Twitch IRC Mock Server initialized');
