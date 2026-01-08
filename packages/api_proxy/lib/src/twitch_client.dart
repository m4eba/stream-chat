import 'dart:math';

import 'package:dio/dio.dart';

class TwitchClient {
  final String clientId;
  final String clientSecret;
  final String redirectUri;
  final Dio _dio;

  String? _appAccessToken;
  DateTime? _tokenExpiresAt;

  // Pending OAuth sessions: state -> completion data
  final Map<String, Map<String, dynamic>?> _pendingOAuth = {};

  TwitchClient({
    required this.clientId,
    required this.clientSecret,
    this.redirectUri = 'http://localhost:8688/callback',
    Dio? dio,
  }) : _dio = dio ?? Dio();

  /// Generate a random state string for OAuth
  String _generateState() {
    final random = Random.secure();
    final values = List<int>.generate(32, (_) => random.nextInt(256));
    return values.map((b) => b.toRadixString(16).padLeft(2, '0')).join();
  }

  /// Get the authorization URL for user OAuth
  /// Returns {url: String, state: String}
  Map<String, String> getAuthorizationUrl() {
    final state = _generateState();
    _pendingOAuth[state] = null; // Mark as pending

    final scopes = [
      'chat:read',
      'chat:edit',
      'user:read:email',
    ];

    final url = Uri.https('id.twitch.tv', '/oauth2/authorize', {
      'client_id': clientId,
      'redirect_uri': redirectUri,
      'response_type': 'code',
      'scope': scopes.join(' '),
      'state': state,
    });

    return {'url': url.toString(), 'state': state};
  }

  /// Check if an OAuth session is complete
  /// Returns null if pending, throws if invalid state, returns data if complete
  Map<String, dynamic>? checkOAuthStatus(String state) {
    if (!_pendingOAuth.containsKey(state)) {
      throw ArgumentError('Invalid or expired OAuth state');
    }
    return _pendingOAuth[state];
  }

  /// Handle OAuth callback - exchange code for tokens and fetch user info
  Future<Map<String, dynamic>> handleOAuthCallback(String code, String state) async {
    if (!_pendingOAuth.containsKey(state)) {
      throw ArgumentError('Invalid or expired OAuth state');
    }

    try {
      // Exchange code for tokens
      final tokenResponse = await _dio.post(
        'https://id.twitch.tv/oauth2/token',
        data: {
          'client_id': clientId,
          'client_secret': clientSecret,
          'code': code,
          'grant_type': 'authorization_code',
          'redirect_uri': redirectUri,
        },
        options: Options(contentType: Headers.formUrlEncodedContentType),
      );

      final tokenData = tokenResponse.data as Map<String, dynamic>;
      final accessToken = tokenData['access_token'] as String;
      final refreshToken = tokenData['refresh_token'] as String?;
      final expiresIn = tokenData['expires_in'] as int;

      // Fetch user info
      final userResponse = await _dio.get(
        'https://api.twitch.tv/helix/users',
        options: Options(
          headers: {
            'Authorization': 'Bearer $accessToken',
            'Client-Id': clientId,
          },
        ),
      );

      final userData = userResponse.data as Map<String, dynamic>;
      final users = userData['data'] as List;
      if (users.isEmpty) {
        throw Exception('No user data returned');
      }

      final user = users.first as Map<String, dynamic>;

      final result = {
        'user_id': user['id'],
        'login': user['login'],
        'display_name': user['display_name'],
        'profile_image_url': user['profile_image_url'],
        'access_token': accessToken,
        'refresh_token': refreshToken,
        'expires_in': expiresIn,
      };

      // Store result for polling
      _pendingOAuth[state] = result;

      // Clean up old pending sessions after 10 minutes
      Future.delayed(const Duration(minutes: 10), () {
        _pendingOAuth.remove(state);
      });

      return result;
    } catch (e) {
      _pendingOAuth.remove(state);
      rethrow;
    }
  }

  Future<String> _getAppAccessToken() async {
    // Return cached token if still valid
    if (_appAccessToken != null &&
        _tokenExpiresAt != null &&
        DateTime.now().isBefore(_tokenExpiresAt!.subtract(const Duration(minutes: 5)))) {
      return _appAccessToken!;
    }

    // Get new token using client credentials flow
    final response = await _dio.post(
      'https://id.twitch.tv/oauth2/token',
      data: {
        'client_id': clientId,
        'client_secret': clientSecret,
        'grant_type': 'client_credentials',
      },
      options: Options(
        contentType: Headers.formUrlEncodedContentType,
      ),
    );

    final data = response.data as Map<String, dynamic>;
    _appAccessToken = data['access_token'] as String;
    final expiresIn = data['expires_in'] as int;
    _tokenExpiresAt = DateTime.now().add(Duration(seconds: expiresIn));

    print('Got new app access token, expires in $expiresIn seconds');
    return _appAccessToken!;
  }

  Future<Map<String, String>> getGlobalBadges() async {
    final token = await _getAppAccessToken();

    final response = await _dio.get(
      'https://api.twitch.tv/helix/chat/badges/global',
      options: Options(
        headers: {
          'Authorization': 'Bearer $token',
          'Client-Id': clientId,
        },
      ),
    );

    return _parseBadgeResponse(response.data);
  }

  Future<Map<String, String>> getChannelBadges(String broadcasterId) async {
    final token = await _getAppAccessToken();

    final response = await _dio.get(
      'https://api.twitch.tv/helix/chat/badges',
      queryParameters: {'broadcaster_id': broadcasterId},
      options: Options(
        headers: {
          'Authorization': 'Bearer $token',
          'Client-Id': clientId,
        },
      ),
    );

    return _parseBadgeResponse(response.data);
  }

  Future<String?> getUserId(String login) async {
    final token = await _getAppAccessToken();

    final response = await _dio.get(
      'https://api.twitch.tv/helix/users',
      queryParameters: {'login': login},
      options: Options(
        headers: {
          'Authorization': 'Bearer $token',
          'Client-Id': clientId,
        },
      ),
    );

    final data = response.data as Map<String, dynamic>;
    final users = data['data'] as List;

    if (users.isEmpty) return null;
    return (users.first as Map<String, dynamic>)['id'] as String;
  }

  /// Get full user info by user ID
  /// Returns user data including id, login, display_name, profile_image_url, created_at, description
  Future<Map<String, dynamic>?> getUserById(String userId) async {
    final token = await _getAppAccessToken();

    final response = await _dio.get(
      'https://api.twitch.tv/helix/users',
      queryParameters: {'id': userId},
      options: Options(
        headers: {
          'Authorization': 'Bearer $token',
          'Client-Id': clientId,
        },
      ),
    );

    final data = response.data as Map<String, dynamic>;
    final users = data['data'] as List;

    if (users.isEmpty) return null;

    final user = users.first as Map<String, dynamic>;
    return {
      'id': user['id'],
      'login': user['login'],
      'display_name': user['display_name'],
      'profile_image_url': user['profile_image_url'],
      'created_at': user['created_at'],
      'description': user['description'],
      'broadcaster_type': user['broadcaster_type'],
    };
  }

  /// Get live stream information for multiple channels
  /// Returns a map of channel login -> stream data (or null if offline)
  Future<Map<String, Map<String, dynamic>?>> getStreams(List<String> logins) async {
    if (logins.isEmpty) return {};

    final token = await _getAppAccessToken();

    // Twitch API allows up to 100 logins per request
    final response = await _dio.get(
      'https://api.twitch.tv/helix/streams',
      queryParameters: {'user_login': logins},
      options: Options(
        headers: {
          'Authorization': 'Bearer $token',
          'Client-Id': clientId,
        },
      ),
    );

    final data = response.data as Map<String, dynamic>;
    final streams = data['data'] as List;

    // Build map of login -> stream data
    final result = <String, Map<String, dynamic>?>{};

    // Initialize all logins as offline
    for (final login in logins) {
      result[login.toLowerCase()] = null;
    }

    // Fill in live streams
    for (final stream in streams) {
      final s = stream as Map<String, dynamic>;
      final login = (s['user_login'] as String).toLowerCase();
      result[login] = {
        'id': s['id'],
        'user_id': s['user_id'],
        'user_login': s['user_login'],
        'user_name': s['user_name'],
        'game_id': s['game_id'],
        'game_name': s['game_name'],
        'title': s['title'],
        'viewer_count': s['viewer_count'],
        'started_at': s['started_at'],
        'thumbnail_url': s['thumbnail_url'],
      };
    }

    return result;
  }

  Map<String, String> _parseBadgeResponse(Map<String, dynamic> data) {
    final badges = data['data'] as List;
    final badgeMap = <String, String>{};

    for (final badge in badges) {
      final b = badge as Map<String, dynamic>;
      final setId = b['set_id'] as String;
      final versions = b['versions'] as List;

      for (final version in versions) {
        final v = version as Map<String, dynamic>;
        final versionId = v['id'] as String;
        final imageUrl = v['image_url_1x'] as String;
        badgeMap['$setId/$versionId'] = imageUrl;
      }
    }

    return badgeMap;
  }
}
