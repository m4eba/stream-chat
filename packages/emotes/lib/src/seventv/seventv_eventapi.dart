import 'dart:async';
import 'dart:convert';

import 'package:stream_chat_core/stream_chat_core.dart';
import 'package:web_socket_channel/web_socket_channel.dart';

class SevenTvEventApi {
  static const String _wsUrl = 'wss://events.7tv.io/v3';

  WebSocketChannel? _channel;
  StreamSubscription? _subscription;
  Timer? _heartbeatTimer;
  bool _isConnected = false;
  bool _isReady = false;
  Completer<void>? _readyCompleter;

  final StreamController<EmoteUpdate> _updateController =
      StreamController<EmoteUpdate>.broadcast();
  final Set<String> _subscribedEmoteSets = {};
  final Map<String, String> _channelToEmoteSetMap = {};
  final List<Map<String, dynamic>> _pendingSubscriptions = [];

  Stream<EmoteUpdate> get emoteUpdates => _updateController.stream;
  bool get isConnected => _isConnected;

  Future<void> connect() async {
    if (_isConnected) return;

    try {
      _readyCompleter = Completer<void>();
      _channel = WebSocketChannel.connect(Uri.parse(_wsUrl));
      await _channel!.ready;

      _subscription = _channel!.stream.listen(
        _handleMessage,
        onError: _handleError,
        onDone: _handleDone,
      );

      _isConnected = true;

      // Wait for HELLO message before considering fully connected
      await _readyCompleter!.future.timeout(
        const Duration(seconds: 10),
        onTimeout: () {
          print('7TV EventAPI: Timeout waiting for HELLO');
        },
      );
    } catch (e) {
      print('7TV EventAPI connect error: $e');
      _isConnected = false;
      _isReady = false;
    }
  }

  Future<void> disconnect() async {
    _heartbeatTimer?.cancel();
    _heartbeatTimer = null;

    await _subscription?.cancel();
    await _channel?.sink.close();

    _channel = null;
    _isConnected = false;
    _isReady = false;
    _subscribedEmoteSets.clear();
    _pendingSubscriptions.clear();
  }

  Future<void> subscribeToEmoteSet(String emoteSetId, String channelId) async {
    if (!_isConnected) {
      await connect();
    }

    if (_subscribedEmoteSets.contains(emoteSetId)) return;

    _channelToEmoteSetMap[emoteSetId] = channelId;
    _subscribedEmoteSets.add(emoteSetId);

    final message = {
      'op': 35, // Subscribe
      'd': {
        'type': 'emote_set.update',
        'condition': {
          'object_id': emoteSetId,
        },
      },
    };

    if (_isReady) {
      _send(message);
    } else {
      // Queue until we receive HELLO
      _pendingSubscriptions.add(message);
    }
  }

  Future<void> unsubscribeFromEmoteSet(String emoteSetId) async {
    if (!_subscribedEmoteSets.contains(emoteSetId)) return;

    _subscribedEmoteSets.remove(emoteSetId);
    _channelToEmoteSetMap.remove(emoteSetId);

    if (!_isReady) return;

    final message = {
      'op': 36, // Unsubscribe
      'd': {
        'type': 'emote_set.update',
        'condition': {
          'object_id': emoteSetId,
        },
      },
    };

    _send(message);
  }

  void _send(Map<String, dynamic> message) {
    _channel?.sink.add(jsonEncode(message));
  }

  void _startHeartbeat() {
    _heartbeatTimer?.cancel();
    _heartbeatTimer = Timer.periodic(const Duration(seconds: 30), (_) {
      if (_isConnected) {
        _send({'op': 2}); // Heartbeat
      }
    });
  }

  void _handleMessage(dynamic data) {
    try {
      final message = jsonDecode(data as String) as Map<String, dynamic>;
      final op = message['op'] as int;

      switch (op) {
        case 0: // Dispatch
          _handleDispatch(message);
          break;
        case 1: // Hello
          _handleHello(message);
          break;
        case 2: // Heartbeat
          // Heartbeat acknowledged
          break;
        case 4: // Reconnect
          _reconnect();
          break;
        case 6: // Ack
          // Subscription acknowledged
          break;
        case 7: // Error
          final errorData = message['d'] as Map<String, dynamic>?;
          final error = errorData?['message'] as String?;
          // Only log non-spammy errors
          if (error != null && !error.contains('Invalid Payload')) {
            print('7TV EventAPI error: $error');
          }
          break;
      }
    } catch (e) {
      print('Error parsing 7TV message: $e');
    }
  }

  void _handleHello(Map<String, dynamic> message) {
    _isReady = true;
    _startHeartbeat();

    // Complete the ready completer if waiting
    if (_readyCompleter != null && !_readyCompleter!.isCompleted) {
      _readyCompleter!.complete();
    }

    // Flush pending subscriptions
    for (final sub in _pendingSubscriptions) {
      _send(sub);
    }
    _pendingSubscriptions.clear();
  }

  void _handleDispatch(Map<String, dynamic> message) {
    final d = message['d'] as Map<String, dynamic>;
    final type = d['type'] as String;
    final body = d['body'] as Map<String, dynamic>;

    if (type != 'emote_set.update') return;

    final emoteSetId = body['id'] as String?;
    final channelId = _channelToEmoteSetMap[emoteSetId];
    if (channelId == null) return;

    final pushed = body['pushed'] as List? ?? [];
    final pulled = body['pulled'] as List? ?? [];
    final updated = body['updated'] as List? ?? [];

    for (final item in pushed) {
      final emoteData = item as Map<String, dynamic>;
      final emote = _parseEmote(emoteData, channelId);
      if (emote != null) {
        _updateController.add(EmoteUpdate.added(
          emote: emote,
          channelId: channelId,
        ));
      }
    }

    for (final item in pulled) {
      final emoteData = item as Map<String, dynamic>;
      final oldValue = emoteData['old_value'] as Map<String, dynamic>?;
      final emoteId = oldValue?['id'] as String?;
      if (emoteId != null) {
        _updateController.add(EmoteUpdate.removed(
          emoteId: emoteId,
          provider: EmoteProvider.seventv,
          channelId: channelId,
        ));
      }
    }

    for (final item in updated) {
      final emoteData = item as Map<String, dynamic>;
      final newValue = emoteData['value'] as Map<String, dynamic>?;
      if (newValue != null) {
        final emote = _parseEmote(newValue, channelId);
        if (emote != null) {
          _updateController.add(EmoteUpdate.updated(
            emote: emote,
            channelId: channelId,
          ));
        }
      }
    }
  }

  Emote? _parseEmote(Map<String, dynamic> data, String channelId) {
    try {
      final value = data['value'] as Map<String, dynamic>? ?? data;
      final emoteData = value['data'] as Map<String, dynamic>? ?? value;

      final id = emoteData['id'] as String? ?? value['id'] as String?;
      final name = value['name'] as String? ?? emoteData['name'] as String?;

      if (id == null || name == null) return null;

      final animated = emoteData['animated'] as bool? ?? false;
      final host = emoteData['host'] as Map<String, dynamic>?;
      final hostUrl = host?['url'] as String? ?? '//cdn.7tv.app/emote/$id';
      final baseUrl = hostUrl.startsWith('//') ? 'https:$hostUrl' : hostUrl;

      final flags = emoteData['flags'] as int? ?? 0;
      final isZeroWidth = (flags & 256) != 0;

      return Emote(
        id: id,
        code: name,
        provider: EmoteProvider.seventv,
        scope: EmoteScope.channel,
        channelId: channelId,
        urls: EmoteUrls(
          url1x: '$baseUrl/1x.webp',
          url2x: '$baseUrl/2x.webp',
          url4x: '$baseUrl/4x.webp',
        ),
        isAnimated: animated,
        isZeroWidth: isZeroWidth,
      );
    } catch (e) {
      print('Error parsing 7TV emote: $e');
      return null;
    }
  }

  bool _isReconnecting = false;

  void _handleError(Object error) {
    print('7TV EventAPI WebSocket error: $error');
    _isConnected = false;
    _isReady = false;
    _scheduleReconnect();
  }

  void _handleDone() {
    _isConnected = false;
    _isReady = false;
    _scheduleReconnect();
  }

  void _scheduleReconnect() {
    if (_isReconnecting) return;
    _isReconnecting = true;

    Future.delayed(const Duration(seconds: 5), () async {
      _isReconnecting = false;
      await _reconnect();
    });
  }

  Future<void> _reconnect() async {
    _heartbeatTimer?.cancel();
    await _subscription?.cancel();
    await _channel?.sink.close();
    _channel = null;

    final emoteSets = Map<String, String>.from(_channelToEmoteSetMap);
    _subscribedEmoteSets.clear();
    _pendingSubscriptions.clear();

    try {
      await connect();
      for (final entry in emoteSets.entries) {
        await subscribeToEmoteSet(entry.key, entry.value);
      }
    } catch (e) {
      print('7TV EventAPI reconnect failed: $e');
      _scheduleReconnect();
    }
  }

  void dispose() {
    disconnect();
    _updateController.close();
  }
}
