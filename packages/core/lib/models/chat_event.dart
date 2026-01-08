import 'package:freezed_annotation/freezed_annotation.dart';
import 'platform_type.dart';

part 'chat_event.freezed.dart';
part 'chat_event.g.dart';

@freezed
sealed class ChatEvent with _$ChatEvent {
  /// A user was timed out (temporary ban)
  const factory ChatEvent.timeout({
    required String channelId,
    required PlatformType platform,
    required String targetUserId,
    required String targetUsername,
    required Duration duration,
    String? reason,
    DateTime? timestamp,
  }) = TimeoutEvent;

  /// A user was permanently banned
  const factory ChatEvent.ban({
    required String channelId,
    required PlatformType platform,
    required String targetUserId,
    required String targetUsername,
    String? reason,
    DateTime? timestamp,
  }) = BanEvent;

  /// A timeout or ban was cleared (user was unbanned or timeout lifted early)
  const factory ChatEvent.unban({
    required String channelId,
    required PlatformType platform,
    required String targetUserId,
    required String targetUsername,
    DateTime? timestamp,
  }) = UnbanEvent;

  /// All messages in a channel were cleared (chat cleared by mod)
  const factory ChatEvent.chatCleared({
    required String channelId,
    required PlatformType platform,
    DateTime? timestamp,
  }) = ChatClearedEvent;

  /// A specific message was deleted
  const factory ChatEvent.messageDeleted({
    required String channelId,
    required PlatformType platform,
    required String messageId,
    required String targetUserId,
    DateTime? timestamp,
  }) = MessageDeletedEvent;

  /// A subscription event (new sub, resub, gift, etc.)
  const factory ChatEvent.subscription({
    required String channelId,
    required PlatformType platform,
    required String userId,
    required String username,
    required String displayName,
    required SubscriptionTier tier,
    required SubscriptionType subType,
    int? months,
    int? cumulativeMonths,
    int? giftCount,
    String? recipientUsername,
    String? message,
    DateTime? timestamp,
  }) = SubscriptionEvent;

  /// A raid event
  const factory ChatEvent.raid({
    required String channelId,
    required PlatformType platform,
    required String raiderUsername,
    required String raiderDisplayName,
    required int viewerCount,
    DateTime? timestamp,
  }) = RaidEvent;

  factory ChatEvent.fromJson(Map<String, dynamic> json) =>
      _$ChatEventFromJson(json);
}

enum SubscriptionTier {
  prime,
  tier1,
  tier2,
  tier3,
}

enum SubscriptionType {
  newSub,
  resub,
  giftSub,
  anonGiftSub,
  massGiftSub,
  giftPaidUpgrade,
}
