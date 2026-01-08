import 'package:freezed_annotation/freezed_annotation.dart';
import 'platform_type.dart';

part 'chat_user.freezed.dart';
part 'chat_user.g.dart';

@freezed
sealed class ChatUser with _$ChatUser {
  const ChatUser._();

  const factory ChatUser({
    required String id,
    required String username,
    required String displayName,
    required PlatformType platform,
    String? profileImageUrl,
    @Default(false) bool isModerator,
    @Default(false) bool isSubscriber,
    @Default(false) bool isVip,
    @Default(false) bool isBroadcaster,
    String? color,
    @Default([]) List<UserBadge> badges,
  }) = _ChatUser;

  factory ChatUser.fromJson(Map<String, dynamic> json) =>
      _$ChatUserFromJson(json);
}

@freezed
sealed class UserBadge with _$UserBadge {
  const factory UserBadge({
    required String id,
    required String name,
    required String imageUrl,
    String? description,
  }) = _UserBadge;

  factory UserBadge.fromJson(Map<String, dynamic> json) =>
      _$UserBadgeFromJson(json);
}
