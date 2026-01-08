import 'dart:convert';
import 'dart:io';

/// Simple script to get a Twitch user access token via OAuth2 authorization code flow.
///
/// Usage: dart run tools/get_twitch_token.dart
///
/// Reads TWITCH_CLIENT_ID and TWITCH_CLIENT_SECRET from .test_config.env
/// Outputs the access token to add to .test_config.env

const redirectUri = 'http://localhost:8688/callback';
const scopes = 'chat:read chat:edit user:read:email user:write:chat';

Future<void> main() async {
  // Read config
  final configFile = File('.test_config.env');
  if (!await configFile.exists()) {
    print('Error: .test_config.env not found');
    exit(1);
  }

  final config = <String, String>{};
  for (final line in await configFile.readAsLines()) {
    final trimmed = line.trim();
    if (trimmed.isEmpty || trimmed.startsWith('#')) continue;
    final idx = trimmed.indexOf('=');
    if (idx > 0) {
      config[trimmed.substring(0, idx)] = trimmed.substring(idx + 1);
    }
  }

  final clientId = config['TWITCH_CLIENT_ID'];
  final clientSecret = config['TWITCH_CLIENT_SECRET'];

  if (clientId == null || clientSecret == null) {
    print('Error: TWITCH_CLIENT_ID and TWITCH_CLIENT_SECRET must be set in .test_config.env');
    exit(1);
  }

  print('Starting OAuth flow for Twitch...');
  print('');

  // Build authorization URL
  final authUrl = Uri.https('id.twitch.tv', '/oauth2/authorize', {
    'client_id': clientId,
    'redirect_uri': redirectUri,
    'response_type': 'code',
    'scope': scopes,
  });

  // Start local server to catch the callback
  final server = await HttpServer.bind(InternetAddress.loopbackIPv4, 8688);
  print('Local server started on http://localhost:8688');
  print('');
  print('Please open this URL in your browser to authorize:');
  print('');
  print(authUrl.toString());
  print('');

  // Try to open browser automatically
  try {
    if (Platform.isLinux) {
      await Process.run('xdg-open', [authUrl.toString()]);
    } else if (Platform.isMacOS) {
      await Process.run('open', [authUrl.toString()]);
    } else if (Platform.isWindows) {
      await Process.run('start', [authUrl.toString()], runInShell: true);
    }
  } catch (e) {
    // Ignore - user can open manually
  }

  print('Waiting for authorization callback...');

  String? authCode;

  await for (final request in server) {
    if (request.uri.path == '/callback') {
      authCode = request.uri.queryParameters['code'];
      final error = request.uri.queryParameters['error'];

      if (error != null) {
        request.response.statusCode = 400;
        request.response.headers.contentType = ContentType.html;
        request.response.write('<html><body><h1>Authorization Failed</h1><p>Error: $error</p></body></html>');
        await request.response.close();
        await server.close();
        print('Authorization failed: $error');
        exit(1);
      }

      if (authCode != null) {
        request.response.headers.contentType = ContentType.html;
        request.response.write('<html><body><h1>Authorization Successful!</h1><p>You can close this window.</p></body></html>');
        await request.response.close();
        break;
      }
    } else {
      request.response.statusCode = 404;
      await request.response.close();
    }
  }

  await server.close();

  if (authCode == null) {
    print('Error: No authorization code received');
    exit(1);
  }

  print('');
  print('Authorization code received, exchanging for access token...');

  // Exchange code for token
  final tokenUrl = Uri.https('id.twitch.tv', '/oauth2/token');
  final httpClient = HttpClient();

  try {
    final request = await httpClient.postUrl(tokenUrl);
    request.headers.contentType = ContentType('application', 'x-www-form-urlencoded');

    final body = Uri(queryParameters: {
      'client_id': clientId,
      'client_secret': clientSecret,
      'code': authCode,
      'grant_type': 'authorization_code',
      'redirect_uri': redirectUri,
    }).query;

    request.write(body);

    final response = await request.close();
    final responseBody = await response.transform(utf8.decoder).join();

    if (response.statusCode != 200) {
      print('Error exchanging code for token: ${response.statusCode}');
      print(responseBody);
      exit(1);
    }

    final tokenData = jsonDecode(responseBody) as Map<String, dynamic>;
    final accessToken = tokenData['access_token'] as String;
    final refreshToken = tokenData['refresh_token'] as String?;
    final expiresIn = tokenData['expires_in'] as int;

    print('');
    print('='.padRight(60, '='));
    print('SUCCESS! Add these to your .test_config.env:');
    print('='.padRight(60, '='));
    print('');
    print('TWITCH_TEST_TOKEN=$accessToken');
    if (refreshToken != null) {
      print('TWITCH_REFRESH_TOKEN=$refreshToken');
    }
    print('');
    print('Token expires in ${expiresIn ~/ 3600} hours');
    print('');

    // Also validate the token and get username
    final validateRequest = await httpClient.getUrl(Uri.https('id.twitch.tv', '/oauth2/validate'));
    validateRequest.headers.add('Authorization', 'OAuth $accessToken');
    final validateResponse = await validateRequest.close();
    final validateBody = await validateResponse.transform(utf8.decoder).join();

    if (validateResponse.statusCode == 200) {
      final validateData = jsonDecode(validateBody) as Map<String, dynamic>;
      final login = validateData['login'] as String?;
      if (login != null) {
        print('Authenticated as: $login');
        print('');
        print('You can use this channel for testing:');
        print('TWITCH_TEST_CHANNEL=$login');
      }
    }

  } finally {
    httpClient.close();
  }
}
