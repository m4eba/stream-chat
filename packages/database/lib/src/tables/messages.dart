import 'package:drift/drift.dart';

class Messages extends Table {
  TextColumn get id => text()();
  TextColumn get channelId => text()();
  TextColumn get platform => text()();
  TextColumn get userId => text()();
  TextColumn get username => text()();
  TextColumn get displayName => text()();
  TextColumn get userColor => text().nullable()();
  TextColumn get rawContent => text()();
  TextColumn get fragmentsJson => text()();
  TextColumn get badgesJson => text()();
  DateTimeColumn get timestamp => dateTime()();
  TextColumn get messageType => text().withDefault(const Constant('chat'))();
  TextColumn get replyToMessageId => text().nullable()();
  TextColumn get replyToUsername => text().nullable()();
  BoolColumn get isDeleted => boolean().withDefault(const Constant(false))();
  BoolColumn get isFirstMessage => boolean().withDefault(const Constant(false))();
  BoolColumn get isModerator => boolean().withDefault(const Constant(false))();
  BoolColumn get isSubscriber => boolean().withDefault(const Constant(false))();
  BoolColumn get isVip => boolean().withDefault(const Constant(false))();
  BoolColumn get isBroadcaster => boolean().withDefault(const Constant(false))();
  TextColumn get metadataJson => text().nullable()();
  DateTimeColumn get createdAt => dateTime().withDefault(currentDateAndTime)();

  @override
  Set<Column> get primaryKey => {id, platform, channelId};
}

@TableIndex(name: 'messages_channel_timestamp', columns: {#channelId, #platform, #timestamp})
class MessagesIndex extends Table {
  @override
  String get tableName => 'messages';
}
