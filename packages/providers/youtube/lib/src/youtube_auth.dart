import 'dart:async';
import 'dart:convert';
import 'dart:io';

import 'package:dio/dio.dart';
import 'package:flutter_secure_storage/flutter_secure_storage.dart';
import 'package:stream_chat_core/stream_chat_core.dart';
import 'package:url_launcher/url_launcher.dart';

class YouTubeAuthProvider implements AuthProvider {
  final String clientId;
  final String clientSecret;
  final String redirectUri;
  final List<String> scopes;
  final Dio _dio;
  final FlutterSecureStorage _secureStorage;

  static const String _authUrl = 'https://accounts.google.com/o/oauth2/v2/auth';
  static const String _tokenUrl = 'https://oauth2.googleapis.com/token';
  static const String _userInfoUrl = 'https://www.googleapis.com/youtube/v3/channels';

  YouTubeAuthProvider({
    required this.clientId,
    required this.clientSecret,
    this.redirectUri = 'http://localhost:8080/callback',
    this.scopes = const [
      'https://www.googleapis.com/auth/youtube.readonly',
      'https://www.googleapis.com/auth/youtube.force-ssl',
    ],
  })  : _dio = Dio(),
        _secureStorage = const FlutterSecureStorage();

  @override
  PlatformType get platform => PlatformType.youtube;

  @override
  Future<AuthenticatedAuthState> authenticate() async {
    final state = _generateState();
    final authUrl = _buildAuthUrl(state);

    final code = await _startOAuthFlow(authUrl, state);

    final tokenResponse = await _exchangeCodeForToken(code);

    final userInfo = await _fetchUserInfo(tokenResponse['access_token']);

    final authState = AuthenticatedAuthState(
      platform: PlatformType.youtube,
      id: 'youtube:${userInfo['id']}',
      userId: userInfo['id'],
      username: userInfo['customUrl'] ?? userInfo['id'],
      displayName: userInfo['title'],
      accessToken: tokenResponse['access_token'],
      refreshToken: tokenResponse['refresh_token'],
      expiresAt: DateTime.now().add(
        Duration(seconds: tokenResponse['expires_in']),
      ),
      profileImageUrl: userInfo['thumbnails']?['default']?['url'],
    );

    await _saveTokens(authState);

    return authState;
  }

  @override
  Future<AuthenticatedAuthState> refreshToken(AuthenticatedAuthState state) async {
    if (state.refreshToken == null) {
      throw Exception('No refresh token available');
    }

    final response = await _dio.post(
      _tokenUrl,
      data: {
        'client_id': clientId,
        'client_secret': clientSecret,
        'grant_type': 'refresh_token',
        'refresh_token': state.refreshToken,
      },
      options: Options(
        contentType: Headers.formUrlEncodedContentType,
      ),
    );

    final data = response.data as Map<String, dynamic>;

    final newState = AuthenticatedAuthState(
      platform: PlatformType.youtube,
      id: state.id,
      userId: state.userId,
      username: state.username,
      displayName: state.displayName,
      accessToken: data['access_token'],
      refreshToken: data['refresh_token'] ?? state.refreshToken,
      expiresAt: DateTime.now().add(
        Duration(seconds: data['expires_in']),
      ),
      profileImageUrl: state.profileImageUrl,
    );

    await _saveTokens(newState);

    return newState;
  }

  @override
  Future<void> logout(AuthenticatedAuthState state) async {
    try {
      await _dio.post(
        'https://oauth2.googleapis.com/revoke',
        queryParameters: {'token': state.accessToken},
      );
    } catch (_) {
      // Ignore revoke errors
    }

    await _clearTokens(state.id);
  }

  @override
  Future<bool> validateToken(String accessToken) async {
    try {
      final response = await _dio.get(
        'https://www.googleapis.com/oauth2/v1/tokeninfo',
        queryParameters: {'access_token': accessToken},
      );
      return response.statusCode == 200;
    } catch (_) {
      return false;
    }
  }

  String _generateState() {
    final random = DateTime.now().millisecondsSinceEpoch.toString();
    return base64Url.encode(utf8.encode(random));
  }

  String _buildAuthUrl(String state) {
    final params = {
      'client_id': clientId,
      'redirect_uri': redirectUri,
      'response_type': 'code',
      'scope': scopes.join(' '),
      'state': state,
      'access_type': 'offline',
      'prompt': 'consent',
    };

    return '$_authUrl?${_encodeParams(params)}';
  }

  String _encodeParams(Map<String, String> params) {
    return params.entries
        .map((e) => '${Uri.encodeComponent(e.key)}=${Uri.encodeComponent(e.value)}')
        .join('&');
  }

  Future<String> _startOAuthFlow(String authUrl, String expectedState) async {
    final completer = Completer<String>();

    HttpServer? server;
    try {
      server = await HttpServer.bind(InternetAddress.loopbackIPv4, 8080);

      server.listen((request) async {
        if (request.uri.path == '/callback') {
          final code = request.uri.queryParameters['code'];
          final state = request.uri.queryParameters['state'];
          final error = request.uri.queryParameters['error'];

          if (error != null) {
            request.response
              ..statusCode = HttpStatus.ok
              ..headers.contentType = ContentType.html
              ..write(_buildErrorHtml(error))
              ..close();
            completer.completeError(Exception('OAuth error: $error'));
            return;
          }

          if (state != expectedState) {
            request.response
              ..statusCode = HttpStatus.ok
              ..headers.contentType = ContentType.html
              ..write(_buildErrorHtml('State mismatch'))
              ..close();
            completer.completeError(Exception('State mismatch'));
            return;
          }

          if (code == null) {
            request.response
              ..statusCode = HttpStatus.ok
              ..headers.contentType = ContentType.html
              ..write(_buildErrorHtml('No code received'))
              ..close();
            completer.completeError(Exception('No code received'));
            return;
          }

          request.response
            ..statusCode = HttpStatus.ok
            ..headers.contentType = ContentType.html
            ..write(_buildSuccessHtml())
            ..close();

          completer.complete(code);
        } else {
          request.response
            ..statusCode = HttpStatus.notFound
            ..close();
        }
      });

      await launchUrl(Uri.parse(authUrl));

      return await completer.future.timeout(
        const Duration(minutes: 5),
        onTimeout: () => throw TimeoutException('OAuth flow timed out'),
      );
    } finally {
      await server?.close();
    }
  }

  Future<Map<String, dynamic>> _exchangeCodeForToken(String code) async {
    final response = await _dio.post(
      _tokenUrl,
      data: {
        'client_id': clientId,
        'client_secret': clientSecret,
        'code': code,
        'grant_type': 'authorization_code',
        'redirect_uri': redirectUri,
      },
      options: Options(
        contentType: Headers.formUrlEncodedContentType,
      ),
    );

    return response.data as Map<String, dynamic>;
  }

  Future<Map<String, dynamic>> _fetchUserInfo(String accessToken) async {
    final response = await _dio.get(
      _userInfoUrl,
      queryParameters: {
        'part': 'snippet',
        'mine': 'true',
      },
      options: Options(
        headers: {
          'Authorization': 'Bearer $accessToken',
        },
      ),
    );

    final data = response.data as Map<String, dynamic>;
    final items = data['items'] as List;

    if (items.isEmpty) {
      throw Exception('No channel data returned');
    }

    final channel = items.first as Map<String, dynamic>;
    final snippet = channel['snippet'] as Map<String, dynamic>;

    return {
      'id': channel['id'],
      'title': snippet['title'],
      'customUrl': snippet['customUrl'],
      'thumbnails': snippet['thumbnails'],
    };
  }

  Future<void> _saveTokens(AuthenticatedAuthState state) async {
    await _secureStorage.write(
      key: 'youtube_access_token_${state.id}',
      value: state.accessToken,
    );
    if (state.refreshToken != null) {
      await _secureStorage.write(
        key: 'youtube_refresh_token_${state.id}',
        value: state.refreshToken,
      );
    }
  }

  Future<void> _clearTokens(String id) async {
    await _secureStorage.delete(key: 'youtube_access_token_$id');
    await _secureStorage.delete(key: 'youtube_refresh_token_$id');
  }

  String _buildSuccessHtml() {
    return '''
<!DOCTYPE html>
<html>
<head>
  <title>Stream Chat - Login Successful</title>
  <style>
    body { font-family: system-ui; text-align: center; padding: 50px; background: #0e0e10; color: white; }
    h1 { color: #ff0000; }
  </style>
</head>
<body>
  <h1>Login Successful!</h1>
  <p>You can close this window and return to Stream Chat.</p>
  <script>setTimeout(() => window.close(), 2000);</script>
</body>
</html>
''';
  }

  String _buildErrorHtml(String error) {
    return '''
<!DOCTYPE html>
<html>
<head>
  <title>Stream Chat - Login Failed</title>
  <style>
    body { font-family: system-ui; text-align: center; padding: 50px; background: #0e0e10; color: white; }
    h1 { color: #ff4444; }
  </style>
</head>
<body>
  <h1>Login Failed</h1>
  <p>Error: $error</p>
  <p>Please close this window and try again.</p>
</body>
</html>
''';
  }
}
