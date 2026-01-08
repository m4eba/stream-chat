import 'package:dio/dio.dart';
import 'package:stream_chat_core/stream_chat_core.dart';

class TwitchApi {
  final String clientId;
  final Dio _dio;

  static const String _baseUrl = 'https://api.twitch.tv/helix';

  TwitchApi({
    required this.clientId,
    Dio? dio,
  }) : _dio = dio ?? Dio();

  Future<Channel?> getChannel(String login, String accessToken) async {
    final response = await _dio.get(
      '$_baseUrl/users',
      queryParameters: {'login': login},
      options: _authOptions(accessToken),
    );

    final data = response.data as Map<String, dynamic>;
    final users = data['data'] as List;

    if (users.isEmpty) return null;

    final user = users.first as Map<String, dynamic>;

    final streamResponse = await _dio.get(
      '$_baseUrl/streams',
      queryParameters: {'user_id': user['id']},
      options: _authOptions(accessToken),
    );

    final streamData = streamResponse.data as Map<String, dynamic>;
    final streams = streamData['data'] as List;

    final isLive = streams.isNotEmpty;
    final stream = isLive ? streams.first as Map<String, dynamic> : null;

    return Channel(
      id: user['id'],
      name: user['login'],
      displayName: user['display_name'],
      platform: PlatformType.twitch,
      profileImageUrl: user['profile_image_url'],
      isLive: isLive,
      viewerCount: stream?['viewer_count'],
      gameName: stream?['game_name'],
      streamTitle: stream?['title'],
    );
  }

  Future<List<Channel>> searchChannels(
    String query,
    String accessToken, {
    int limit = 20,
  }) async {
    final response = await _dio.get(
      '$_baseUrl/search/channels',
      queryParameters: {
        'query': query,
        'first': limit,
      },
      options: _authOptions(accessToken),
    );

    final data = response.data as Map<String, dynamic>;
    final channels = data['data'] as List;

    return channels.map((c) {
      final channel = c as Map<String, dynamic>;
      return Channel(
        id: channel['id'],
        name: channel['broadcaster_login'],
        displayName: channel['display_name'],
        platform: PlatformType.twitch,
        profileImageUrl: channel['thumbnail_url'],
        isLive: channel['is_live'],
        gameName: channel['game_name'],
        streamTitle: channel['title'],
      );
    }).toList();
  }

  Future<Map<String, String>> getGlobalBadges(String accessToken) async {
    final response = await _dio.get(
      '$_baseUrl/chat/badges/global',
      options: _authOptions(accessToken),
    );

    final data = response.data as Map<String, dynamic>;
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

  Future<Map<String, String>> getChannelBadges(
    String broadcasterId,
    String accessToken,
  ) async {
    final response = await _dio.get(
      '$_baseUrl/chat/badges',
      queryParameters: {'broadcaster_id': broadcasterId},
      options: _authOptions(accessToken),
    );

    final data = response.data as Map<String, dynamic>;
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

  Future<List<Emote>> getGlobalEmotes(String accessToken) async {
    final response = await _dio.get(
      '$_baseUrl/chat/emotes/global',
      options: _authOptions(accessToken),
    );

    final data = response.data as Map<String, dynamic>;
    final emotes = data['data'] as List;

    return emotes.map((e) {
      final emote = e as Map<String, dynamic>;
      final images = emote['images'] as Map<String, dynamic>;

      return Emote(
        id: emote['id'],
        code: emote['name'],
        provider: EmoteProvider.twitch,
        scope: EmoteScope.global,
        urls: EmoteUrls(
          url1x: images['url_1x'],
          url2x: images['url_2x'],
          url4x: images['url_4x'],
        ),
        isAnimated: emote['format']?.contains('animated') ?? false,
      );
    }).toList();
  }

  Future<List<Emote>> getChannelEmotes(
    String broadcasterId,
    String accessToken,
  ) async {
    final response = await _dio.get(
      '$_baseUrl/chat/emotes',
      queryParameters: {'broadcaster_id': broadcasterId},
      options: _authOptions(accessToken),
    );

    final data = response.data as Map<String, dynamic>;
    final emotes = data['data'] as List;

    return emotes.map((e) {
      final emote = e as Map<String, dynamic>;
      final images = emote['images'] as Map<String, dynamic>;

      return Emote(
        id: emote['id'],
        code: emote['name'],
        provider: EmoteProvider.twitch,
        scope: EmoteScope.channel,
        channelId: broadcasterId,
        urls: EmoteUrls(
          url1x: images['url_1x'],
          url2x: images['url_2x'],
          url4x: images['url_4x'],
        ),
        isAnimated: emote['format']?.contains('animated') ?? false,
      );
    }).toList();
  }

  Future<void> sendChatMessage(
    String broadcasterId,
    String senderId,
    String message,
    String accessToken,
  ) async {
    await _dio.post(
      '$_baseUrl/chat/messages',
      data: {
        'broadcaster_id': broadcasterId,
        'sender_id': senderId,
        'message': message,
      },
      options: _authOptions(accessToken),
    );
  }

  Options _authOptions(String accessToken) {
    return Options(
      headers: {
        'Authorization': 'Bearer $accessToken',
        'Client-Id': clientId,
      },
    );
  }
}
