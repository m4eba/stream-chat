import 'package:collection/collection.dart';
import '../models/chat_message.dart';

class MessageFormatter {
  static String formatTimestamp(DateTime timestamp, {bool use24Hour = true}) {
    final hour = use24Hour
        ? timestamp.hour.toString().padLeft(2, '0')
        : (timestamp.hour % 12 == 0 ? 12 : timestamp.hour % 12).toString();
    final minute = timestamp.minute.toString().padLeft(2, '0');
    final period = use24Hour ? '' : (timestamp.hour < 12 ? ' AM' : ' PM');

    return '$hour:$minute$period';
  }

  static String extractPlainText(ChatMessage message) {
    return message.fragments
        .map((f) => f.when(
              text: (text) => text,
              emote: (text, _) => text,
              mention: (text, _, __) => text,
              link: (text, _) => text,
            ))
        .join('');
  }

  static List<String> extractMentions(ChatMessage message) {
    return message.fragments
        .whereType<MentionFragment>()
        .map((f) => f.username)
        .toList();
  }

  static List<String> extractEmoteCodes(ChatMessage message) {
    return message.fragments
        .whereType<EmoteFragment>()
        .map((f) => f.emote.code)
        .toList();
  }

  static List<String> extractLinks(ChatMessage message) {
    return message.fragments.whereType<LinkFragment>().map((f) => f.url).toList();
  }

  static bool containsMention(ChatMessage message, String username) {
    final normalizedUsername = username.toLowerCase();
    return message.fragments.any((f) {
      if (f is MentionFragment) {
        return f.username.toLowerCase() == normalizedUsername;
      }
      if (f is TextFragment) {
        return f.text.toLowerCase().contains('@$normalizedUsername');
      }
      return false;
    });
  }

  static ChatMessage? findReplyTarget(
    ChatMessage message,
    List<ChatMessage> messages,
  ) {
    if (message.replyToMessageId == null) return null;

    return messages.firstWhereOrNull((m) => m.id == message.replyToMessageId);
  }

  static String truncate(String text, int maxLength, {String suffix = '...'}) {
    if (text.length <= maxLength) return text;
    return '${text.substring(0, maxLength - suffix.length)}$suffix';
  }
}
