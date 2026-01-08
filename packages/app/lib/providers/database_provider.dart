import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:stream_chat_database/stream_chat_database.dart';

final databaseProvider = Provider<AppDatabase>((ref) {
  final db = AppDatabase();
  ref.onDispose(() => db.close());
  return db;
});

final accountDaoProvider = Provider<AccountDao>((ref) {
  return ref.watch(databaseProvider).accountDao;
});

final messageDaoProvider = Provider<MessageDao>((ref) {
  return ref.watch(databaseProvider).messageDao;
});

final emoteDaoProvider = Provider<EmoteDao>((ref) {
  return ref.watch(databaseProvider).emoteDao;
});

final channelDaoProvider = Provider<ChannelDao>((ref) {
  return ref.watch(databaseProvider).channelDao;
});
