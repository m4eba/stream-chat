import 'dart:async';

import 'package:stream_chat_core/stream_chat_core.dart';

import 'seventv_api.dart';
import 'seventv_eventapi.dart';

class SevenTvEmoteProvider implements EmoteProviderInterface {
  final SevenTvApi _api;
  final SevenTvEventApi _eventApi;

  final Map<String, String?> _channelEmoteSetIds = {};

  SevenTvEmoteProvider({
    SevenTvApi? api,
    SevenTvEventApi? eventApi,
  })  : _api = api ?? SevenTvApi(),
        _eventApi = eventApi ?? SevenTvEventApi();

  @override
  EmoteProvider get provider => EmoteProvider.seventv;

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

    final userData = await _api.getUserByTwitchId(channelId);
    if (userData == null) {
      return [];
    }

    _channelEmoteSetIds[channelId] = userData.emoteSetId;
    return userData.emotes;
  }

  @override
  Stream<EmoteUpdate>? get emoteUpdates => _eventApi.emoteUpdates;

  @override
  Future<void> subscribeToChannel({
    required String channelId,
    required PlatformType platform,
  }) async {
    if (platform != PlatformType.twitch) return;

    var emoteSetId = _channelEmoteSetIds[channelId];

    if (emoteSetId == null) {
      final userData = await _api.getUserByTwitchId(channelId);
      emoteSetId = userData?.emoteSetId;
      _channelEmoteSetIds[channelId] = emoteSetId;
    }

    if (emoteSetId != null) {
      await _eventApi.subscribeToEmoteSet(emoteSetId, channelId);
    }
  }

  @override
  Future<void> unsubscribeFromChannel({
    required String channelId,
    required PlatformType platform,
  }) async {
    final emoteSetId = _channelEmoteSetIds[channelId];
    if (emoteSetId != null) {
      await _eventApi.unsubscribeFromEmoteSet(emoteSetId);
    }
  }

  @override
  void dispose() {
    _eventApi.dispose();
  }
}
