import 'dart:async';

import 'package:stream_chat_core/stream_chat_core.dart';

import 'youtube_api.dart';

class YouTubeLiveChatPoller {
  YouTubeApi? _api;
  Timer? _pollTimer;
  String? _liveChatId;
  String? _pageToken;
  int _pollingInterval = 5000;
  bool _isPolling = false;

  final Set<String> _seenMessageIds = {};

  final StreamController<ChatMessage> _messageController =
      StreamController<ChatMessage>.broadcast();
  final StreamController<ConnectionState> _connectionController =
      StreamController<ConnectionState>.broadcast();

  Stream<ChatMessage> get messageStream => _messageController.stream;
  Stream<ConnectionState> get connectionState => _connectionController.stream;
  bool get isPolling => _isPolling;

  Future<void> start({
    required String liveChatId,
    required String apiKey,
    String? accessToken,
  }) async {
    _api = YouTubeApi(apiKey: apiKey);
    _liveChatId = liveChatId;
    _seenMessageIds.clear();
    _pageToken = null;

    _isPolling = true;
    _connectionController.add(const ConnectionState.connected());

    await _poll(accessToken);

    _startPolling(accessToken);
  }

  void stop() {
    _pollTimer?.cancel();
    _pollTimer = null;
    _isPolling = false;
    _liveChatId = null;
    _pageToken = null;
    _api = null;
    _connectionController.add(const ConnectionState.disconnected());
  }

  void _startPolling(String? accessToken) {
    _pollTimer?.cancel();
    _pollTimer = Timer.periodic(
      Duration(milliseconds: _pollingInterval),
      (_) => _poll(accessToken),
    );
  }

  Future<void> _poll(String? accessToken) async {
    if (!_isPolling || _api == null || _liveChatId == null) return;

    try {
      final response = await _api!.getLiveChatMessages(
        liveChatId: _liveChatId!,
        pageToken: _pageToken,
        accessToken: accessToken,
      );

      _pageToken = response.nextPageToken;

      if (response.pollingIntervalMillis != _pollingInterval) {
        _pollingInterval = response.pollingIntervalMillis;
        _startPolling(accessToken);
      }

      for (final message in response.messages) {
        if (!_seenMessageIds.contains(message.id)) {
          _seenMessageIds.add(message.id);
          _messageController.add(message);
        }
      }

      // Keep seen messages list from growing too large
      if (_seenMessageIds.length > 1000) {
        final toRemove = _seenMessageIds.take(_seenMessageIds.length - 500).toList();
        _seenMessageIds.removeAll(toRemove);
      }
    } catch (e) {
      _connectionController.add(ConnectionState.error(
        message: 'Polling error: $e',
        error: e,
      ));

      // Back off on error
      _pollingInterval = (_pollingInterval * 1.5).toInt().clamp(5000, 30000);
      _startPolling(accessToken);
    }
  }

  void dispose() {
    stop();
    _messageController.close();
    _connectionController.close();
  }
}
