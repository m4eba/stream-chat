import 'package:freezed_annotation/freezed_annotation.dart';
import 'platform_type.dart';

part 'channel.freezed.dart';
part 'channel.g.dart';

@freezed
sealed class Channel with _$Channel {
  const Channel._();

  const factory Channel({
    required String id,
    required String name,
    required String displayName,
    required PlatformType platform,
    String? profileImageUrl,
    @Default(false) bool isLive,
    @Default(false) bool isFavorite,
    int? viewerCount,
    String? gameName,
    String? streamTitle,
  }) = _Channel;

  factory Channel.fromJson(Map<String, dynamic> json) =>
      _$ChannelFromJson(json);

  String get uniqueId => '${platform.id}:$id';
}
