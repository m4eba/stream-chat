require('dotenv').config();
const express = require('express');
const cors = require('cors');
const fetch = require('node-fetch');
const crypto = require('crypto');

// Prevent crashes from unhandled errors
process.on('uncaughtException', (err) => {
    console.error('Uncaught Exception:', err);
});
process.on('unhandledRejection', (reason, promise) => {
    console.error('Unhandled Rejection at:', promise, 'reason:', reason);
});

const app = express();
app.use(cors());
app.use(express.json());

// Logging helper
function log(level, msg, data = null) {
    const timestamp = new Date().toISOString();
    const prefix = `[${timestamp}] [${level.toUpperCase()}]`;
    if (data) {
        console.log(`${prefix} ${msg}`, typeof data === 'object' ? JSON.stringify(data) : data);
    } else {
        console.log(`${prefix} ${msg}`);
    }
}

// Request logging middleware
app.use((req, res, next) => {
    const start = Date.now();
    log('info', `--> ${req.method} ${req.path}`);

    res.on('finish', () => {
        const duration = Date.now() - start;
        log('info', `<-- ${req.method} ${req.path} ${res.statusCode} (${duration}ms)`);
    });

    next();
});

const PORT = process.env.PORT || 8688;
const CLIENT_ID = process.env.TWITCH_CLIENT_ID;
const CLIENT_SECRET = process.env.TWITCH_CLIENT_SECRET;
const REDIRECT_URI = `http://localhost:${PORT}/callback`;

// Kick OAuth configuration
const KICK_CLIENT_ID = process.env.KICK_CLIENT_ID;
const KICK_CLIENT_SECRET = process.env.KICK_CLIENT_SECRET;
const KICK_REDIRECT_URI = `http://localhost:${PORT}/kick/callback`;

// App access token management
let appAccessToken = null;
let tokenExpiresAt = null;

// Badge cache with TTL
const badgeCache = new Map();
const CACHE_TTL = 60 * 60 * 1000; // 1 hour in ms

// Pending OAuth sessions: state -> {data, timestamp}
const pendingOAuth = new Map();

// Clean up old OAuth sessions every 5 minutes
setInterval(() => {
    const now = Date.now();
    for (const [state, entry] of pendingOAuth.entries()) {
        if (now - entry.timestamp > 10 * 60 * 1000) { // 10 minutes
            pendingOAuth.delete(state);
        }
    }
}, 5 * 60 * 1000);

// ============================================
// Helper Functions
// ============================================

function generateState() {
    return crypto.randomBytes(32).toString('hex');
}

// PKCE helpers for Kick OAuth 2.1
function generateCodeVerifier() {
    return crypto.randomBytes(32).toString('base64url');
}

function generateCodeChallenge(verifier) {
    return crypto.createHash('sha256').update(verifier).digest('base64url');
}

async function getAppAccessToken() {
    // Return cached token if still valid (with 5 minute buffer)
    if (appAccessToken && tokenExpiresAt && Date.now() < tokenExpiresAt - 5 * 60 * 1000) {
        const remaining = Math.round((tokenExpiresAt - Date.now()) / 1000);
        log('debug', `Using cached app token (expires in ${remaining}s)`);
        return appAccessToken;
    }

    log('info', 'Requesting new app access token from Twitch...');
    const response = await fetch('https://id.twitch.tv/oauth2/token', {
        method: 'POST',
        headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
        body: new URLSearchParams({
            client_id: CLIENT_ID,
            client_secret: CLIENT_SECRET,
            grant_type: 'client_credentials'
        })
    });

    if (!response.ok) {
        const text = await response.text();
        log('error', `Failed to get app access token: ${response.status}`, text);
        throw new Error(`Failed to get app access token: ${response.status} - ${text}`);
    }

    const data = await response.json();
    appAccessToken = data.access_token;
    tokenExpiresAt = Date.now() + data.expires_in * 1000;

    log('info', `Got new app access token, expires in ${data.expires_in} seconds`);
    return appAccessToken;
}

async function twitchApiGet(endpoint, params = {}) {
    const token = await getAppAccessToken();
    const url = new URL(`https://api.twitch.tv/helix${endpoint}`);

    for (const [key, value] of Object.entries(params)) {
        if (Array.isArray(value)) {
            value.forEach(v => url.searchParams.append(key, v));
        } else {
            url.searchParams.set(key, value);
        }
    }

    log('debug', `Twitch API: GET ${endpoint}`, Object.keys(params).length > 0 ? params : undefined);

    const response = await fetch(url.toString(), {
        headers: {
            'Authorization': `Bearer ${token}`,
            'Client-Id': CLIENT_ID
        }
    });

    if (!response.ok) {
        const text = await response.text();
        log('error', `Twitch API error: ${response.status} for ${endpoint}`, text);
        // If unauthorized, invalidate cached token
        if (response.status === 401) {
            log('warn', 'App token rejected (401), clearing cached token');
            appAccessToken = null;
            tokenExpiresAt = null;
        }
        throw new Error(`Twitch API error: ${response.status} - ${text}`);
    }

    return response.json();
}

function getCached(key) {
    const entry = badgeCache.get(key);
    if (!entry) return null;
    if (Date.now() > entry.expiresAt) {
        badgeCache.delete(key);
        return null;
    }
    return entry.value;
}

function setCache(key, value) {
    badgeCache.set(key, {
        value,
        expiresAt: Date.now() + CACHE_TTL
    });
}

function parseBadgeResponse(data) {
    const badges = data.data || [];
    const badgeMap = {};

    for (const badge of badges) {
        const setId = badge.set_id;
        for (const version of badge.versions) {
            const versionId = version.id;
            badgeMap[`${setId}/${versionId}`] = version.image_url_1x;
        }
    }

    return badgeMap;
}

function buildCallbackHtml(success, message) {
    const color = success ? '#53FC18' : '#FF5555';
    const icon = success ? '\u2713' : '\u2717';
    return `<!DOCTYPE html>
<html>
<head>
  <title>Stream Chat - ${success ? 'Success' : 'Error'}</title>
  <style>
    body {
      font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, sans-serif;
      background: #1a1a2e;
      color: #eee;
      display: flex;
      justify-content: center;
      align-items: center;
      height: 100vh;
      margin: 0;
    }
    .container {
      text-align: center;
      padding: 40px;
      background: #16213e;
      border-radius: 12px;
      box-shadow: 0 4px 20px rgba(0,0,0,0.3);
    }
    .icon {
      font-size: 64px;
      color: ${color};
      margin-bottom: 20px;
    }
    .message {
      font-size: 18px;
      color: #ccc;
    }
  </style>
</head>
<body>
  <div class="container">
    <div class="icon">${icon}</div>
    <div class="message">${message}</div>
  </div>
</body>
</html>`;
}

// ============================================
// Routes
// ============================================

// Health check with detailed status
app.get('/health', (req, res) => {
    const now = Date.now();
    const appTokenStatus = appAccessToken
        ? (tokenExpiresAt > now ? 'valid' : 'expired')
        : 'none';
    const appTokenExpiresIn = tokenExpiresAt ? Math.round((tokenExpiresAt - now) / 1000) : null;

    res.json({
        status: 'ok',
        timestamp: new Date().toISOString(),
        uptime: Math.round(process.uptime()),
        appToken: {
            status: appTokenStatus,
            expiresIn: appTokenExpiresIn
        },
        pendingOAuthSessions: pendingOAuth.size,
        badgeCacheSize: badgeCache.size
    });
});

// Get OAuth authorization URL
app.get('/twitch/auth/url', (req, res) => {
    try {
        const state = generateState();
        pendingOAuth.set(state, { data: null, timestamp: Date.now() });

        const scopes = ['chat:read', 'chat:edit', 'user:read:email'];
        const url = new URL('https://id.twitch.tv/oauth2/authorize');
        url.searchParams.set('client_id', CLIENT_ID);
        url.searchParams.set('redirect_uri', REDIRECT_URI);
        url.searchParams.set('response_type', 'code');
        url.searchParams.set('scope', scopes.join(' '));
        url.searchParams.set('state', state);

        res.json({ url: url.toString(), state });
    } catch (e) {
        console.error('Error generating auth URL:', e);
        res.status(500).json({ error: e.message });
    }
});

// OAuth callback handler
app.get('/callback', async (req, res) => {
    try {
        const { code, state, error, error_description } = req.query;

        if (error) {
            return res.send(buildCallbackHtml(false, error_description || error));
        }

        if (!code || !state) {
            return res.status(400).send(buildCallbackHtml(false, 'Missing code or state parameter'));
        }

        if (!pendingOAuth.has(state)) {
            return res.status(400).send(buildCallbackHtml(false, 'Invalid or expired OAuth state'));
        }

        // Exchange code for tokens
        const tokenResponse = await fetch('https://id.twitch.tv/oauth2/token', {
            method: 'POST',
            headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
            body: new URLSearchParams({
                client_id: CLIENT_ID,
                client_secret: CLIENT_SECRET,
                code,
                grant_type: 'authorization_code',
                redirect_uri: REDIRECT_URI
            })
        });

        if (!tokenResponse.ok) {
            throw new Error('Failed to exchange code for tokens');
        }

        const tokenData = await tokenResponse.json();
        const accessToken = tokenData.access_token;
        const refreshToken = tokenData.refresh_token;
        const expiresIn = tokenData.expires_in;

        // Fetch user info
        const userResponse = await fetch('https://api.twitch.tv/helix/users', {
            headers: {
                'Authorization': `Bearer ${accessToken}`,
                'Client-Id': CLIENT_ID
            }
        });

        if (!userResponse.ok) {
            throw new Error('Failed to fetch user info');
        }

        const userData = await userResponse.json();
        const users = userData.data || [];
        if (users.length === 0) {
            throw new Error('No user data returned');
        }

        const user = users[0];
        const result = {
            user_id: user.id,
            login: user.login,
            display_name: user.display_name,
            profile_image_url: user.profile_image_url,
            access_token: accessToken,
            refresh_token: refreshToken,
            expires_in: expiresIn
        };

        // Store result for polling
        pendingOAuth.set(state, { data: result, timestamp: Date.now() });

        res.send(buildCallbackHtml(true, 'Successfully connected! You can close this window.'));
    } catch (e) {
        console.error('Error handling OAuth callback:', e);
        res.send(buildCallbackHtml(false, `Authentication failed: ${e.message}`));
    }
});

// Check OAuth status by state
app.get('/twitch/auth/status/:state', (req, res) => {
    try {
        const { state } = req.params;

        if (!pendingOAuth.has(state)) {
            return res.status(404).json({ error: 'Invalid or expired OAuth state' });
        }

        const entry = pendingOAuth.get(state);
        if (entry.data === null) {
            return res.json({ status: 'pending' });
        }

        res.json({ status: 'complete', data: entry.data });
    } catch (e) {
        console.error('Error checking OAuth status:', e);
        res.status(500).json({ error: e.message });
    }
});

// Refresh user access token
app.post('/twitch/auth/refresh', async (req, res) => {
    try {
        const { refresh_token } = req.body;

        if (!refresh_token) {
            log('warn', 'Token refresh request missing refresh_token');
            return res.status(400).json({ error: 'Missing refresh_token' });
        }

        log('info', 'Refreshing user access token...', { token_prefix: refresh_token.substring(0, 10) + '...' });

        const tokenResponse = await fetch('https://id.twitch.tv/oauth2/token', {
            method: 'POST',
            headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
            body: new URLSearchParams({
                client_id: CLIENT_ID,
                client_secret: CLIENT_SECRET,
                refresh_token: refresh_token,
                grant_type: 'refresh_token'
            })
        });

        const tokenData = await tokenResponse.json();

        if (!tokenResponse.ok) {
            log('error', `User token refresh failed: ${tokenResponse.status}`, {
                error: tokenData.error,
                message: tokenData.message,
                status: tokenData.status
            });
            return res.status(tokenResponse.status).json({
                error: tokenData.message || tokenData.error || 'Token refresh failed',
                status: tokenData.status
            });
        }

        log('info', `User token refreshed successfully, expires in ${tokenData.expires_in}s`);
        res.json({
            access_token: tokenData.access_token,
            refresh_token: tokenData.refresh_token,
            expires_in: tokenData.expires_in
        });
    } catch (e) {
        console.error('Error refreshing token:', e);
        res.status(500).json({ error: e.message });
    }
});

// Get global badges
app.get('/twitch/badges/global', async (req, res) => {
    try {
        const cacheKey = 'global';
        let badges = getCached(cacheKey);

        if (!badges) {
            console.log('Cache miss for global badges, fetching from Twitch...');
            const data = await twitchApiGet('/chat/badges/global');
            badges = parseBadgeResponse(data);
            setCache(cacheKey, badges);
            console.log(`Cached ${Object.keys(badges).length} global badges`);
        } else {
            console.log(`Cache hit for global badges (${Object.keys(badges).length} badges)`);
        }

        res.set('Cache-Control', 'public, max-age=3600');
        res.json(badges);
    } catch (e) {
        console.error('Error fetching global badges:', e);
        res.status(500).json({ error: e.message });
    }
});

// Get channel badges by channel name
app.get('/twitch/badges/channel/:channelName', async (req, res) => {
    try {
        const { channelName } = req.params;

        // First, look up the broadcaster ID
        const userData = await twitchApiGet('/users', { login: channelName.toLowerCase() });
        const users = userData.data || [];

        if (users.length === 0) {
            return res.status(404).json({ error: `Channel not found: ${channelName}` });
        }

        const broadcasterId = users[0].id;
        return getChannelBadgesById(broadcasterId, res);
    } catch (e) {
        console.error(`Error fetching channel badges for ${req.params.channelName}:`, e);
        res.status(500).json({ error: e.message });
    }
});

// Get channel badges by broadcaster ID
app.get('/twitch/badges/channel/id/:broadcasterId', async (req, res) => {
    try {
        const { broadcasterId } = req.params;
        return getChannelBadgesById(broadcasterId, res);
    } catch (e) {
        console.error(`Error fetching channel badges for ID ${req.params.broadcasterId}:`, e);
        res.status(500).json({ error: e.message });
    }
});

async function getChannelBadgesById(broadcasterId, res) {
    const cacheKey = `channel:${broadcasterId}`;
    let badges = getCached(cacheKey);

    if (!badges) {
        console.log(`Cache miss for channel ${broadcasterId} badges, fetching from Twitch...`);
        const data = await twitchApiGet('/chat/badges', { broadcaster_id: broadcasterId });
        badges = parseBadgeResponse(data);
        setCache(cacheKey, badges);
        console.log(`Cached ${Object.keys(badges).length} channel badges for ${broadcasterId}`);
    } else {
        console.log(`Cache hit for channel ${broadcasterId} badges (${Object.keys(badges).length} badges)`);
    }

    res.set('Cache-Control', 'public, max-age=3600');
    res.json(badges);
}

// Get global emotes
app.get('/twitch/emotes/global', async (req, res) => {
    try {
        const cacheKey = 'emotes_global';
        let emotes = getCached(cacheKey);

        if (!emotes) {
            console.log('Cache miss for global emotes, fetching from Twitch...');
            const data = await twitchApiGet('/chat/emotes/global');
            emotes = data.data || [];
            setCache(cacheKey, emotes);
            console.log(`Cached ${emotes.length} global emotes`);
        } else {
            console.log(`Cache hit for global emotes (${emotes.length} emotes)`);
        }

        res.set('Cache-Control', 'public, max-age=3600');
        res.json({ data: emotes });
    } catch (e) {
        console.error('Error fetching global emotes:', e);
        res.status(500).json({ error: e.message });
    }
});

// Get channel emotes by broadcaster ID
app.get('/twitch/emotes/channel/:broadcasterId', async (req, res) => {
    try {
        const { broadcasterId } = req.params;
        const cacheKey = `emotes_channel_${broadcasterId}`;
        let emotes = getCached(cacheKey);

        if (!emotes) {
            console.log(`Cache miss for channel ${broadcasterId} emotes, fetching from Twitch...`);
            const data = await twitchApiGet('/chat/emotes', { broadcaster_id: broadcasterId });
            emotes = data.data || [];
            setCache(cacheKey, emotes);
            console.log(`Cached ${emotes.length} channel emotes for ${broadcasterId}`);
        } else {
            console.log(`Cache hit for channel ${broadcasterId} emotes (${emotes.length} emotes)`);
        }

        res.set('Cache-Control', 'public, max-age=3600');
        res.json({ data: emotes });
    } catch (e) {
        console.error(`Error fetching channel emotes for ${req.params.broadcasterId}:`, e);
        res.status(500).json({ error: e.message });
    }
});

// User lookup by username
app.get('/twitch/users/:username', async (req, res) => {
    try {
        const { username } = req.params;
        const data = await twitchApiGet('/users', { login: username.toLowerCase() });
        const users = data.data || [];

        if (users.length === 0) {
            return res.status(404).json({ error: `User not found: ${username}` });
        }

        const user = users[0];
        res.set('Cache-Control', 'public, max-age=86400');
        res.json({
            id: user.id,
            login: user.login,
            display_name: user.display_name,
            profile_image_url: user.profile_image_url,
            created_at: user.created_at,
            description: user.description,
            broadcaster_type: user.broadcaster_type
        });
    } catch (e) {
        console.error(`Error looking up user ${req.params.username}:`, e);
        res.status(500).json({ error: e.message });
    }
});

// User lookup by ID
app.get('/twitch/users/id/:userId', async (req, res) => {
    try {
        const { userId } = req.params;
        const data = await twitchApiGet('/users', { id: userId });
        const users = data.data || [];

        if (users.length === 0) {
            return res.status(404).json({ error: `User not found: ${userId}` });
        }

        const user = users[0];
        res.set('Cache-Control', 'public, max-age=3600');
        res.json({
            id: user.id,
            login: user.login,
            display_name: user.display_name,
            profile_image_url: user.profile_image_url,
            created_at: user.created_at,
            description: user.description,
            broadcaster_type: user.broadcaster_type
        });
    } catch (e) {
        console.error(`Error looking up user by ID ${req.params.userId}:`, e);
        res.status(500).json({ error: e.message });
    }
});

// Get streams for multiple logins
app.get('/twitch/streams', async (req, res) => {
    try {
        const loginsParam = req.query.logins;
        if (!loginsParam) {
            return res.status(400).json({ error: 'Missing required parameter: logins' });
        }

        const logins = loginsParam.split(',').map(l => l.trim()).filter(l => l.length > 0);
        if (logins.length === 0) {
            return res.status(400).json({ error: 'No valid logins provided' });
        }

        console.log(`Fetching streams for: ${logins.join(', ')}`);
        const data = await twitchApiGet('/streams', { user_login: logins });
        const streams = data.data || [];

        // Build response with only live streams
        const liveStreams = {};
        for (const stream of streams) {
            const login = stream.user_login.toLowerCase();
            liveStreams[login] = {
                id: stream.id,
                user_id: stream.user_id,
                user_login: stream.user_login,
                user_name: stream.user_name,
                game_id: stream.game_id,
                game_name: stream.game_name,
                title: stream.title,
                viewer_count: stream.viewer_count,
                started_at: stream.started_at,
                thumbnail_url: stream.thumbnail_url
            };
        }

        console.log(`Found ${Object.keys(liveStreams).length} live streams out of ${logins.length} channels`);

        res.set('Cache-Control', 'no-cache');
        res.json({ streams: liveStreams });
    } catch (e) {
        console.error('Error fetching streams:', e);
        res.status(500).json({ error: e.message });
    }
});

// Get stream thumbnail
app.get('/twitch/thumbnail/:channelName', async (req, res) => {
    try {
        const { channelName } = req.params;
        const width = req.query.width || '440';
        const height = req.query.height || '248';

        const data = await twitchApiGet('/streams', { user_login: channelName.toLowerCase() });
        const streams = data.data || [];

        if (streams.length === 0) {
            return res.status(404).json({ error: 'Stream not live or not found' });
        }

        const stream = streams[0];
        const thumbnailUrl = stream.thumbnail_url
            ? stream.thumbnail_url.replace('{width}', width).replace('{height}', height)
            : null;

        if (!thumbnailUrl) {
            return res.status(404).json({ error: 'No thumbnail available' });
        }

        res.set('Cache-Control', 'public, max-age=60');
        res.json({
            thumbnail_url: thumbnailUrl,
            user_login: stream.user_login,
            user_name: stream.user_name,
            title: stream.title,
            game_name: stream.game_name,
            viewer_count: stream.viewer_count
        });
    } catch (e) {
        console.error(`Error fetching thumbnail for ${req.params.channelName}:`, e);
        res.status(500).json({ error: e.message });
    }
});

// ============================================
// Kick Routes
// ============================================

// Kick app access token management
let kickAppAccessToken = null;
let kickTokenExpiresAt = null;

async function getKickAppAccessToken() {
    if (kickAppAccessToken && kickTokenExpiresAt && Date.now() < kickTokenExpiresAt - 5 * 60 * 1000) {
        return kickAppAccessToken;
    }

    const response = await fetch('https://id.kick.com/oauth/token', {
        method: 'POST',
        headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
        body: new URLSearchParams({
            client_id: KICK_CLIENT_ID,
            client_secret: KICK_CLIENT_SECRET,
            grant_type: 'client_credentials'
        })
    });

    if (!response.ok) {
        const text = await response.text();
        throw new Error(`Failed to get Kick app access token: ${response.status} - ${text}`);
    }

    const data = await response.json();
    kickAppAccessToken = data.access_token;
    kickTokenExpiresAt = Date.now() + data.expires_in * 1000;

    console.log(`Got new Kick app access token, expires in ${data.expires_in} seconds`);
    return kickAppAccessToken;
}

async function kickApiGet(endpoint, params = {}, userToken = null) {
    const token = userToken || await getKickAppAccessToken();
    const url = new URL(`https://api.kick.com/public/v1${endpoint}`);

    for (const [key, value] of Object.entries(params)) {
        if (Array.isArray(value)) {
            value.forEach(v => url.searchParams.append(key, v));
        } else {
            url.searchParams.set(key, value);
        }
    }

    const response = await fetch(url.toString(), {
        headers: {
            'Authorization': `Bearer ${token}`,
            'Content-Type': 'application/json'
        }
    });

    if (!response.ok) {
        const text = await response.text();
        throw new Error(`Kick API error: ${response.status} - ${text}`);
    }

    return response.json();
}

// Get Kick OAuth authorization URL
app.get('/kick/auth/url', (req, res) => {
    try {
        if (!KICK_CLIENT_ID || !KICK_CLIENT_SECRET) {
            return res.status(500).json({ error: 'Kick OAuth not configured' });
        }

        const state = generateState();
        const codeVerifier = generateCodeVerifier();
        const codeChallenge = generateCodeChallenge(codeVerifier);

        pendingOAuth.set(state, {
            data: null,
            timestamp: Date.now(),
            platform: 'kick',
            codeVerifier: codeVerifier
        });

        const scopes = ['user:read', 'channel:read', 'chat:write'];
        const url = new URL('https://id.kick.com/oauth/authorize');
        url.searchParams.set('client_id', KICK_CLIENT_ID);
        url.searchParams.set('redirect_uri', KICK_REDIRECT_URI);
        url.searchParams.set('response_type', 'code');
        url.searchParams.set('scope', scopes.join(' '));
        url.searchParams.set('state', state);
        url.searchParams.set('code_challenge', codeChallenge);
        url.searchParams.set('code_challenge_method', 'S256');

        res.json({ url: url.toString(), state });
    } catch (e) {
        console.error('Error generating Kick auth URL:', e);
        res.status(500).json({ error: e.message });
    }
});

// Kick OAuth callback handler
app.get('/kick/callback', async (req, res) => {
    try {
        const { code, state, error, error_description } = req.query;

        if (error) {
            return res.send(buildCallbackHtml(false, error_description || error));
        }

        if (!code || !state) {
            return res.status(400).send(buildCallbackHtml(false, 'Missing code or state parameter'));
        }

        const entry = pendingOAuth.get(state);
        if (!entry || entry.platform !== 'kick') {
            return res.status(400).send(buildCallbackHtml(false, 'Invalid or expired OAuth state'));
        }

        const codeVerifier = entry.codeVerifier;

        // Exchange code for tokens
        const tokenResponse = await fetch('https://id.kick.com/oauth/token', {
            method: 'POST',
            headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
            body: new URLSearchParams({
                client_id: KICK_CLIENT_ID,
                client_secret: KICK_CLIENT_SECRET,
                code,
                grant_type: 'authorization_code',
                redirect_uri: KICK_REDIRECT_URI,
                code_verifier: codeVerifier
            })
        });

        if (!tokenResponse.ok) {
            const errText = await tokenResponse.text();
            console.error('Kick token exchange failed:', errText);
            throw new Error('Failed to exchange code for tokens');
        }

        const tokenData = await tokenResponse.json();
        const accessToken = tokenData.access_token;
        const refreshToken = tokenData.refresh_token;
        const expiresIn = tokenData.expires_in;

        console.log('Kick token response:', JSON.stringify(tokenData, null, 2));

        // Try to decode the JWT token to get user info
        let user = {};
        try {
            // JWT is base64 encoded: header.payload.signature
            const parts = accessToken.split('.');
            if (parts.length === 3) {
                const payload = JSON.parse(Buffer.from(parts[1], 'base64url').toString());
                console.log('Kick JWT payload:', JSON.stringify(payload, null, 2));
                user = {
                    id: payload.sub || payload.user_id,
                    username: payload.username || payload.name,
                    slug: payload.slug || payload.username,
                    profile_pic: payload.profile_pic || payload.profile_picture
                };
            }
        } catch (jwtErr) {
            console.log('Could not decode JWT:', jwtErr.message);
        }

        // If JWT didn't have user info, try the /user endpoint
        if (!user.id) {
            const userResponse = await fetch('https://api.kick.com/public/v1/user', {
                headers: {
                    'Authorization': `Bearer ${accessToken}`,
                    'Content-Type': 'application/json'
                }
            });

            if (userResponse.ok) {
                const userData = await userResponse.json();
                console.log('Kick /user response:', JSON.stringify(userData, null, 2));
                user = userData.data || userData;
            } else {
                const errText = await userResponse.text();
                console.log('Kick /user failed:', errText);

                // Try /users endpoint
                const usersResponse = await fetch('https://api.kick.com/public/v1/users', {
                    headers: {
                        'Authorization': `Bearer ${accessToken}`,
                        'Content-Type': 'application/json'
                    }
                });

                if (usersResponse.ok) {
                    const usersData = await usersResponse.json();
                    console.log('Kick /users response:', JSON.stringify(usersData, null, 2));
                    user = usersData.data?.[0] || usersData[0] || usersData;
                } else {
                    console.log('Kick /users failed:', await usersResponse.text());
                }
            }
        }

        // Build result - use 'unknown' as fallback if we couldn't get user info
        const result = {
            user_id: String(user.user_id || user.id || 'unknown'),
            login: user.slug || user.username || 'unknown',
            display_name: user.name || user.username || 'Kick User',
            profile_image_url: user.profile_picture || user.profile_pic || '',
            access_token: accessToken,
            refresh_token: refreshToken,
            expires_in: expiresIn
        };

        console.log('Kick OAuth result:', JSON.stringify({ ...result, access_token: '***', refresh_token: '***' }, null, 2));

        // Store result for polling
        pendingOAuth.set(state, { data: result, timestamp: Date.now(), platform: 'kick' });

        res.send(buildCallbackHtml(true, 'Successfully connected to Kick! You can close this window.'));
    } catch (e) {
        console.error('Error handling Kick OAuth callback:', e);
        res.send(buildCallbackHtml(false, `Kick authentication failed: ${e.message}`));
    }
});

// Check Kick OAuth status by state
app.get('/kick/auth/status/:state', (req, res) => {
    try {
        const { state } = req.params;
        const entry = pendingOAuth.get(state);

        if (!entry || entry.platform !== 'kick') {
            return res.status(404).json({ error: 'Invalid or expired OAuth state' });
        }

        if (entry.data === null) {
            return res.json({ status: 'pending' });
        }

        res.json({ status: 'complete', data: entry.data });
    } catch (e) {
        console.error('Error checking Kick OAuth status:', e);
        res.status(500).json({ error: e.message });
    }
});

// Refresh Kick user access token
app.post('/kick/auth/refresh', async (req, res) => {
    try {
        const { refresh_token } = req.body;

        if (!refresh_token) {
            return res.status(400).json({ error: 'Missing refresh_token' });
        }

        console.log('Refreshing Kick user access token...');

        const tokenResponse = await fetch('https://id.kick.com/oauth/token', {
            method: 'POST',
            headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
            body: new URLSearchParams({
                client_id: KICK_CLIENT_ID,
                client_secret: KICK_CLIENT_SECRET,
                refresh_token: refresh_token,
                grant_type: 'refresh_token'
            })
        });

        const tokenData = await tokenResponse.json();

        if (!tokenResponse.ok) {
            console.error('Kick token refresh failed:', tokenData);
            return res.status(tokenResponse.status).json({
                error: tokenData.message || 'Token refresh failed',
                status: tokenData.status
            });
        }

        console.log('Kick token refreshed successfully');
        res.json({
            access_token: tokenData.access_token,
            refresh_token: tokenData.refresh_token,
            expires_in: tokenData.expires_in
        });
    } catch (e) {
        console.error('Error refreshing Kick token:', e);
        res.status(500).json({ error: e.message });
    }
});

// Get Kick user info by username/slug
app.get('/kick/users/:username', async (req, res) => {
    try {
        const { username } = req.params;
        const data = await kickApiGet('/channels', { slug: username.toLowerCase() });
        const channels = data.data || [];

        console.log(`Kick /channels response for ${username}:`, JSON.stringify(channels[0], null, 2));

        if (channels.length === 0) {
            return res.status(404).json({ error: `User not found: ${username}` });
        }

        const channel = channels[0];
        // The channel object has nested user info under 'user' key
        const user = channel.user || {};

        res.set('Cache-Control', 'public, max-age=3600');
        res.json({
            id: String(user.id || channel.user_id || channel.id),
            login: channel.slug,
            display_name: user.username || channel.slug,
            profile_image_url: user.profile_picture || user.profile_pic || channel.banner_picture,
            broadcaster_id: String(channel.broadcaster_user_id || channel.id)
        });
    } catch (e) {
        console.error(`Error looking up Kick user ${req.params.username}:`, e);
        res.status(500).json({ error: e.message });
    }
});

// Get full Kick channel info (for chat connection)
app.get('/kick/channels/:slug', async (req, res) => {
    try {
        const { slug } = req.params;
        const cacheKey = `kick_channel_${slug}`;
        let channelInfo = getCached(cacheKey);

        if (!channelInfo) {
            console.log(`Fetching Kick channel info for ${slug}...`);

            // First get basic channel info
            const channelData = await kickApiGet('/channels', { slug: slug.toLowerCase() });
            const channels = channelData.data || [];

            if (channels.length === 0) {
                return res.status(404).json({ error: `Channel not found: ${slug}` });
            }

            const channel = channels[0];
            const user = channel.user || {};
            const stream = channel.stream || {};

            // Then get chatroom info from the chatroom endpoint
            let chatroomId = null;
            try {
                const chatroomData = await kickApiGet(`/channels/${slug}/chatroom`);
                console.log(`Kick chatroom response for ${slug}:`, JSON.stringify(chatroomData, null, 2));
                chatroomId = chatroomData.data?.id || chatroomData.id;
            } catch (chatroomErr) {
                console.log(`Could not fetch chatroom for ${slug}:`, chatroomErr.message);
                // Fallback: try using channel ID as chatroom ID (sometimes they match)
                chatroomId = channel.id;
            }

            channelInfo = {
                id: channel.id,
                user_id: channel.user_id || user.id,
                slug: channel.slug,
                chatroom: {
                    id: chatroomId
                },
                user: {
                    id: user.id,
                    username: user.username || channel.slug,
                    profile_pic: user.profile_picture || user.profile_pic || ''
                },
                livestream: stream.is_live ? {
                    is_live: true,
                    viewer_count: stream.viewer_count || 0
                } : null,
                subscriber_badges: channel.subscriber_badges || []
            };

            setCache(cacheKey, channelInfo);
            console.log(`Cached Kick channel info for ${slug}: chatroom=${channelInfo.chatroom.id}`);
        } else {
            console.log(`Cache hit for Kick channel ${slug}`);
        }

        res.set('Cache-Control', 'public, max-age=300');
        res.json(channelInfo);
    } catch (e) {
        console.error(`Error fetching Kick channel ${req.params.slug}:`, e);
        res.status(500).json({ error: e.message });
    }
});

// Get Kick livestreams
app.get('/kick/streams', async (req, res) => {
    try {
        const slugsParam = req.query.slugs;
        if (!slugsParam) {
            return res.status(400).json({ error: 'Missing required parameter: slugs' });
        }

        const slugs = slugsParam.split(',').map(s => s.trim()).filter(s => s.length > 0);
        if (slugs.length === 0) {
            return res.status(400).json({ error: 'No valid slugs provided' });
        }

        console.log(`Fetching Kick streams for: ${slugs.join(', ')}`);

        const liveStreams = {};

        // Kick API requires individual requests per channel
        await Promise.all(slugs.map(async (slug) => {
            try {
                const data = await kickApiGet('/channels', { slug: slug.toLowerCase() });
                const channels = data.data || [];

                if (channels.length > 0) {
                    const channel = channels[0];
                    if (channel.stream && channel.stream.is_live) {
                        liveStreams[slug.toLowerCase()] = {
                            id: String(channel.stream.id),
                            user_id: String(channel.user_id),
                            user_login: channel.slug,
                            user_name: channel.user?.username || channel.slug,
                            title: channel.stream.session_title || '',
                            viewer_count: channel.stream.viewer_count || 0,
                            started_at: channel.stream.created_at,
                            thumbnail_url: channel.stream.thumbnail?.url || ''
                        };
                    }
                }
            } catch (e) {
                console.error(`Error fetching Kick stream for ${slug}:`, e.message);
            }
        }));

        console.log(`Found ${Object.keys(liveStreams).length} live Kick streams out of ${slugs.length} channels`);

        res.set('Cache-Control', 'no-cache');
        res.json({ streams: liveStreams });
    } catch (e) {
        console.error('Error fetching Kick streams:', e);
        res.status(500).json({ error: e.message });
    }
});

// Get Kick global emotes
app.get('/kick/emotes/global', async (req, res) => {
    try {
        const cacheKey = 'kick_emotes_global';
        let emotes = getCached(cacheKey);

        if (!emotes) {
            console.log('Cache miss for Kick global emotes, fetching...');
            // Kick doesn't have a separate global emotes endpoint in their public API
            // Global emotes are typically part of the emote-sets endpoint
            try {
                const data = await kickApiGet('/emote-sets');
                emotes = [];
                const sets = data.data || [];
                for (const set of sets) {
                    if (set.emotes) {
                        emotes.push(...set.emotes);
                    }
                }
            } catch (e) {
                console.log('Kick emote-sets endpoint not available:', e.message);
                emotes = [];
            }
            setCache(cacheKey, emotes);
            console.log(`Cached ${emotes.length} Kick global emotes`);
        } else {
            console.log(`Cache hit for Kick global emotes (${emotes.length} emotes)`);
        }

        res.set('Cache-Control', 'public, max-age=3600');
        res.json({ data: emotes });
    } catch (e) {
        console.error('Error fetching Kick global emotes:', e);
        res.status(500).json({ error: e.message });
    }
});

// Get Kick channel emotes by channel slug
app.get('/kick/emotes/channel/:slug', async (req, res) => {
    try {
        const { slug } = req.params;
        const cacheKey = `kick_emotes_channel_${slug}`;
        let emotes = getCached(cacheKey);

        if (!emotes) {
            console.log(`Cache miss for Kick channel ${slug} emotes, fetching...`);
            // Fetch channel info which includes emotes
            const data = await kickApiGet('/channels', { slug: slug.toLowerCase() });
            const channels = data.data || [];

            emotes = [];
            if (channels.length > 0) {
                const channel = channels[0];
                // Channel emotes might be under different keys depending on API version
                if (channel.emotes) {
                    emotes = channel.emotes;
                } else if (channel.chatroom?.emotes) {
                    emotes = channel.chatroom.emotes;
                }
            }
            setCache(cacheKey, emotes);
            console.log(`Cached ${emotes.length} Kick channel emotes for ${slug}`);
        } else {
            console.log(`Cache hit for Kick channel ${slug} emotes (${emotes.length} emotes)`);
        }

        res.set('Cache-Control', 'public, max-age=3600');
        res.json({ data: emotes });
    } catch (e) {
        console.error(`Error fetching Kick channel emotes for ${req.params.slug}:`, e);
        res.status(500).json({ error: e.message });
    }
});

// Send Kick chat message (requires user token)
app.post('/kick/chat/message', async (req, res) => {
    try {
        const { access_token, broadcaster_user_id, content } = req.body;

        if (!access_token || !broadcaster_user_id || !content) {
            return res.status(400).json({ error: 'Missing required fields: access_token, broadcaster_user_id, content' });
        }

        const response = await fetch('https://api.kick.com/public/v1/chat', {
            method: 'POST',
            headers: {
                'Authorization': `Bearer ${access_token}`,
                'Content-Type': 'application/json'
            },
            body: JSON.stringify({
                broadcaster_user_id: parseInt(broadcaster_user_id),
                content: content,
                type: 'user'
            })
        });

        const data = await response.json();

        if (!response.ok) {
            console.error('Kick chat message failed:', data);
            return res.status(response.status).json({
                error: data.message || 'Failed to send message',
                data
            });
        }

        res.json(data);
    } catch (e) {
        console.error('Error sending Kick chat message:', e);
        res.status(500).json({ error: e.message });
    }
});

// ============================================
// Start Server
// ============================================

if (!CLIENT_ID || !CLIENT_SECRET) {
    console.error('Error: TWITCH_CLIENT_ID and TWITCH_CLIENT_SECRET must be set');
    console.error('Create a .env file or set environment variables');
    process.exit(1);
}

app.listen(PORT, () => {
    console.log(`API proxy server running on http://localhost:${PORT}`);
    console.log('Endpoints:');
    console.log('  GET /health');
    console.log('  Twitch Auth:');
    console.log('    GET /twitch/auth/url');
    console.log('    GET /callback');
    console.log('    GET /twitch/auth/status/:state');
    console.log('    POST /twitch/auth/refresh');
    console.log('  Twitch:');
    console.log('    GET /twitch/badges/global');
    console.log('    GET /twitch/badges/channel/:channelName');
    console.log('    GET /twitch/badges/channel/id/:broadcasterId');
    console.log('    GET /twitch/users/:username');
    console.log('    GET /twitch/users/id/:userId');
    console.log('    GET /twitch/streams?logins=login1,login2,...');
    console.log('    GET /twitch/thumbnail/:channelName?width=440&height=248');

    if (KICK_CLIENT_ID && KICK_CLIENT_SECRET) {
        console.log('  Kick Auth:');
        console.log('    GET /kick/auth/url');
        console.log('    GET /kick/callback');
        console.log('    GET /kick/auth/status/:state');
        console.log('    POST /kick/auth/refresh');
        console.log('  Kick:');
        console.log('    GET /kick/users/:username');
        console.log('    GET /kick/streams?slugs=slug1,slug2,...');
        console.log('    POST /kick/chat/message');
    } else {
        console.log('  Kick: Not configured (set KICK_CLIENT_ID and KICK_CLIENT_SECRET)');
    }
});
