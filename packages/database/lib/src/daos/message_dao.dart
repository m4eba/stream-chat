import 'dart:convert';

import 'package:drift/drift.dart';
import 'package:stream_chat_core/stream_chat_core.dart';

import '../database.dart';
import '../tables/messages.dart';

part 'message_dao.g.dart';

@DriftAccessor(tables: [Messages])
class MessageDao extends DatabaseAccessor<AppDatabase> with _$MessageDaoMixin {
  MessageDao(super.db);

  Future<List<Message>> getMessagesForChannel(
    String channelId,
    PlatformType platform, {
    int limit = 500,
    int offset = 0,
  }) {
    return (select(messages)
          ..where((m) =>
              m.channelId.equals(channelId) & m.platform.equals(platform.id))
          ..orderBy([(m) => OrderingTerm.desc(m.timestamp)])
          ..limit(limit, offset: offset))
        .get();
  }

  Stream<List<Message>> watchMessagesForChannel(
    String channelId,
    PlatformType platform, {
    int limit = 500,
  }) {
    return (select(messages)
          ..where((m) =>
              m.channelId.equals(channelId) & m.platform.equals(platform.id))
          ..orderBy([(m) => OrderingTerm.desc(m.timestamp)])
          ..limit(limit))
        .watch();
  }

  Future<Message?> getMessageById(
    String id,
    String channelId,
    PlatformType platform,
  ) {
    return (select(messages)
          ..where((m) =>
              m.id.equals(id) &
              m.channelId.equals(channelId) &
              m.platform.equals(platform.id)))
        .getSingleOrNull();
  }

  Future<void> insertMessage(MessagesCompanion message) {
    return into(messages).insert(message, mode: InsertMode.insertOrReplace);
  }

  Future<void> insertMessages(List<MessagesCompanion> messageList) async {
    await batch((batch) {
      batch.insertAll(messages, messageList, mode: InsertMode.insertOrReplace);
    });
  }

  Future<void> markMessageAsDeleted(
    String id,
    String channelId,
    PlatformType platform,
  ) {
    return (update(messages)
          ..where((m) =>
              m.id.equals(id) &
              m.channelId.equals(channelId) &
              m.platform.equals(platform.id)))
        .write(const MessagesCompanion(isDeleted: Value(true)));
  }

  Future<int> deleteMessagesForChannel(String channelId, PlatformType platform) {
    return (delete(messages)
          ..where((m) =>
              m.channelId.equals(channelId) & m.platform.equals(platform.id)))
        .go();
  }

  Future<int> deleteOldMessages(Duration maxAge) {
    final cutoff = DateTime.now().subtract(maxAge);
    return (delete(messages)..where((m) => m.timestamp.isSmallerThanValue(cutoff))).go();
  }

  Future<int> getMessageCount(String channelId, PlatformType platform) async {
    final count = countAll();
    final query = selectOnly(messages)
      ..addColumns([count])
      ..where(
          messages.channelId.equals(channelId) & messages.platform.equals(platform.id));

    final result = await query.getSingle();
    return result.read(count) ?? 0;
  }
}

extension ChatMessageToCompanion on ChatMessage {
  MessagesCompanion toCompanion() {
    return MessagesCompanion(
      id: Value(id),
      channelId: Value(channelId),
      platform: Value(platform.id),
      userId: Value(user.id),
      username: Value(user.username),
      displayName: Value(user.displayName),
      userColor: Value(user.color),
      rawContent: Value(rawContent),
      fragmentsJson: Value(jsonEncode(fragments.map((f) => f.toJson()).toList())),
      badgesJson: Value(jsonEncode(user.badges.map((b) => b.toJson()).toList())),
      timestamp: Value(timestamp),
      messageType: Value(type.name),
      replyToMessageId: Value(replyToMessageId),
      replyToUsername: Value(replyToUsername),
      isDeleted: Value(isDeleted),
      isFirstMessage: Value(isFirstMessage),
      isModerator: Value(user.isModerator),
      isSubscriber: Value(user.isSubscriber),
      isVip: Value(user.isVip),
      isBroadcaster: Value(user.isBroadcaster),
      metadataJson: Value(metadata != null ? jsonEncode(metadata) : null),
    );
  }
}

extension MessageToChatMessage on Message {
  ChatMessage toChatMessage() {
    final fragmentsList = (jsonDecode(fragmentsJson) as List)
        .map((f) => MessageFragment.fromJson(f as Map<String, dynamic>))
        .toList();

    final badgesList = (jsonDecode(badgesJson) as List)
        .map((b) => UserBadge.fromJson(b as Map<String, dynamic>))
        .toList();

    return ChatMessage(
      id: id,
      channelId: channelId,
      platform: PlatformType.fromId(platform),
      user: ChatUser(
        id: userId,
        username: username,
        displayName: displayName,
        platform: PlatformType.fromId(platform),
        color: userColor,
        badges: badgesList,
        isModerator: isModerator,
        isSubscriber: isSubscriber,
        isVip: isVip,
        isBroadcaster: isBroadcaster,
      ),
      rawContent: rawContent,
      fragments: fragmentsList,
      timestamp: timestamp,
      type: MessageType.values.firstWhere(
        (t) => t.name == messageType,
        orElse: () => MessageType.chat,
      ),
      replyToMessageId: replyToMessageId,
      replyToUsername: replyToUsername,
      isDeleted: isDeleted,
      isFirstMessage: isFirstMessage,
      metadata: metadataJson != null
          ? jsonDecode(metadataJson!) as Map<String, dynamic>
          : null,
    );
  }
}
