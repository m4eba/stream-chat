import 'dart:io';

import 'package:drift/drift.dart';
import 'package:drift/native.dart';
import 'package:path/path.dart' as p;
import 'package:path_provider/path_provider.dart';

import 'tables/accounts.dart';
import 'tables/messages.dart';
import 'tables/emotes.dart';
import 'tables/channels.dart';
import 'daos/account_dao.dart';
import 'daos/message_dao.dart';
import 'daos/emote_dao.dart';
import 'daos/channel_dao.dart';

part 'database.g.dart';

@DriftDatabase(
  tables: [Accounts, Messages, Emotes, Channels],
  daos: [AccountDao, MessageDao, EmoteDao, ChannelDao],
)
class AppDatabase extends _$AppDatabase {
  AppDatabase() : super(_openConnection());

  AppDatabase.forTesting(super.e);

  @override
  int get schemaVersion => 3;

  @override
  MigrationStrategy get migration {
    return MigrationStrategy(
      onCreate: (Migrator m) async {
        await m.createAll();
      },
      onUpgrade: (Migrator m, int from, int to) async {
        if (from < 2) {
          // Add new columns for open tabs tracking
          await m.addColumn(channels, channels.isOpen);
          await m.addColumn(channels, channels.tabOrder);
          await m.addColumn(channels, channels.accountId);
        }
        if (from < 3) {
          // Add color column to accounts
          await m.addColumn(accounts, accounts.color);
        }
      },
      beforeOpen: (details) async {
        await customStatement('PRAGMA foreign_keys = ON');
      },
    );
  }

  Future<void> clearAllData() async {
    await transaction(() async {
      await delete(messages).go();
      await delete(emotes).go();
      await delete(channels).go();
      await delete(accounts).go();
    });
  }
}

LazyDatabase _openConnection() {
  return LazyDatabase(() async {
    final dbFolder = await getApplicationSupportDirectory();
    final file = File(p.join(dbFolder.path, 'stream_chat', 'app.db'));

    if (!await file.parent.exists()) {
      await file.parent.create(recursive: true);
    }

    return NativeDatabase.createInBackground(file);
  });
}
