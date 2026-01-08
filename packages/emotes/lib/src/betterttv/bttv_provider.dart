import 'package:stream_chat_core/stream_chat_core.dart';

import 'bttv_api.dart';

class BttvEmoteProvider implements EmoteProviderInterface {
  final BttvApi _api;

  BttvEmoteProvider({BttvApi? api}) : _api = api ?? BttvApi();

  @override
  EmoteProvider get provider => EmoteProvider.betterttv;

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

    final result = await _api.getChannelEmotes(channelId);
    return result.allEmotes;
  }

  @override
  Stream<EmoteUpdate>? get emoteUpdates => null;

  @override
  Future<void> subscribeToChannel({
    required String channelId,
    required PlatformType platform,
  }) async {
    // BTTV doesn't support real-time updates
  }

  @override
  Future<void> unsubscribeFromChannel({
    required String channelId,
    required PlatformType platform,
  }) async {
    // BTTV doesn't support real-time updates
  }

  @override
  void dispose() {}
}
