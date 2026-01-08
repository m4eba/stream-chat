import 'package:dio/dio.dart';
import 'package:stream_chat_core/stream_chat_core.dart';

class YouTubeApi {
  final String apiKey;
  final Dio _dio;

  static const String _baseUrl = 'https://www.googleapis.com/youtube/v3';

  YouTubeApi({
    required this.apiKey,
    Dio? dio,
  }) : _dio = dio ?? Dio();

  Future<String?> getLiveChatId(
    String channelOrVideoId, {
    String? accessToken,
  }) async {
    // First try to treat it as a video ID
    final videoChat = await _getLiveChatIdFromVideo(channelOrVideoId, accessToken);
    if (videoChat != null) return videoChat;

    // Otherwise try to find the channel's active live stream
    return await _getLiveChatIdFromChannel(channelOrVideoId, accessToken);
  }

  Future<String?> _getLiveChatIdFromVideo(String videoId, String? accessToken) async {
    try {
      final response = await _dio.get(
        '$_baseUrl/videos',
        queryParameters: {
          'part': 'liveStreamingDetails',
          'id': videoId,
          'key': apiKey,
        },
        options: _authOptions(accessToken),
      );

      final data = response.data as Map<String, dynamic>;
      final items = data['items'] as List? ?? [];

      if (items.isEmpty) return null;

      final video = items.first as Map<String, dynamic>;
      final liveDetails = video['liveStreamingDetails'] as Map<String, dynamic>?;

      return liveDetails?['activeLiveChatId'] as String?;
    } catch (_) {
      return null;
    }
  }

  Future<String?> _getLiveChatIdFromChannel(String channelId, String? accessToken) async {
    try {
      // Search for active live broadcasts
      final response = await _dio.get(
        '$_baseUrl/search',
        queryParameters: {
          'part': 'snippet',
          'channelId': channelId,
          'eventType': 'live',
          'type': 'video',
          'key': apiKey,
        },
        options: _authOptions(accessToken),
      );

      final data = response.data as Map<String, dynamic>;
      final items = data['items'] as List? ?? [];

      if (items.isEmpty) return null;

      final video = items.first as Map<String, dynamic>;
      final videoId = video['id']?['videoId'] as String?;

      if (videoId == null) return null;

      return await _getLiveChatIdFromVideo(videoId, accessToken);
    } catch (_) {
      return null;
    }
  }

  Future<YouTubeLiveChatResponse> getLiveChatMessages({
    required String liveChatId,
    String? pageToken,
    String? accessToken,
  }) async {
    final response = await _dio.get(
      '$_baseUrl/liveChat/messages',
      queryParameters: {
        'liveChatId': liveChatId,
        'part': 'snippet,authorDetails',
        if (pageToken != null) 'pageToken': pageToken,
        'key': apiKey,
      },
      options: _authOptions(accessToken),
    );

    final data = response.data as Map<String, dynamic>;

    final items = (data['items'] as List? ?? []).map((item) {
      final i = item as Map<String, dynamic>;
      return _parseChatMessage(i, liveChatId);
    }).toList();

    return YouTubeLiveChatResponse(
      messages: items,
      nextPageToken: data['nextPageToken'] as String?,
      pollingIntervalMillis: data['pollingIntervalMillis'] as int? ?? 5000,
    );
  }

  Future<void> sendMessage({
    required String liveChatId,
    required String message,
    required String accessToken,
  }) async {
    await _dio.post(
      '$_baseUrl/liveChat/messages',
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
      options: _authOptions(accessToken),
    );
  }

  Future<Channel?> getChannel(String channelId, {String? accessToken}) async {
    final response = await _dio.get(
      '$_baseUrl/channels',
      queryParameters: {
        'part': 'snippet,statistics',
        'id': channelId,
        'key': apiKey,
      },
      options: _authOptions(accessToken),
    );

    final data = response.data as Map<String, dynamic>;
    final items = data['items'] as List? ?? [];

    if (items.isEmpty) return null;

    final channel = items.first as Map<String, dynamic>;
    final snippet = channel['snippet'] as Map<String, dynamic>;

    return Channel(
      id: channel['id'] as String,
      name: snippet['customUrl'] as String? ?? channel['id'] as String,
      displayName: snippet['title'] as String,
      platform: PlatformType.youtube,
      profileImageUrl: snippet['thumbnails']?['default']?['url'] as String?,
    );
  }

  Future<List<Channel>> searchChannels(String query, {String? accessToken}) async {
    final response = await _dio.get(
      '$_baseUrl/search',
      queryParameters: {
        'part': 'snippet',
        'q': query,
        'type': 'channel',
        'maxResults': 20,
        'key': apiKey,
      },
      options: _authOptions(accessToken),
    );

    final data = response.data as Map<String, dynamic>;
    final items = data['items'] as List? ?? [];

    return items.map((item) {
      final i = item as Map<String, dynamic>;
      final snippet = i['snippet'] as Map<String, dynamic>;

      return Channel(
        id: i['id']?['channelId'] as String? ?? '',
        name: snippet['channelTitle'] as String? ?? '',
        displayName: snippet['title'] as String? ?? '',
        platform: PlatformType.youtube,
        profileImageUrl: snippet['thumbnails']?['default']?['url'] as String?,
      );
    }).toList();
  }

  ChatMessage _parseChatMessage(Map<String, dynamic> item, String liveChatId) {
    final snippet = item['snippet'] as Map<String, dynamic>;
    final authorDetails = item['authorDetails'] as Map<String, dynamic>;

    final messageId = item['id'] as String;
    final content = snippet['textMessageDetails']?['messageText'] as String? ??
        snippet['displayMessage'] as String? ??
        '';

    final user = ChatUser(
      id: authorDetails['channelId'] as String,
      username: authorDetails['channelUrl'] as String? ?? '',
      displayName: authorDetails['displayName'] as String,
      platform: PlatformType.youtube,
      profileImageUrl: authorDetails['profileImageUrl'] as String?,
      isModerator: authorDetails['isChatModerator'] as bool? ?? false,
      isBroadcaster: authorDetails['isChatOwner'] as bool? ?? false,
      isSubscriber: authorDetails['isChatSponsor'] as bool? ?? false,
    );

    final publishedAt = DateTime.parse(snippet['publishedAt'] as String);

    return ChatMessage(
      id: messageId,
      channelId: liveChatId,
      platform: PlatformType.youtube,
      user: user,
      rawContent: content,
      fragments: [MessageFragment.text(text: content)],
      timestamp: publishedAt,
      type: _getMessageType(snippet['type'] as String?),
    );
  }

  MessageType _getMessageType(String? type) {
    switch (type) {
      case 'superChatEvent':
      case 'superStickerEvent':
        return MessageType.highlighted;
      case 'memberMilestoneChatEvent':
      case 'newSponsorEvent':
        return MessageType.subscription;
      default:
        return MessageType.chat;
    }
  }

  Options _authOptions(String? accessToken) {
    if (accessToken == null) return Options();

    return Options(
      headers: {
        'Authorization': 'Bearer $accessToken',
      },
    );
  }
}

class YouTubeLiveChatResponse {
  final List<ChatMessage> messages;
  final String? nextPageToken;
  final int pollingIntervalMillis;

  const YouTubeLiveChatResponse({
    required this.messages,
    this.nextPageToken,
    required this.pollingIntervalMillis,
  });
}
