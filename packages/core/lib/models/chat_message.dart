import 'package:freezed_annotation/freezed_annotation.dart';
import 'chat_user.dart';
import 'emote.dart';
import 'platform_type.dart';

part 'chat_message.freezed.dart';
part 'chat_message.g.dart';

enum MessageType {
  chat,
  action,
  system,
  subscription,
  raid,
  announcement,
  highlighted,
  deleted,
}

@freezed
sealed class ChatMessage with _$ChatMessage {
  const ChatMessage._();

  const factory ChatMessage({
    required String id,
    required String channelId,
    required PlatformType platform,
    required ChatUser user,
    required String rawContent,
    required List<MessageFragment> fragments,
    required DateTime timestamp,
    @Default(MessageType.chat) MessageType type,
    String? replyToMessageId,
    String? replyToUsername,
    @Default(false) bool isDeleted,
    @Default(false) bool isFirstMessage,
    Map<String, dynamic>? metadata,
  }) = _ChatMessage;

  factory ChatMessage.fromJson(Map<String, dynamic> json) =>
      _$ChatMessageFromJson(json);

  String get displayContent => fragments.map((f) => f.text).join('');
}

@freezed
sealed class MessageFragment with _$MessageFragment {
  const factory MessageFragment.text({
    required String text,
  }) = TextFragment;

  const factory MessageFragment.emote({
    required String text,
    required Emote emote,
  }) = EmoteFragment;

  const factory MessageFragment.mention({
    required String text,
    required String userId,
    required String username,
  }) = MentionFragment;

  const factory MessageFragment.link({
    required String text,
    required String url,
  }) = LinkFragment;

  factory MessageFragment.fromJson(Map<String, dynamic> json) =>
      _$MessageFragmentFromJson(json);
}
