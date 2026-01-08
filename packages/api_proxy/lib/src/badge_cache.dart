class BadgeCache {
  final Map<String, _CacheEntry<Map<String, String>>> _cache = {};
  final Duration ttl;

  BadgeCache({this.ttl = const Duration(hours: 1)});

  Map<String, String>? get(String key) {
    final entry = _cache[key];
    if (entry == null) return null;

    if (DateTime.now().isAfter(entry.expiresAt)) {
      _cache.remove(key);
      return null;
    }

    return entry.value;
  }

  void set(String key, Map<String, String> value) {
    _cache[key] = _CacheEntry(
      value: value,
      expiresAt: DateTime.now().add(ttl),
    );
  }

  void clear() {
    _cache.clear();
  }
}

class _CacheEntry<T> {
  final T value;
  final DateTime expiresAt;

  _CacheEntry({required this.value, required this.expiresAt});
}
