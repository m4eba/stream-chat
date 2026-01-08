import 'dart:convert';

import 'package:shelf/shelf.dart';
import 'package:shelf_router/shelf_router.dart';

import 'badge_cache.dart';
import 'twitch_client.dart';

class ApiRouter {
  final TwitchClient _twitch;
  final BadgeCache _cache;

  ApiRouter({
    required TwitchClient twitch,
    BadgeCache? cache,
  })  : _twitch = twitch,
        _cache = cache ?? BadgeCache();

  Router get router {
    final router = Router();

    router.get('/health', _healthHandler);

    // Twitch OAuth endpoints
    router.get('/twitch/auth/url', _authUrlHandler);
    router.get('/callback', _authCallbackHandler);
    router.get('/twitch/auth/status/<state>', _authStatusHandler);

    // Twitch endpoints
    router.get('/twitch/badges/global', _globalBadgesHandler);
    router.get('/twitch/badges/channel/<channelName>', _channelBadgesHandler);
    router.get('/twitch/badges/channel/id/<broadcasterId>', _channelBadgesByIdHandler);
    router.get('/twitch/users/<username>', _userLookupHandler);
    router.get('/twitch/users/id/<userId>', _userByIdHandler);
    router.get('/twitch/streams', _streamsHandler);
    router.get('/twitch/thumbnail/<channelName>', _thumbnailHandler);

    return router;
  }

  Response _healthHandler(Request request) {
    return Response.ok(
      jsonEncode({'status': 'ok', 'timestamp': DateTime.now().toIso8601String()}),
      headers: {'Content-Type': 'application/json'},
    );
  }

  /// Returns the Twitch OAuth authorization URL
  Response _authUrlHandler(Request request) {
    try {
      final authData = _twitch.getAuthorizationUrl();
      return Response.ok(
        jsonEncode(authData),
        headers: {'Content-Type': 'application/json'},
      );
    } catch (e, st) {
      print('Error generating auth URL: $e\n$st');
      return Response.internalServerError(
        body: jsonEncode({'error': e.toString()}),
        headers: {'Content-Type': 'application/json'},
      );
    }
  }

  /// Handles the OAuth callback from Twitch
  Future<Response> _authCallbackHandler(Request request) async {
    try {
      final code = request.url.queryParameters['code'];
      final state = request.url.queryParameters['state'];
      final error = request.url.queryParameters['error'];

      if (error != null) {
        final errorDescription = request.url.queryParameters['error_description'] ?? error;
        return Response.ok(
          _buildCallbackHtml(success: false, message: errorDescription),
          headers: {'Content-Type': 'text/html'},
        );
      }

      if (code == null || state == null) {
        return Response.badRequest(
          body: _buildCallbackHtml(success: false, message: 'Missing code or state parameter'),
          headers: {'Content-Type': 'text/html'},
        );
      }

      await _twitch.handleOAuthCallback(code, state);

      return Response.ok(
        _buildCallbackHtml(success: true, message: 'Successfully connected! You can close this window.'),
        headers: {'Content-Type': 'text/html'},
      );
    } catch (e, st) {
      print('Error handling OAuth callback: $e\n$st');
      return Response.ok(
        _buildCallbackHtml(success: false, message: 'Authentication failed: $e'),
        headers: {'Content-Type': 'text/html'},
      );
    }
  }

  /// Check OAuth status by state
  Response _authStatusHandler(Request request, String state) {
    try {
      final result = _twitch.checkOAuthStatus(state);
      if (result == null) {
        return Response.ok(
          jsonEncode({'status': 'pending'}),
          headers: {'Content-Type': 'application/json'},
        );
      }
      return Response.ok(
        jsonEncode({'status': 'complete', 'data': result}),
        headers: {'Content-Type': 'application/json'},
      );
    } on ArgumentError catch (e) {
      return Response.notFound(
        jsonEncode({'error': e.message}),
        headers: {'Content-Type': 'application/json'},
      );
    } catch (e, st) {
      print('Error checking OAuth status: $e\n$st');
      return Response.internalServerError(
        body: jsonEncode({'error': e.toString()}),
        headers: {'Content-Type': 'application/json'},
      );
    }
  }

  String _buildCallbackHtml({required bool success, required String message}) {
    final color = success ? '#53FC18' : '#FF5555';
    final icon = success ? '✓' : '✗';
    return '''
<!DOCTYPE html>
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
      color: $color;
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
    <div class="icon">$icon</div>
    <div class="message">$message</div>
  </div>
</body>
</html>
''';
  }

  Future<Response> _globalBadgesHandler(Request request) async {
    try {
      const cacheKey = 'global';
      var badges = _cache.get(cacheKey);

      if (badges == null) {
        print('Cache miss for global badges, fetching from Twitch...');
        badges = await _twitch.getGlobalBadges();
        _cache.set(cacheKey, badges);
        print('Cached ${badges.length} global badges');
      } else {
        print('Cache hit for global badges (${badges.length} badges)');
      }

      return Response.ok(
        jsonEncode(badges),
        headers: {
          'Content-Type': 'application/json',
          'Cache-Control': 'public, max-age=3600',
        },
      );
    } catch (e, st) {
      print('Error fetching global badges: $e\n$st');
      return Response.internalServerError(
        body: jsonEncode({'error': e.toString()}),
        headers: {'Content-Type': 'application/json'},
      );
    }
  }

  Future<Response> _channelBadgesHandler(Request request, String channelName) async {
    try {
      // First, look up the broadcaster ID from the channel name
      final broadcasterId = await _twitch.getUserId(channelName.toLowerCase());
      if (broadcasterId == null) {
        return Response.notFound(
          jsonEncode({'error': 'Channel not found: $channelName'}),
          headers: {'Content-Type': 'application/json'},
        );
      }

      return _getChannelBadgesById(broadcasterId);
    } catch (e, st) {
      print('Error fetching channel badges for $channelName: $e\n$st');
      return Response.internalServerError(
        body: jsonEncode({'error': e.toString()}),
        headers: {'Content-Type': 'application/json'},
      );
    }
  }

  Future<Response> _channelBadgesByIdHandler(Request request, String broadcasterId) async {
    try {
      return _getChannelBadgesById(broadcasterId);
    } catch (e, st) {
      print('Error fetching channel badges for ID $broadcasterId: $e\n$st');
      return Response.internalServerError(
        body: jsonEncode({'error': e.toString()}),
        headers: {'Content-Type': 'application/json'},
      );
    }
  }

  Future<Response> _getChannelBadgesById(String broadcasterId) async {
    final cacheKey = 'channel:$broadcasterId';
    var badges = _cache.get(cacheKey);

    if (badges == null) {
      print('Cache miss for channel $broadcasterId badges, fetching from Twitch...');
      badges = await _twitch.getChannelBadges(broadcasterId);
      _cache.set(cacheKey, badges);
      print('Cached ${badges.length} channel badges for $broadcasterId');
    } else {
      print('Cache hit for channel $broadcasterId badges (${badges.length} badges)');
    }

    return Response.ok(
      jsonEncode(badges),
      headers: {
        'Content-Type': 'application/json',
        'Cache-Control': 'public, max-age=3600',
      },
    );
  }

  Future<Response> _userLookupHandler(Request request, String username) async {
    try {
      final userId = await _twitch.getUserId(username.toLowerCase());
      if (userId == null) {
        return Response.notFound(
          jsonEncode({'error': 'User not found: $username'}),
          headers: {'Content-Type': 'application/json'},
        );
      }

      return Response.ok(
        jsonEncode({'id': userId, 'login': username.toLowerCase()}),
        headers: {
          'Content-Type': 'application/json',
          'Cache-Control': 'public, max-age=86400',
        },
      );
    } catch (e, st) {
      print('Error looking up user $username: $e\n$st');
      return Response.internalServerError(
        body: jsonEncode({'error': e.toString()}),
        headers: {'Content-Type': 'application/json'},
      );
    }
  }

  Future<Response> _userByIdHandler(Request request, String userId) async {
    try {
      final userInfo = await _twitch.getUserById(userId);
      if (userInfo == null) {
        return Response.notFound(
          jsonEncode({'error': 'User not found: $userId'}),
          headers: {'Content-Type': 'application/json'},
        );
      }

      return Response.ok(
        jsonEncode(userInfo),
        headers: {
          'Content-Type': 'application/json',
          'Cache-Control': 'public, max-age=3600',
        },
      );
    } catch (e, st) {
      print('Error looking up user by ID $userId: $e\n$st');
      return Response.internalServerError(
        body: jsonEncode({'error': e.toString()}),
        headers: {'Content-Type': 'application/json'},
      );
    }
  }

  Future<Response> _streamsHandler(Request request) async {
    try {
      final loginsParam = request.url.queryParameters['logins'];
      if (loginsParam == null || loginsParam.isEmpty) {
        return Response.badRequest(
          body: jsonEncode({'error': 'Missing required parameter: logins'}),
          headers: {'Content-Type': 'application/json'},
        );
      }

      final logins = loginsParam.split(',').map((l) => l.trim()).where((l) => l.isNotEmpty).toList();
      if (logins.isEmpty) {
        return Response.badRequest(
          body: jsonEncode({'error': 'No valid logins provided'}),
          headers: {'Content-Type': 'application/json'},
        );
      }

      print('Fetching streams for: ${logins.join(', ')}');
      final streams = await _twitch.getStreams(logins);

      // Build response with only live streams
      final liveStreams = <String, dynamic>{};
      for (final entry in streams.entries) {
        if (entry.value != null) {
          liveStreams[entry.key] = entry.value;
        }
      }

      print('Found ${liveStreams.length} live streams out of ${logins.length} channels');

      return Response.ok(
        jsonEncode({'streams': liveStreams}),
        headers: {
          'Content-Type': 'application/json',
          'Cache-Control': 'no-cache',
        },
      );
    } catch (e, st) {
      print('Error fetching streams: $e\n$st');
      return Response.internalServerError(
        body: jsonEncode({'error': e.toString()}),
        headers: {'Content-Type': 'application/json'},
      );
    }
  }

  Future<Response> _thumbnailHandler(Request request, String channelName) async {
    try {
      final width = request.url.queryParameters['width'] ?? '440';
      final height = request.url.queryParameters['height'] ?? '248';

      final streams = await _twitch.getStreams([channelName.toLowerCase()]);
      final streamData = streams[channelName.toLowerCase()];

      if (streamData == null) {
        return Response.notFound(
          jsonEncode({'error': 'Stream not live or not found'}),
          headers: {'Content-Type': 'application/json'},
        );
      }

      final thumbnailUrl = (streamData['thumbnail_url'] as String?)
          ?.replaceAll('{width}', width)
          .replaceAll('{height}', height);

      if (thumbnailUrl == null) {
        return Response.notFound(
          jsonEncode({'error': 'No thumbnail available'}),
          headers: {'Content-Type': 'application/json'},
        );
      }

      return Response.ok(
        jsonEncode({
          'thumbnail_url': thumbnailUrl,
          'user_login': streamData['user_login'],
          'user_name': streamData['user_name'],
          'title': streamData['title'],
          'game_name': streamData['game_name'],
          'viewer_count': streamData['viewer_count'],
        }),
        headers: {
          'Content-Type': 'application/json',
          'Cache-Control': 'public, max-age=60',
        },
      );
    } catch (e, st) {
      print('Error fetching thumbnail for $channelName: $e\n$st');
      return Response.internalServerError(
        body: jsonEncode({'error': e.toString()}),
        headers: {'Content-Type': 'application/json'},
      );
    }
  }
}
