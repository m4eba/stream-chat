import 'package:dio/dio.dart';
import 'package:stream_chat_core/stream_chat_core.dart';

class BttvApi {
  final Dio _dio;

  static const String _baseUrl = 'https://api.betterttv.net/3';

  BttvApi({Dio? dio}) : _dio = dio ?? Dio();

  Future<List<Emote>> getGlobalEmotes() async {
    final response = await _dio.get('$_baseUrl/cached/emotes/global');
    final emotes = response.data as List;

    return emotes.map((e) => _parseEmote(e, EmoteScope.global)).toList();
  }

  Future<BttvChannelEmotes> getChannelEmotes(String channelId) async {
    try {
      final response = await _dio.get('$_baseUrl/cached/users/twitch/$channelId');
      final data = response.data as Map<String, dynamic>;

      final channelEmotes = (data['channelEmotes'] as List?)
              ?.map((e) => _parseEmote(e, EmoteScope.channel, channelId))
              .toList() ??
          [];

      final sharedEmotes = (data['sharedEmotes'] as List?)
              ?.map((e) => _parseEmote(e, EmoteScope.shared, channelId))
              .toList() ??
          [];

      return BttvChannelEmotes(
        channelEmotes: channelEmotes,
        sharedEmotes: sharedEmotes,
      );
    } on DioException catch (e) {
      if (e.response?.statusCode == 404) {
        return const BttvChannelEmotes(channelEmotes: [], sharedEmotes: []);
      }
      rethrow;
    }
  }

  Emote _parseEmote(dynamic data, EmoteScope scope, [String? channelId]) {
    final emote = data as Map<String, dynamic>;
    final id = emote['id'] as String;
    final code = emote['code'] as String;
    final imageType = emote['imageType'] as String? ?? 'png';
    final isAnimated = imageType == 'gif';

    return Emote(
      id: id,
      code: code,
      provider: EmoteProvider.betterttv,
      scope: scope,
      channelId: channelId,
      urls: EmoteUrls(
        url1x: 'https://cdn.betterttv.net/emote/$id/1x',
        url2x: 'https://cdn.betterttv.net/emote/$id/2x',
        url4x: 'https://cdn.betterttv.net/emote/$id/3x',
      ),
      isAnimated: isAnimated,
      isZeroWidth: _isZeroWidthEmote(code),
      ownerUsername: emote['user']?['displayName'] as String?,
    );
  }

  bool _isZeroWidthEmote(String code) {
    const zeroWidthEmotes = [
      'SoSnowy',
      'IceCold',
      'SantaHat',
      'TopHat',
      'ReinDeer',
      'CandyCane',
      'cvMask',
      'cvHazmat',
    ];
    return zeroWidthEmotes.contains(code);
  }
}

class BttvChannelEmotes {
  final List<Emote> channelEmotes;
  final List<Emote> sharedEmotes;

  const BttvChannelEmotes({
    required this.channelEmotes,
    required this.sharedEmotes,
  });

  List<Emote> get allEmotes => [...channelEmotes, ...sharedEmotes];
}
