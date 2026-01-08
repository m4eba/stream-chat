import 'package:dio/dio.dart';
import 'package:stream_chat_core/stream_chat_core.dart';

class SevenTvApi {
  final Dio _dio;

  static const String _baseUrl = 'https://7tv.io/v3';
  static const String _gqlUrl = 'https://7tv.io/v3/gql';

  SevenTvApi({Dio? dio}) : _dio = dio ?? Dio();

  Future<List<Emote>> getGlobalEmotes() async {
    final response = await _dio.get('$_baseUrl/emote-sets/global');
    final data = response.data as Map<String, dynamic>;
    final emotes = data['emotes'] as List? ?? [];

    return emotes.map((e) => _parseEmote(e, EmoteScope.global)).toList();
  }

  Future<SevenTvUserData?> getUserByTwitchId(String twitchId) async {
    try {
      final response = await _dio.get('$_baseUrl/users/twitch/$twitchId');
      final data = response.data as Map<String, dynamic>;

      final emoteSetId = data['emote_set']?['id'] as String?;
      final emotes = (data['emote_set']?['emotes'] as List?)
              ?.map((e) => _parseEmote(e, EmoteScope.channel, twitchId))
              .toList() ??
          [];

      return SevenTvUserData(
        id: data['id'] as String,
        twitchId: twitchId,
        emoteSetId: emoteSetId,
        emotes: emotes,
      );
    } on DioException catch (e) {
      if (e.response?.statusCode == 404) {
        return null;
      }
      rethrow;
    }
  }

  Future<List<Emote>> getEmoteSet(String emoteSetId) async {
    final response = await _dio.get('$_baseUrl/emote-sets/$emoteSetId');
    final data = response.data as Map<String, dynamic>;
    final emotes = data['emotes'] as List? ?? [];

    return emotes.map((e) => _parseEmote(e, EmoteScope.channel)).toList();
  }

  Future<Emote?> getEmoteById(String emoteId) async {
    try {
      final response = await _dio.get('$_baseUrl/emotes/$emoteId');
      final data = response.data as Map<String, dynamic>;
      return _parseEmoteData(data, EmoteScope.global);
    } on DioException catch (e) {
      if (e.response?.statusCode == 404) {
        return null;
      }
      rethrow;
    }
  }

  Emote _parseEmote(dynamic data, EmoteScope scope, [String? channelId]) {
    final emote = data as Map<String, dynamic>;
    final emoteData = emote['data'] as Map<String, dynamic>? ?? emote;

    return _parseEmoteData(
      emoteData,
      scope,
      channelId,
      emote['name'] as String?,
    );
  }

  Emote _parseEmoteData(
    Map<String, dynamic> data,
    EmoteScope scope, [
    String? channelId,
    String? name,
  ]) {
    final id = data['id'] as String;
    final code = name ?? data['name'] as String;
    final animated = data['animated'] as bool? ?? false;
    final host = data['host'] as Map<String, dynamic>?;
    final hostUrl = host?['url'] as String? ?? '//cdn.7tv.app/emote/$id';

    final files = host?['files'] as List? ?? [];
    final urls = _buildUrls(hostUrl, files, animated);

    final flags = data['flags'] as int? ?? 0;
    final isZeroWidth = (flags & 256) != 0;

    return Emote(
      id: id,
      code: code,
      provider: EmoteProvider.seventv,
      scope: scope,
      channelId: channelId,
      urls: urls,
      isAnimated: animated,
      isZeroWidth: isZeroWidth,
      ownerUsername: data['owner']?['display_name'] as String?,
    );
  }

  EmoteUrls _buildUrls(String hostUrl, List files, bool animated) {
    final baseUrl = hostUrl.startsWith('//') ? 'https:$hostUrl' : hostUrl;
    // Use webp for better compatibility (avif not well supported in Flutter)
    const format = 'webp';

    String? url1x;
    String? url2x;
    String? url4x;

    for (final file in files) {
      final f = file as Map<String, dynamic>;
      final name = f['name'] as String;
      final fileFormat = f['format'] as String?;

      if (fileFormat != format) continue;

      if (name.contains('1x')) {
        url1x = '$baseUrl/$name';
      } else if (name.contains('2x')) {
        url2x = '$baseUrl/$name';
      } else if (name.contains('4x') || name.contains('3x')) {
        url4x = '$baseUrl/$name';
      }
    }

    return EmoteUrls(
      url1x: url1x ?? '$baseUrl/1x.$format',
      url2x: url2x ?? '$baseUrl/2x.$format',
      url4x: url4x ?? '$baseUrl/4x.$format',
    );
  }
}

class SevenTvUserData {
  final String id;
  final String twitchId;
  final String? emoteSetId;
  final List<Emote> emotes;

  const SevenTvUserData({
    required this.id,
    required this.twitchId,
    this.emoteSetId,
    required this.emotes,
  });
}
