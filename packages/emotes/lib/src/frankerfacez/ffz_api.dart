import 'package:dio/dio.dart';
import 'package:stream_chat_core/stream_chat_core.dart';

class FfzApi {
  final Dio _dio;

  static const String _baseUrl = 'https://api.frankerfacez.com/v1';

  FfzApi({Dio? dio}) : _dio = dio ?? Dio();

  Future<List<Emote>> getGlobalEmotes() async {
    final response = await _dio.get('$_baseUrl/set/global');
    final data = response.data as Map<String, dynamic>;

    final defaultSets = data['default_sets'] as List? ?? [];
    final sets = data['sets'] as Map<String, dynamic>? ?? {};

    final emotes = <Emote>[];

    for (final setId in defaultSets) {
      final setData = sets[setId.toString()] as Map<String, dynamic>?;
      if (setData == null) continue;

      final setEmotes = setData['emoticons'] as List? ?? [];
      emotes.addAll(
        setEmotes.map((e) => _parseEmote(e, EmoteScope.global)),
      );
    }

    return emotes;
  }

  Future<FfzChannelData?> getChannelEmotes(String channelName) async {
    try {
      final response = await _dio.get('$_baseUrl/room/$channelName');
      final data = response.data as Map<String, dynamic>;

      final room = data['room'] as Map<String, dynamic>;
      final sets = data['sets'] as Map<String, dynamic>? ?? {};

      final emotes = <Emote>[];
      final channelId = room['twitch_id']?.toString() ?? channelName;

      for (final setData in sets.values) {
        final set = setData as Map<String, dynamic>;
        final setEmotes = set['emoticons'] as List? ?? [];
        emotes.addAll(
          setEmotes.map((e) => _parseEmote(e, EmoteScope.channel, channelId)),
        );
      }

      return FfzChannelData(
        roomId: room['_id'] as int,
        twitchId: room['twitch_id'] as int?,
        displayName: room['display_name'] as String?,
        emotes: emotes,
      );
    } on DioException catch (e) {
      if (e.response?.statusCode == 404) {
        return null;
      }
      rethrow;
    }
  }

  Future<FfzChannelData?> getChannelEmotesById(String twitchId) async {
    try {
      final response = await _dio.get('$_baseUrl/room/id/$twitchId');
      final data = response.data as Map<String, dynamic>;

      final room = data['room'] as Map<String, dynamic>;
      final sets = data['sets'] as Map<String, dynamic>? ?? {};

      final emotes = <Emote>[];

      for (final setData in sets.values) {
        final set = setData as Map<String, dynamic>;
        final setEmotes = set['emoticons'] as List? ?? [];
        emotes.addAll(
          setEmotes.map((e) => _parseEmote(e, EmoteScope.channel, twitchId)),
        );
      }

      return FfzChannelData(
        roomId: room['_id'] as int,
        twitchId: room['twitch_id'] as int?,
        displayName: room['display_name'] as String?,
        emotes: emotes,
      );
    } on DioException catch (e) {
      if (e.response?.statusCode == 404) {
        return null;
      }
      rethrow;
    }
  }

  Emote _parseEmote(dynamic data, EmoteScope scope, [String? channelId]) {
    final emote = data as Map<String, dynamic>;
    final id = emote['id'].toString();
    final code = emote['name'] as String;
    final urls = emote['urls'] as Map<String, dynamic>;

    final animated = emote['animated'] as Map<String, dynamic>?;
    final isAnimated = animated != null;

    final effectiveUrls = isAnimated ? animated! : urls;

    return Emote(
      id: id,
      code: code,
      provider: EmoteProvider.frankerfacez,
      scope: scope,
      channelId: channelId,
      urls: EmoteUrls(
        url1x: _fixUrl(effectiveUrls['1'] as String?),
        url2x: _fixUrl(effectiveUrls['2'] as String?),
        url4x: _fixUrl(effectiveUrls['4'] as String?),
      ),
      isAnimated: isAnimated,
      ownerUsername: emote['owner']?['display_name'] as String?,
    );
  }

  String _fixUrl(String? url) {
    if (url == null) return '';
    if (url.startsWith('//')) {
      return 'https:$url';
    }
    return url;
  }
}

class FfzChannelData {
  final int roomId;
  final int? twitchId;
  final String? displayName;
  final List<Emote> emotes;

  const FfzChannelData({
    required this.roomId,
    this.twitchId,
    this.displayName,
    required this.emotes,
  });
}
