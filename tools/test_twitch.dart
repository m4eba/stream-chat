import 'dart:async';
import 'dart:convert';
import 'dart:io';

/// Standalone test for Twitch IRC and API
/// Run with: dart run tools/test_twitch.dart

Future<Map<String, dynamic>> httpGet(String url, Map<String, String> headers) async {
  final uri = Uri.parse(url);
  final client = HttpClient();
  try {
    final request = await client.getUrl(uri);
    headers.forEach((key, value) => request.headers.set(key, value));
    final response = await request.close();
    final body = await response.transform(utf8.decoder).join();
    return jsonDecode(body) as Map<String, dynamic>;
  } finally {
    client.close();
  }
}

Future<Map<String, dynamic>> httpPost(String url, Map<String, String> headers, Map<String, dynamic> data) async {
  final uri = Uri.parse(url);
  final client = HttpClient();
  try {
    final request = await client.postUrl(uri);
    headers.forEach((key, value) => request.headers.set(key, value));
    request.headers.contentType = ContentType.json;
    request.write(jsonEncode(data));
    final response = await request.close();
    final body = await response.transform(utf8.decoder).join();
    if (response.statusCode >= 400) {
      throw HttpException('HTTP ${response.statusCode}: $body');
    }
    return jsonDecode(body) as Map<String, dynamic>;
  } finally {
    client.close();
  }
}

void main() async {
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
  final accessToken = config['TWITCH_TEST_TOKEN'];
  final testChannel = config['TWITCH_TEST_CHANNEL'];

  if (clientId == null || accessToken == null || testChannel == null) {
    print('Error: Missing Twitch credentials in .test_config.env');
    exit(1);
  }

  print('='.padRight(60, '='));
  print('Twitch Integration Tests');
  print('='.padRight(60, '='));
  print('');

  var passed = 0;
  var failed = 0;

  // Test 1: Validate token
  print('Test 1: Token Validation');
  List<String> tokenScopes = [];
  try {
    final data = await httpGet(
      'https://id.twitch.tv/oauth2/validate',
      {'Authorization': 'OAuth $accessToken'},
    );

    tokenScopes = (data['scopes'] as List).cast<String>();
    print('  ✓ Token is valid');
    print('  User: ${data['login']}');
    print('  User ID: ${data['user_id']}');
    print('  Scopes: $tokenScopes');
    passed++;
  } catch (e) {
    print('  ✗ Token validation failed: $e');
    failed++;
  }
  print('');

  // Test 2: Get channel info
  String? broadcasterId;
  print('Test 2: Get Channel Info');
  try {
    final response = await httpGet(
      'https://api.twitch.tv/helix/users?login=$testChannel',
      {
        'Authorization': 'Bearer $accessToken',
        'Client-Id': clientId,
      },
    );

    final users = (response['data'] as List);
    if (users.isNotEmpty) {
      final user = users.first;
      broadcasterId = user['id'] as String;
      print('  ✓ Channel found: ${user['display_name']}');
      print('  ID: $broadcasterId');
      print('  Type: ${user['broadcaster_type']}');
      passed++;
    } else {
      print('  ✗ Channel not found');
      failed++;
    }
  } catch (e) {
    print('  ✗ Get channel failed: $e');
    failed++;
  }
  print('');

  // Test 3: Connect to Twitch IRC anonymously
  print('Test 3: Anonymous IRC Connection');
  try {
    final socket = await WebSocket.connect('wss://irc-ws.chat.twitch.tv:443');

    final messages = <String>[];
    final completer = Completer<bool>();

    socket.listen(
      (data) {
        final lines = (data as String).split('\r\n');
        for (final line in lines) {
          if (line.isEmpty) continue;
          messages.add(line);

          if (line.startsWith('PING')) {
            socket.add(line.replaceFirst('PING', 'PONG'));
          }

          if (line.contains('001') || line.contains('Welcome')) {
            if (!completer.isCompleted) {
              completer.complete(true);
            }
          }
        }
      },
      onError: (e) {
        if (!completer.isCompleted) {
          completer.completeError(e);
        }
      },
    );

    // Request capabilities
    socket.add('CAP REQ :twitch.tv/tags twitch.tv/commands twitch.tv/membership');
    // Anonymous login
    socket.add('NICK justinfan${DateTime.now().millisecondsSinceEpoch % 100000}');

    final success = await completer.future.timeout(
      const Duration(seconds: 10),
      onTimeout: () => false,
    );

    if (success) {
      print('  ✓ Connected to Twitch IRC anonymously');
      passed++;

      // Test 4: Join channel
      print('');
      print('Test 4: Join Channel and Listen for Messages');

      socket.add('JOIN #$testChannel');

      await Future.delayed(const Duration(seconds: 2));

      final joinReceived = messages.any((m) => m.contains('JOIN') && m.contains(testChannel));
      if (joinReceived) {
        print('  ✓ Successfully joined #$testChannel');
        passed++;
      } else {
        print('  ✗ Failed to join channel');
        failed++;
      }

      // Listen for messages for a few seconds
      print('  Listening for chat messages for 15 seconds...');

      await Future.delayed(const Duration(seconds: 15));

      final chatMessages = messages.where((m) => m.contains('PRIVMSG')).toList();

      if (chatMessages.isNotEmpty) {
        print('  ✓ Received ${chatMessages.length} chat messages');
        // Print last message
        final lastMsg = chatMessages.last;
        final match = RegExp(r'display-name=([^;]+)').firstMatch(lastMsg);
        final username = match?.group(1) ?? 'unknown';
        final contentMatch = RegExp(r'PRIVMSG #\w+ :(.+)').firstMatch(lastMsg);
        final content = contentMatch?.group(1) ?? '';
        print('  Last message: <$username> $content');
        passed++;
      } else {
        print('  ! No chat messages received (channel may be inactive)');
      }
    } else {
      print('  ✗ Connection timed out');
      failed++;
    }

    await socket.close();
  } catch (e) {
    print('  ✗ IRC connection failed: $e');
    failed++;
  }
  print('');

  // Test 5: Send a message via API (if token has chat:edit scope)
  print('Test 5: Send Message via Helix API');
  try {
    if (!tokenScopes.contains('chat:edit')) {
      print('  ! Skipped - token does not have chat:edit scope');
    } else if (broadcasterId == null) {
      print('  ! Skipped - broadcaster ID not found');
    } else {
      // Get sender ID
      final senderResponse = await httpGet(
        'https://api.twitch.tv/helix/users',
        {
          'Authorization': 'Bearer $accessToken',
          'Client-Id': clientId,
        },
      );

      final senderId = (senderResponse['data'] as List).first['id'] as String;

      // Send message
      final testMessage = 'Test from Stream Chat ${DateTime.now().millisecondsSinceEpoch % 10000}';

      await httpPost(
        'https://api.twitch.tv/helix/chat/messages',
        {
          'Authorization': 'Bearer $accessToken',
          'Client-Id': clientId,
        },
        {
          'broadcaster_id': broadcasterId,
          'sender_id': senderId,
          'message': testMessage,
        },
      );

      print('  ✓ Message sent successfully: "$testMessage"');
      passed++;
    }
  } catch (e) {
    print('  ✗ Send message failed: $e');
    failed++;
  }
  print('');

  // Test 6: Fetch global emotes
  print('Test 6: Fetch Global Emotes');
  try {
    final response = await httpGet(
      'https://api.twitch.tv/helix/chat/emotes/global',
      {
        'Authorization': 'Bearer $accessToken',
        'Client-Id': clientId,
      },
    );

    final emotes = (response['data'] as List);
    print('  ✓ Retrieved ${emotes.length} global emotes');
    if (emotes.isNotEmpty) {
      final sample = emotes.take(5).map((e) => e['name']).join(', ');
      print('  Sample: $sample');
    }
    passed++;
  } catch (e) {
    print('  ✗ Fetch emotes failed: $e');
    failed++;
  }
  print('');

  // Summary
  print('='.padRight(60, '='));
  print('Results: $passed passed, $failed failed');
  print('='.padRight(60, '='));

  exit(failed > 0 ? 1 : 0);
}
