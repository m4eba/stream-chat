import 'package:drift/drift.dart';
import 'package:stream_chat_core/stream_chat_core.dart' as core;

import '../database.dart';
import '../tables/emotes.dart';

part 'emote_dao.g.dart';

// Re-export core types for convenience
typedef CoreEmote = core.Emote;

@DriftAccessor(tables: [Emotes])
class EmoteDao extends DatabaseAccessor<AppDatabase> with _$EmoteDaoMixin {
  EmoteDao(super.db);

  Future<List<Emote>> getGlobalEmotes(core.EmoteProvider provider) {
    return (select(emotes)
          ..where((e) =>
              e.provider.equals(provider.id) & e.scope.equals(core.EmoteScope.global.name))
          ..where((e) => e.expiresAt.isBiggerThanValue(DateTime.now())))
        .get();
  }

  Future<List<Emote>> getChannelEmotes(
    String channelId,
    core.PlatformType platform,
    core.EmoteProvider provider,
  ) {
    return (select(emotes)
          ..where((e) =>
              e.provider.equals(provider.id) &
              e.channelId.equals(channelId) &
              e.platform.equals(platform.id) &
              e.scope.equals(core.EmoteScope.channel.name))
          ..where((e) => e.expiresAt.isBiggerThanValue(DateTime.now())))
        .get();
  }

  Future<List<Emote>> getAllEmotesForChannel(
    String channelId,
    core.PlatformType platform,
  ) {
    return (select(emotes)
          ..where((e) =>
              (e.scope.equals(core.EmoteScope.global.name)) |
              (e.channelId.equals(channelId) & e.platform.equals(platform.id)))
          ..where((e) => e.expiresAt.isBiggerThanValue(DateTime.now())))
        .get();
  }

  Future<Emote?> getEmoteByCode(String code) {
    return (select(emotes)
          ..where((e) => e.code.equals(code))
          ..where((e) => e.expiresAt.isBiggerThanValue(DateTime.now()))
          ..limit(1))
        .getSingleOrNull();
  }

  Future<void> insertEmote(EmotesCompanion emote) {
    return into(emotes).insert(emote, mode: InsertMode.insertOrReplace);
  }

  Future<void> insertEmotes(List<EmotesCompanion> emoteList) async {
    await batch((batch) {
      batch.insertAll(emotes, emoteList, mode: InsertMode.insertOrReplace);
    });
  }

  Future<int> deleteEmote(String id, core.EmoteProvider provider) {
    return (delete(emotes)
          ..where((e) => e.id.equals(id) & e.provider.equals(provider.id)))
        .go();
  }

  Future<int> deleteChannelEmotes(
    String channelId,
    core.PlatformType platform,
    core.EmoteProvider provider,
  ) {
    return (delete(emotes)
          ..where((e) =>
              e.channelId.equals(channelId) &
              e.platform.equals(platform.id) &
              e.provider.equals(provider.id)))
        .go();
  }

  Future<int> deleteExpiredEmotes() {
    return (delete(emotes)..where((e) => e.expiresAt.isSmallerThanValue(DateTime.now())))
        .go();
  }

  Future<int> deleteAllEmotesForProvider(core.EmoteProvider provider) {
    return (delete(emotes)..where((e) => e.provider.equals(provider.id))).go();
  }

  Future<bool> hasValidCache(
    String? channelId,
    core.PlatformType? platform,
    core.EmoteProvider provider,
    core.EmoteScope scope,
  ) async {
    final query = select(emotes)
      ..where((e) => e.provider.equals(provider.id) & e.scope.equals(scope.name))
      ..where((e) => e.expiresAt.isBiggerThanValue(DateTime.now()))
      ..limit(1);

    if (channelId != null && platform != null) {
      query.where((e) => e.channelId.equals(channelId) & e.platform.equals(platform.id));
    }

    final result = await query.getSingleOrNull();
    return result != null;
  }
}

extension CoreEmoteToCompanion on core.Emote {
  EmotesCompanion toCompanion({
    Duration cacheDuration = const Duration(hours: 1),
    core.PlatformType? platform,
  }) {
    return EmotesCompanion(
      id: Value(id),
      code: Value(code),
      provider: Value(provider.id),
      scope: Value(scope.name),
      channelId: Value(channelId),
      platform: Value(platform?.id),
      url1x: Value(urls.url1x),
      url2x: Value(urls.url2x),
      url4x: Value(urls.url4x),
      isAnimated: Value(isAnimated),
      isZeroWidth: Value(isZeroWidth),
      ownerUsername: Value(ownerUsername),
      addedAt: Value(addedAt),
      expiresAt: Value(DateTime.now().add(cacheDuration)),
    );
  }
}

extension EmoteEntryToCoreEmote on Emote {
  core.Emote toCoreEmote() {
    return core.Emote(
      id: id,
      code: code,
      provider: core.EmoteProvider.values.firstWhere(
        (p) => p.id == provider,
        orElse: () => core.EmoteProvider.twitch,
      ),
      scope: core.EmoteScope.values.firstWhere(
        (s) => s.name == scope,
        orElse: () => core.EmoteScope.global,
      ),
      channelId: channelId,
      urls: core.EmoteUrls(
        url1x: url1x,
        url2x: url2x,
        url4x: url4x,
      ),
      isAnimated: isAnimated,
      isZeroWidth: isZeroWidth,
      ownerUsername: ownerUsername,
      addedAt: addedAt,
    );
  }
}
