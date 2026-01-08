import 'package:stream_chat_core/stream_chat_core.dart';

import 'ffz_api.dart';

class FfzEmoteProvider implements EmoteProviderInterface {
  final FfzApi _api;

  FfzEmoteProvider({FfzApi? api}) : _api = api ?? FfzApi();

  @override
  EmoteProvider get provider => EmoteProvider.frankerfacez;

  @override
  Future<List<Emote>> getGlobalEmotes() async {
    return await _api.getGlobalEmotes();
  }

  @override
  Future<List<Emote>> getChannelEmotes({
    required String channelId,
    required PlatformType platform,
  }) async {
    if (platform != PlatformType.twitch) {
      return [];
    }

    final result = await _api.getChannelEmotesById(channelId);
    return result?.emotes ?? [];
  }

  @override
  Stream<EmoteUpdate>? get emoteUpdates => null;

  @override
  Future<void> subscribeToChannel({
    required String channelId,
    required PlatformType platform,
  }) async {
    // FFZ doesn't support real-time updates via WebSocket
  }

  @override
  Future<void> unsubscribeFromChannel({
    required String channelId,
    required PlatformType platform,
  }) async {
    // FFZ doesn't support real-time updates
  }

  @override
  void dispose() {}
}
