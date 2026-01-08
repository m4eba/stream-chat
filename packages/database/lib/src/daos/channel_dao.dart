import 'package:drift/drift.dart';
import 'package:stream_chat_core/stream_chat_core.dart' as core;

import '../database.dart';
import '../tables/channels.dart';

part 'channel_dao.g.dart';

// Re-export core types for convenience
typedef CoreChannel = core.Channel;

@DriftAccessor(tables: [Channels])
class ChannelDao extends DatabaseAccessor<AppDatabase> with _$ChannelDaoMixin {
  ChannelDao(super.db);

  Future<List<Channel>> getAllChannels() {
    return (select(channels)..orderBy([(c) => OrderingTerm.asc(c.sortOrder)])).get();
  }

  Future<List<Channel>> getChannelsByPlatform(core.PlatformType platform) {
    return (select(channels)
          ..where((c) => c.platform.equals(platform.id))
          ..orderBy([(c) => OrderingTerm.asc(c.sortOrder)]))
        .get();
  }

  Future<List<Channel>> getFavoriteChannels() {
    return (select(channels)
          ..where((c) => c.isFavorite.equals(true))
          ..orderBy([(c) => OrderingTerm.asc(c.sortOrder)]))
        .get();
  }

  Future<List<Channel>> getRecentChannels({int limit = 10}) {
    return (select(channels)
          ..where((c) => c.lastVisited.isNotNull())
          ..orderBy([(c) => OrderingTerm.desc(c.lastVisited)])
          ..limit(limit))
        .get();
  }

  Future<Channel?> getChannel(String id, core.PlatformType platform) {
    return (select(channels)
          ..where((c) => c.id.equals(id) & c.platform.equals(platform.id)))
        .getSingleOrNull();
  }

  Stream<List<Channel>> watchAllChannels() {
    return (select(channels)..orderBy([(c) => OrderingTerm.asc(c.sortOrder)])).watch();
  }

  Stream<List<Channel>> watchFavoriteChannels() {
    return (select(channels)
          ..where((c) => c.isFavorite.equals(true))
          ..orderBy([(c) => OrderingTerm.asc(c.sortOrder)]))
        .watch();
  }

  Future<void> insertChannel(ChannelsCompanion channel) {
    return into(channels).insert(channel, mode: InsertMode.insertOrReplace);
  }

  Future<void> updateChannel(Channel channel) {
    return (update(channels)
          ..where((c) => c.id.equals(channel.id) & c.platform.equals(channel.platform)))
        .write(ChannelsCompanion(
          name: Value(channel.name),
          displayName: Value(channel.displayName),
          profileImageUrl: Value(channel.profileImageUrl),
          isFavorite: Value(channel.isFavorite),
          sortOrder: Value(channel.sortOrder),
          updatedAt: Value(DateTime.now()),
        ));
  }

  Future<void> setFavorite(String id, core.PlatformType platform, bool isFavorite) {
    return (update(channels)
          ..where((c) => c.id.equals(id) & c.platform.equals(platform.id)))
        .write(ChannelsCompanion(
          isFavorite: Value(isFavorite),
          updatedAt: Value(DateTime.now()),
        ));
  }

  Future<void> updateLastVisited(String id, core.PlatformType platform) {
    return (update(channels)
          ..where((c) => c.id.equals(id) & c.platform.equals(platform.id)))
        .write(ChannelsCompanion(
          lastVisited: Value(DateTime.now()),
          updatedAt: Value(DateTime.now()),
        ));
  }

  Future<int> deleteChannel(String id, core.PlatformType platform) {
    return (delete(channels)
          ..where((c) => c.id.equals(id) & c.platform.equals(platform.id)))
        .go();
  }

  Future<Channel> upsertChannel(core.Channel channel, {bool setVisited = false}) async {
    final existing = await getChannel(channel.id, channel.platform);

    final companion = ChannelsCompanion(
      id: Value(channel.id),
      platform: Value(channel.platform.id),
      name: Value(channel.name),
      displayName: Value(channel.displayName),
      profileImageUrl: Value(channel.profileImageUrl),
      isFavorite: existing != null ? Value(existing.isFavorite) : const Value(false),
      sortOrder: existing != null ? Value(existing.sortOrder) : const Value(0),
      lastVisited: setVisited ? Value(DateTime.now()) : const Value.absent(),
      updatedAt: Value(DateTime.now()),
    );

    await into(channels).insert(companion, mode: InsertMode.insertOrReplace);
    return (await getChannel(channel.id, channel.platform))!;
  }

  // Open tabs management

  Future<List<Channel>> getOpenChannels() {
    return (select(channels)
          ..where((c) => c.isOpen.equals(true))
          ..orderBy([(c) => OrderingTerm.asc(c.tabOrder)]))
        .get();
  }

  Future<void> setChannelOpen(
    String id,
    core.PlatformType platform, {
    required bool isOpen,
    int? tabOrder,
    String? accountId,
  }) {
    return (update(channels)
          ..where((c) => c.id.equals(id) & c.platform.equals(platform.id)))
        .write(ChannelsCompanion(
          isOpen: Value(isOpen),
          tabOrder: tabOrder != null ? Value(tabOrder) : const Value.absent(),
          accountId: Value(accountId),
          lastVisited: isOpen ? Value(DateTime.now()) : const Value.absent(),
          updatedAt: Value(DateTime.now()),
        ));
  }

  Future<void> closeAllChannels() {
    return (update(channels))
        .write(const ChannelsCompanion(
          isOpen: Value(false),
          tabOrder: Value(0),
          accountId: Value(null),
        ));
  }

  Future<void> saveOpenChannel(
    core.Channel channel, {
    required int tabOrder,
    String? accountId,
  }) async {
    final existing = await getChannel(channel.id, channel.platform);

    final companion = ChannelsCompanion(
      id: Value(channel.id),
      platform: Value(channel.platform.id),
      name: Value(channel.name),
      displayName: Value(channel.displayName),
      profileImageUrl: Value(channel.profileImageUrl),
      isFavorite: existing != null ? Value(existing.isFavorite) : const Value(false),
      sortOrder: existing != null ? Value(existing.sortOrder) : const Value(0),
      isOpen: const Value(true),
      tabOrder: Value(tabOrder),
      accountId: Value(accountId),
      lastVisited: Value(DateTime.now()),
      updatedAt: Value(DateTime.now()),
    );

    await into(channels).insert(companion, mode: InsertMode.insertOrReplace);
  }

  /// Update tab orders for multiple channels in a batch
  Future<void> updateTabOrders(List<({String id, String platform, int order})> updates) async {
    await batch((b) {
      for (final update in updates) {
        b.update(
          channels,
          ChannelsCompanion(
            tabOrder: Value(update.order),
            updatedAt: Value(DateTime.now()),
          ),
          where: (c) => c.id.equals(update.id) & c.platform.equals(update.platform),
        );
      }
    });
  }
}

extension ChannelEntryToCoreChannel on Channel {
  core.Channel toCoreChannel() {
    return core.Channel(
      id: id,
      name: name,
      displayName: displayName,
      platform: core.PlatformType.fromId(platform),
      profileImageUrl: profileImageUrl,
      isFavorite: isFavorite,
    );
  }
}
