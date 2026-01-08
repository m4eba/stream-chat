import 'dart:async';

import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:stream_chat_core/stream_chat_core.dart';
import 'package:stream_chat_database/stream_chat_database.dart' hide Emote;
import 'package:stream_chat_emotes/stream_chat_emotes.dart';

import 'database_provider.dart';

class EmoteCache {
  final Map<String, Map<String, Emote>> _channelEmotes = {};
  final Map<String, Emote> _globalEmotes = {};

  Map<String, Emote> getEmotesForChannel(String channelKey) {
    return {
      ..._globalEmotes,
      ...(_channelEmotes[channelKey] ?? {}),
    };
  }

  void setGlobalEmotes(Map<String, Emote> emotes) {
    _globalEmotes.clear();
    _globalEmotes.addAll(emotes);
  }

  void setChannelEmotes(String channelKey, Map<String, Emote> emotes) {
    _channelEmotes[channelKey] = Map.from(emotes);
  }

  void addEmote(String channelKey, Emote emote) {
    _channelEmotes.putIfAbsent(channelKey, () => {});
    _channelEmotes[channelKey]![emote.code] = emote;
  }

  void removeEmote(String channelKey, String code) {
    _channelEmotes[channelKey]?.remove(code);
  }

  void removeEmoteById(String channelKey, String emoteId) {
    _channelEmotes[channelKey]?.removeWhere((_, emote) => emote.id == emoteId);
  }

  Emote? getEmote(String code, String channelKey) {
    return _channelEmotes[channelKey]?[code] ?? _globalEmotes[code];
  }

  void clearChannel(String channelKey) {
    _channelEmotes.remove(channelKey);
  }

  EmoteCache copy() {
    final newCache = EmoteCache();
    newCache._globalEmotes.addAll(_globalEmotes);
    for (final entry in _channelEmotes.entries) {
      newCache._channelEmotes[entry.key] = Map.from(entry.value);
    }
    return newCache;
  }
}

final emoteServiceProvider = StateNotifierProvider<EmoteServiceNotifier, EmoteCache>((ref) {
  final emoteDao = ref.watch(emoteDaoProvider);
  return EmoteServiceNotifier(emoteDao);
});

/// Notification for emote changes to display in chat
class EmoteNotification {
  final String channelId;
  final PlatformType platform;
  final String message;

  EmoteNotification({
    required this.channelId,
    required this.platform,
    required this.message,
  });
}

class EmoteServiceNotifier extends StateNotifier<EmoteCache> {
  final AggregatedEmoteService _emoteService = AggregatedEmoteService();
  final EmoteDao _emoteDao;
  final Set<String> _loadedChannels = {};
  StreamSubscription<EmoteUpdate>? _updateSubscription;

  final _notificationController = StreamController<EmoteNotification>.broadcast();

  /// Stream of emote change notifications to display in chat
  Stream<EmoteNotification> get notifications => _notificationController.stream;

  // Cache duration for emotes (24 hours)
  static const _cacheDuration = Duration(hours: 24);

  EmoteServiceNotifier(this._emoteDao) : super(EmoteCache()) {
    _updateSubscription = _emoteService.emoteUpdates.listen(_handleEmoteUpdate);
    _cleanupExpiredEmotes();
  }

  @override
  void dispose() {
    _updateSubscription?.cancel();
    _notificationController.close();
    _emoteService.dispose();
    super.dispose();
  }

  Future<void> _cleanupExpiredEmotes() async {
    try {
      final deleted = await _emoteDao.deleteExpiredEmotes();
      if (deleted > 0) {
        print('EmoteService: cleaned up $deleted expired emotes from cache');
      }
    } catch (e) {
      print('EmoteService: error cleaning up expired emotes: $e');
    }
  }

  String _channelKey(String channelId, PlatformType platform) {
    return '${platform.id}:$channelId';
  }

  Future<void> loadEmotesForChannel({
    required String channelId,
    required PlatformType platform,
    bool forceRefresh = false,
  }) async {
    final key = _channelKey(channelId, platform);
    if (_loadedChannels.contains(key) && !forceRefresh) return;

    // If forcing refresh, remove from loaded channels to bypass cache
    if (forceRefresh) {
      _loadedChannels.remove(key);
    }

    try {
      print('EmoteService: loading emotes for $key${forceRefresh ? ' (forced refresh)' : ''}');

      // First, try to load from database cache (skip if force refresh)
      if (!forceRefresh) {
        final cachedEmotes = await _loadFromCache(channelId, platform);

        if (cachedEmotes.isNotEmpty) {
          print('EmoteService: loaded ${cachedEmotes.length} emotes from cache for $key');
          final newState = state.copy();
          newState.setChannelEmotes(key, cachedEmotes);
          state = newState;
          _loadedChannels.add(key);

          // Refresh in background if cache is getting old (> 12 hours)
          _refreshInBackgroundIfNeeded(channelId, platform);
          return;
        }
      }

      // No cache, fetch from API
      final emotes = await _emoteService.getEmotesForChannel(
        channelId: channelId,
        platform: platform,
      );
      print('EmoteService: loaded ${emotes.length} third-party emotes for $key');

      final newState = state.copy();
      newState.setChannelEmotes(key, emotes);
      state = newState;
      _loadedChannels.add(key);

      // Save to database cache
      await _saveToCache(emotes.values.toList(), channelId, platform);
    } catch (e) {
      print('EmoteService: error loading emotes for $key: $e');
    }
  }

  Future<Map<String, Emote>> _loadFromCache(String channelId, PlatformType platform) async {
    try {
      final cachedEntries = await _emoteDao.getAllEmotesForChannel(channelId, platform);
      final emoteMap = <String, Emote>{};
      for (final entry in cachedEntries) {
        final emote = entry.toCoreEmote();
        emoteMap[emote.code] = emote;
      }
      return emoteMap;
    } catch (e) {
      print('EmoteService: error loading from cache: $e');
      return {};
    }
  }

  Future<void> _saveToCache(List<Emote> emotes, String channelId, PlatformType platform) async {
    try {
      final companions = emotes.map((e) => e.toCompanion(
        cacheDuration: _cacheDuration,
        platform: platform,
      )).toList();
      await _emoteDao.insertEmotes(companions);
      print('EmoteService: saved ${emotes.length} emotes to cache');
    } catch (e) {
      print('EmoteService: error saving to cache: $e');
    }
  }

  Future<void> _refreshInBackgroundIfNeeded(String channelId, PlatformType platform) async {
    // Check if any provider cache is getting old and refresh in background
    // This is a fire-and-forget operation
    Future(() async {
      try {
        final emotes = await _emoteService.getEmotesForChannel(
          channelId: channelId,
          platform: platform,
        );

        final key = _channelKey(channelId, platform);
        final newState = state.copy();
        newState.setChannelEmotes(key, emotes);
        state = newState;

        await _saveToCache(emotes.values.toList(), channelId, platform);
        print('EmoteService: background refresh completed for $key');
      } catch (e) {
        // Silently fail background refresh
      }
    });
  }

  Map<String, Emote> getEmotesForChannel({
    required String channelId,
    required PlatformType platform,
  }) {
    final key = _channelKey(channelId, platform);
    return state.getEmotesForChannel(key);
  }

  Emote? getEmote(String code, {required String channelId, required PlatformType platform}) {
    final key = _channelKey(channelId, platform);
    return state.getEmote(code, key);
  }

  void _handleEmoteUpdate(EmoteUpdate update) {
    update.when(
      added: (emote, channelId) {
        final key = '${PlatformType.twitch.id}:$channelId';
        final newState = state.copy();
        newState.addEmote(key, emote);
        state = newState;
        print('EmoteService: added emote ${emote.code} to $key');

        // Emit notification
        _notificationController.add(EmoteNotification(
          channelId: channelId,
          platform: PlatformType.twitch,
          message: '[${emote.provider.name.toUpperCase()}] Added emote: ${emote.code}',
        ));
      },
      removed: (emoteId, provider, channelId) {
        final key = '${PlatformType.twitch.id}:$channelId';
        final newState = state.copy();
        newState.removeEmoteById(key, emoteId);
        state = newState;
        print('EmoteService: removed emote $emoteId from $key');

        // Emit notification
        _notificationController.add(EmoteNotification(
          channelId: channelId,
          platform: PlatformType.twitch,
          message: '[${provider.name.toUpperCase()}] Removed emote: $emoteId',
        ));
      },
      updated: (emote, channelId) {
        final key = '${PlatformType.twitch.id}:$channelId';
        final newState = state.copy();
        newState.addEmote(key, emote);
        state = newState;
        print('EmoteService: updated emote ${emote.code} in $key');

        // Emit notification
        _notificationController.add(EmoteNotification(
          channelId: channelId,
          platform: PlatformType.twitch,
          message: '[${emote.provider.name.toUpperCase()}] Updated emote: ${emote.code}',
        ));
      },
    );
  }

  Future<void> refreshEmotes({
    required String channelId,
    required PlatformType platform,
  }) async {
    final key = _channelKey(channelId, platform);
    _loadedChannels.remove(key);
    state.clearChannel(key);
    await loadEmotesForChannel(channelId: channelId, platform: platform);
  }
}

final channelEmotesProvider = Provider.family<Map<String, Emote>, ({String channelId, PlatformType platform})>((ref, params) {
  final emoteService = ref.watch(emoteServiceProvider);
  return emoteService.getEmotesForChannel('${params.platform.id}:${params.channelId}');
});
