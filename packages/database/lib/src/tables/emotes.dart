import 'package:drift/drift.dart';

class Emotes extends Table {
  TextColumn get id => text()();
  TextColumn get code => text()();
  TextColumn get provider => text()();
  TextColumn get scope => text()();
  TextColumn get channelId => text().nullable()();
  TextColumn get platform => text().nullable()();
  TextColumn get url1x => text()();
  TextColumn get url2x => text().nullable()();
  TextColumn get url4x => text().nullable()();
  BoolColumn get isAnimated => boolean().withDefault(const Constant(false))();
  BoolColumn get isZeroWidth => boolean().withDefault(const Constant(false))();
  TextColumn get ownerUsername => text().nullable()();
  DateTimeColumn get addedAt => dateTime().nullable()();
  DateTimeColumn get cachedAt => dateTime().withDefault(currentDateAndTime)();
  DateTimeColumn get expiresAt => dateTime()();

  @override
  Set<Column> get primaryKey => {id, provider};
}

@TableIndex(name: 'emotes_code', columns: {#code})
@TableIndex(name: 'emotes_channel', columns: {#channelId, #platform, #provider})
class EmotesIndex extends Table {
  @override
  String get tableName => 'emotes';
}
