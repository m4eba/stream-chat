import '../models/emote.dart';
import '../models/platform_type.dart';

abstract class EmoteProviderInterface {
  EmoteProvider get provider;

  Future<List<Emote>> getGlobalEmotes();

  Future<List<Emote>> getChannelEmotes({
    required String channelId,
    required PlatformType platform,
  });

  Stream<EmoteUpdate>? get emoteUpdates;

  Future<void> subscribeToChannel({
    required String channelId,
    required PlatformType platform,
  });

  Future<void> unsubscribeFromChannel({
    required String channelId,
    required PlatformType platform,
  });

  void dispose();
}

abstract class EmoteService {
  Future<Map<String, Emote>> getEmotesForChannel({
    required String channelId,
    required PlatformType platform,
  });

  Future<Emote?> getEmoteByCode(
    String code, {
    required String channelId,
    required PlatformType platform,
  });

  Stream<EmoteUpdate> get emoteUpdates;

  Future<void> subscribeToChannel({
    required String channelId,
    required PlatformType platform,
  });

  Future<void> unsubscribeFromChannel({
    required String channelId,
    required PlatformType platform,
  });

  Future<void> refreshEmotes({
    required String channelId,
    required PlatformType platform,
  });

  void dispose();
}
