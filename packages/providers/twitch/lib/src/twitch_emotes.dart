import 'package:dio/dio.dart';
import 'package:stream_chat_core/stream_chat_core.dart';

class TwitchEmoteService {
  final String clientId;
  final Dio _dio;

  static const String _helixUrl = 'https://api.twitch.tv/helix';

  TwitchEmoteService({
    required this.clientId,
    Dio? dio,
  }) : _dio = dio ?? Dio();

  Future<List<Emote>> getGlobalEmotes(String accessToken) async {
    final response = await _dio.get(
      '$_helixUrl/chat/emotes/global',
      options: Options(
        headers: {
          'Authorization': 'Bearer $accessToken',
          'Client-Id': clientId,
        },
      ),
    );

    final data = response.data as Map<String, dynamic>;
    final emotes = data['data'] as List;
    final template = data['template'] as String;

    return emotes.map((e) => _parseEmote(e, template, EmoteScope.global)).toList();
  }

  Future<List<Emote>> getChannelEmotes(
    String broadcasterId,
    String accessToken,
  ) async {
    final response = await _dio.get(
      '$_helixUrl/chat/emotes',
      queryParameters: {'broadcaster_id': broadcasterId},
      options: Options(
        headers: {
          'Authorization': 'Bearer $accessToken',
          'Client-Id': clientId,
        },
      ),
    );

    final data = response.data as Map<String, dynamic>;
    final emotes = data['data'] as List;
    final template = data['template'] as String;

    return emotes
        .map((e) => _parseEmote(e, template, EmoteScope.channel, broadcasterId))
        .toList();
  }

  Future<List<Emote>> getEmoteSets(
    List<String> emoteSetIds,
    String accessToken,
  ) async {
    if (emoteSetIds.isEmpty) return [];

    final response = await _dio.get(
      '$_helixUrl/chat/emotes/set',
      queryParameters: {'emote_set_id': emoteSetIds},
      options: Options(
        headers: {
          'Authorization': 'Bearer $accessToken',
          'Client-Id': clientId,
        },
      ),
    );

    final data = response.data as Map<String, dynamic>;
    final emotes = data['data'] as List;
    final template = data['template'] as String;

    return emotes.map((e) => _parseEmote(e, template, EmoteScope.shared)).toList();
  }

  Emote _parseEmote(
    dynamic emoteData,
    String template,
    EmoteScope scope, [
    String? channelId,
  ]) {
    final emote = emoteData as Map<String, dynamic>;
    final id = emote['id'] as String;
    final name = emote['name'] as String;
    final format = (emote['format'] as List?)?.cast<String>() ?? ['static'];
    final isAnimated = format.contains('animated');

    final effectiveFormat = isAnimated ? 'animated' : 'static';

    return Emote(
      id: id,
      code: name,
      provider: EmoteProvider.twitch,
      scope: scope,
      channelId: channelId,
      urls: EmoteUrls(
        url1x: template
            .replaceAll('{{id}}', id)
            .replaceAll('{{format}}', effectiveFormat)
            .replaceAll('{{theme_mode}}', 'dark')
            .replaceAll('{{scale}}', '1.0'),
        url2x: template
            .replaceAll('{{id}}', id)
            .replaceAll('{{format}}', effectiveFormat)
            .replaceAll('{{theme_mode}}', 'dark')
            .replaceAll('{{scale}}', '2.0'),
        url4x: template
            .replaceAll('{{id}}', id)
            .replaceAll('{{format}}', effectiveFormat)
            .replaceAll('{{theme_mode}}', 'dark')
            .replaceAll('{{scale}}', '3.0'),
      ),
      isAnimated: isAnimated,
      ownerUsername: emote['owner_id'] as String?,
    );
  }

  EmoteUrls buildEmoteUrls(String emoteId, {bool animated = false}) {
    final format = animated ? 'animated' : 'default';
    const theme = 'dark';

    return EmoteUrls(
      url1x: 'https://static-cdn.jtvnw.net/emoticons/v2/$emoteId/$format/$theme/1.0',
      url2x: 'https://static-cdn.jtvnw.net/emoticons/v2/$emoteId/$format/$theme/2.0',
      url4x: 'https://static-cdn.jtvnw.net/emoticons/v2/$emoteId/$format/$theme/3.0',
    );
  }
}
