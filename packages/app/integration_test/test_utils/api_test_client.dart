import 'package:dio/dio.dart';

class TwitchTestClient {
  final String clientId;
  final String accessToken;
  final Dio _dio;

  TwitchTestClient({
    required this.clientId,
    required this.accessToken,
    Dio? dio,
  }) : _dio = dio ?? Dio();

  Future<void> sendMessage(String channelId, String message) async {
    // Get the broadcaster ID first
    final userResponse = await _dio.get(
      'https://api.twitch.tv/helix/users',
      queryParameters: {'login': channelId},
      options: _authOptions(),
    );

    final users = (userResponse.data['data'] as List);
    if (users.isEmpty) {
      throw Exception('Channel not found: $channelId');
    }

    final broadcasterId = users.first['id'] as String;

    // Get sender's user ID
    final senderResponse = await _dio.get(
      'https://api.twitch.tv/helix/users',
      options: _authOptions(),
    );

    final senderId = (senderResponse.data['data'] as List).first['id'] as String;

    // Send the message via Helix API
    await _dio.post(
      'https://api.twitch.tv/helix/chat/messages',
      data: {
        'broadcaster_id': broadcasterId,
        'sender_id': senderId,
        'message': message,
      },
      options: _authOptions(),
    );
  }

  Future<Map<String, dynamic>> validateToken() async {
    final response = await _dio.get(
      'https://id.twitch.tv/oauth2/validate',
      options: Options(
        headers: {'Authorization': 'OAuth $accessToken'},
      ),
    );
    return response.data as Map<String, dynamic>;
  }

  Future<Map<String, dynamic>> getCurrentUser() async {
    final response = await _dio.get(
      'https://api.twitch.tv/helix/users',
      options: _authOptions(),
    );

    final users = (response.data['data'] as List);
    if (users.isEmpty) {
      throw Exception('Could not get current user');
    }

    return users.first as Map<String, dynamic>;
  }

  Options _authOptions() {
    return Options(
      headers: {
        'Authorization': 'Bearer $accessToken',
        'Client-Id': clientId,
      },
    );
  }
}

class YouTubeTestClient {
  final String apiKey;
  final String accessToken;
  final Dio _dio;

  YouTubeTestClient({
    required this.apiKey,
    required this.accessToken,
    Dio? dio,
  }) : _dio = dio ?? Dio();

  Future<void> sendMessage(String liveChatId, String message) async {
    await _dio.post(
      'https://www.googleapis.com/youtube/v3/liveChat/messages',
      queryParameters: {
        'part': 'snippet',
        'key': apiKey,
      },
      data: {
        'snippet': {
          'liveChatId': liveChatId,
          'type': 'textMessageEvent',
          'textMessageDetails': {
            'messageText': message,
          },
        },
      },
      options: Options(
        headers: {'Authorization': 'Bearer $accessToken'},
      ),
    );
  }

  Future<String?> getLiveChatId(String videoId) async {
    final response = await _dio.get(
      'https://www.googleapis.com/youtube/v3/videos',
      queryParameters: {
        'part': 'liveStreamingDetails',
        'id': videoId,
        'key': apiKey,
      },
      options: Options(
        headers: {'Authorization': 'Bearer $accessToken'},
      ),
    );

    final items = response.data['items'] as List? ?? [];
    if (items.isEmpty) return null;

    return items.first['liveStreamingDetails']?['activeLiveChatId'] as String?;
  }
}
