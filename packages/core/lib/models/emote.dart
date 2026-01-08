import 'package:freezed_annotation/freezed_annotation.dart';

part 'emote.freezed.dart';
part 'emote.g.dart';

enum EmoteProvider {
  twitch('twitch', 'Twitch'),
  betterttv('bttv', 'BetterTTV'),
  seventv('7tv', '7TV'),
  frankerfacez('ffz', 'FrankerFaceZ'),
  kick('kick', 'Kick'),
  youtube('youtube', 'YouTube');

  const EmoteProvider(this.id, this.displayName);

  final String id;
  final String displayName;
}

enum EmoteScope {
  global,
  channel,
  shared,
}

@freezed
sealed class Emote with _$Emote {
  const Emote._();

  const factory Emote({
    required String id,
    required String code,
    required EmoteProvider provider,
    required EmoteScope scope,
    String? channelId,
    required EmoteUrls urls,
    @Default(false) bool isAnimated,
    @Default(false) bool isZeroWidth,
    String? ownerUsername,
    DateTime? addedAt,
  }) = _Emote;

  factory Emote.fromJson(Map<String, dynamic> json) => _$EmoteFromJson(json);

  String get bestUrl => urls.url4x ?? urls.url2x ?? urls.url1x;
}

@freezed
sealed class EmoteUrls with _$EmoteUrls {
  const factory EmoteUrls({
    required String url1x,
    String? url2x,
    String? url4x,
  }) = _EmoteUrls;

  factory EmoteUrls.fromJson(Map<String, dynamic> json) =>
      _$EmoteUrlsFromJson(json);
}

@freezed
sealed class EmoteUpdate with _$EmoteUpdate {
  const factory EmoteUpdate.added({
    required Emote emote,
    required String channelId,
  }) = EmoteAdded;

  const factory EmoteUpdate.removed({
    required String emoteId,
    required EmoteProvider provider,
    required String channelId,
  }) = EmoteRemoved;

  const factory EmoteUpdate.updated({
    required Emote emote,
    required String channelId,
  }) = EmoteUpdated;

  factory EmoteUpdate.fromJson(Map<String, dynamic> json) =>
      _$EmoteUpdateFromJson(json);
}
