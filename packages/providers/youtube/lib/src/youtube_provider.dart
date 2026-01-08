import 'dart:async';

import 'package:stream_chat_core/stream_chat_core.dart';

import 'youtube_api.dart';
import 'youtube_live_chat.dart';

class YouTubeChatProvider implements ChatProvider {
  final String apiKey;
  final YouTubeApi _api;
  final YouTubeLiveChatPoller _poller;
  AuthState _authState;
  Channel? _currentChannel;
  String? _liveChatId;

  final StreamController<ChatMessage> _messageController =
      StreamController<ChatMessage>.broadcast();
  final StreamController<ConnectionState> _connectionController =
      StreamController<ConnectionState>.broadcast();

  YouTubeChatProvider({
    required this.apiKey,
    required AuthState authState,
    YouTubeApi? api,
  })  : _authState = authState,
        _api = api ?? YouTubeApi(apiKey: apiKey),
        _poller = YouTubeLiveChatPoller() {
    _poller.messageStream.listen((message) {
      _messageController.add(message);
    });

    _poller.connectionState.listen((state) {
      _connectionController.add(state);
    });
  }

  @override
  PlatformType get platform => PlatformType.youtube;

  @override
  String get platformDisplayName => 'YouTube';

  @override
  Stream<ChatMessage> get messageStream => _messageController.stream;

  @override
  Stream<ConnectionState> get connectionState => _connectionController.stream;

  @override
  AuthState get authState => _authState;

  @override
  bool get canSendMessages => _authState.isAuthenticated;

  @override
  bool get isConnected => _poller.isPolling;

  @override
  Future<void> connect(Channel channel) async {
    _currentChannel = channel;
    _connectionController.add(const ConnectionState.connecting());

    try {
      String? accessToken;
      if (_authState is AuthenticatedAuthState) {
        accessToken = (_authState as AuthenticatedAuthState).accessToken;
      }

      // Get live chat ID for the channel/video
      _liveChatId = await _api.getLiveChatId(
        channel.id,
        accessToken: accessToken,
      );

      if (_liveChatId == null) {
        throw Exception('Could not find active live chat for this channel');
      }

      await _poller.start(
        liveChatId: _liveChatId!,
        apiKey: apiKey,
        accessToken: accessToken,
      );
    } catch (e) {
      _connectionController.add(ConnectionState.error(
        message: 'Failed to connect: $e',
        error: e,
      ));
      rethrow;
    }
  }

  @override
  Future<void> disconnect() async {
    _poller.stop();
    _liveChatId = null;
    _currentChannel = null;
    _connectionController.add(const ConnectionState.disconnected());
  }

  @override
  Future<void> sendMessage(String message) async {
    if (!canSendMessages) {
      throw StateError('Cannot send messages in anonymous mode');
    }

    if (_liveChatId == null) {
      throw StateError('Not connected to a live chat');
    }

    final auth = _authState as AuthenticatedAuthState;
    await _api.sendMessage(
      liveChatId: _liveChatId!,
      message: message,
      accessToken: auth.accessToken,
    );
  }

  @override
  Future<void> updateAuthState(AuthState authState) async {
    _authState = authState;

    if (_currentChannel != null) {
      await disconnect();
      await connect(_currentChannel!);
    }
  }

  @override
  void dispose() {
    _poller.dispose();
    _messageController.close();
    _connectionController.close();
  }
}

class YouTubeChatProviderFactory implements ChatProviderFactory {
  final String apiKey;

  YouTubeChatProviderFactory({required this.apiKey});

  @override
  PlatformType get platform => PlatformType.youtube;

  @override
  ChatProvider create({required AuthState authState}) {
    return YouTubeChatProvider(
      apiKey: apiKey,
      authState: authState,
    );
  }
}
