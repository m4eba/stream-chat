enum PlatformType {
  twitch('twitch', 'Twitch'),
  kick('kick', 'Kick'),
  youtube('youtube', 'YouTube');

  const PlatformType(this.id, this.displayName);

  final String id;
  final String displayName;

  static PlatformType fromId(String id) {
    return PlatformType.values.firstWhere(
      (p) => p.id == id,
      orElse: () => throw ArgumentError('Unknown platform: $id'),
    );
  }
}
