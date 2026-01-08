import 'dart:async';

import 'package:dio/dio.dart';
import 'package:stream_chat_core/stream_chat_core.dart';

import 'betterttv/bttv_provider.dart';
import 'seventv/seventv_provider.dart';
import 'frankerfacez/ffz_provider.dart';

class AggregatedEmoteService implements EmoteService {
  final BttvEmoteProvider _bttvProvider;
  final SevenTvEmoteProvider _seventvProvider;
  final FfzEmoteProvider _ffzProvider;
  final Dio _dio;
  final String? _proxyUrl;

  final Map<String, Map<String, Emote>> _channelEmoteCache = {};
  final Map<String, Emote> _globalEmoteCache = {};
  final Map<String, String> _userIdCache = {};
  bool _globalEmotesLoaded = false;

  final StreamController<EmoteUpdate> _updateController =
      StreamController<EmoteUpdate>.broadcast();

  AggregatedEmoteService({
    BttvEmoteProvider? bttvProvider,
    SevenTvEmoteProvider? seventvProvider,
    FfzEmoteProvider? ffzProvider,
    String? proxyUrl,
    Dio? dio,
  })  : _bttvProvider = bttvProvider ?? BttvEmoteProvider(),
        _seventvProvider = seventvProvider ?? SevenTvEmoteProvider(),
        _ffzProvider = ffzProvider ?? FfzEmoteProvider(),
        _proxyUrl = proxyUrl ?? 'http://localhost:8081',
        _dio = dio ?? Dio() {
    _seventvProvider.emoteUpdates?.listen((update) {
      _handleEmoteUpdate(update);
    });
  }

  Future<String?> _resolveUserId(String channelName) async {
    if (_userIdCache.containsKey(channelName)) {
      return _userIdCache[channelName];
    }

    try {
      final response = await _dio.get('$_proxyUrl/twitch/users/$channelName');
      final userId = response.data['id'] as String?;
      if (userId != null) {
        _userIdCache[channelName] = userId;
      }
      return userId;
    } catch (e) {
      print('Failed to resolve user ID for $channelName: $e');
      return null;
    }
  }

  @override
  Stream<EmoteUpdate> get emoteUpdates => _updateController.stream;

  @override
  Future<Map<String, Emote>> getEmotesForChannel({
    required String channelId,
    required PlatformType platform,
  }) async {
    final key = _cacheKey(channelId, platform);

    if (!_globalEmotesLoaded) {
      await _loadGlobalEmotes();
    }

    if (!_channelEmoteCache.containsKey(key)) {
      await _loadChannelEmotes(channelId, platform);
    }

    return {
      ..._globalEmoteCache,
      ...(_channelEmoteCache[key] ?? {}),
    };
  }

  @override
  Future<Emote?> getEmoteByCode(
    String code, {
    required String channelId,
    required PlatformType platform,
  }) async {
    final emotes = await getEmotesForChannel(
      channelId: channelId,
      platform: platform,
    );
    return emotes[code];
  }

  @override
  Future<void> subscribeToChannel({
    required String channelId,
    required PlatformType platform,
  }) async {
    await _seventvProvider.subscribeToChannel(
      channelId: channelId,
      platform: platform,
    );
  }

  @override
  Future<void> unsubscribeFromChannel({
    required String channelId,
    required PlatformType platform,
  }) async {
    await _seventvProvider.unsubscribeFromChannel(
      channelId: channelId,
      platform: platform,
    );
  }

  @override
  Future<void> refreshEmotes({
    required String channelId,
    required PlatformType platform,
  }) async {
    final key = _cacheKey(channelId, platform);
    _channelEmoteCache.remove(key);
    await _loadChannelEmotes(channelId, platform);
  }

  Future<void> _loadGlobalEmotes() async {
    final results = await Future.wait([
      _bttvProvider.getGlobalEmotes(),
      _seventvProvider.getGlobalEmotes(),
      _ffzProvider.getGlobalEmotes(),
    ]);

    for (final emotes in results) {
      for (final emote in emotes) {
        _globalEmoteCache[emote.code] = emote;
      }
    }

    _globalEmotesLoaded = true;
  }

  Future<void> _loadChannelEmotes(String channelId, PlatformType platform) async {
    final key = _cacheKey(channelId, platform);
    _channelEmoteCache[key] = {};

    // For Twitch, resolve username to user ID if needed
    String effectiveChannelId = channelId;
    if (platform == PlatformType.twitch) {
      // Check if channelId looks like a username (not numeric)
      if (!RegExp(r'^\d+$').hasMatch(channelId)) {
        final userId = await _resolveUserId(channelId);
        if (userId != null) {
          effectiveChannelId = userId;
          print('Resolved channel $channelId to user ID $effectiveChannelId');
        } else {
          print('Failed to resolve channel $channelId, will try with username');
        }
      }
    }

    final results = await Future.wait([
      _bttvProvider.getChannelEmotes(channelId: effectiveChannelId, platform: platform),
      _seventvProvider.getChannelEmotes(channelId: effectiveChannelId, platform: platform),
      _ffzProvider.getChannelEmotes(channelId: effectiveChannelId, platform: platform),
    ]);

    for (final emotes in results) {
      for (final emote in emotes) {
        _channelEmoteCache[key]![emote.code] = emote;
      }
    }

    await subscribeToChannel(channelId: effectiveChannelId, platform: platform);
  }

  void _handleEmoteUpdate(EmoteUpdate update) {
    update.when(
      added: (emote, channelId) {
        final key = _cacheKey(channelId, PlatformType.twitch);
        _channelEmoteCache[key]?[emote.code] = emote;
      },
      removed: (emoteId, _, channelId) {
        final key = _cacheKey(channelId, PlatformType.twitch);
        _channelEmoteCache[key]?.removeWhere((_, e) => e.id == emoteId);
      },
      updated: (emote, channelId) {
        final key = _cacheKey(channelId, PlatformType.twitch);
        _channelEmoteCache[key]?[emote.code] = emote;
      },
    );

    _updateController.add(update);
  }

  String _cacheKey(String channelId, PlatformType platform) {
    return '${platform.id}:$channelId';
  }

  @override
  void dispose() {
    _bttvProvider.dispose();
    _seventvProvider.dispose();
    _ffzProvider.dispose();
    _updateController.close();
  }
}
