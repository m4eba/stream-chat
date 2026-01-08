import 'dart:async';

import 'package:stream_chat_core/stream_chat_core.dart';

import 'kick_api.dart';
import 'kick_websocket.dart';

class KickChatProvider implements ChatProvider {
  final KickApi _api;
  final KickWebSocket _websocket;
  AuthState _authState;
  Channel? _currentChannel;

  final StreamController<ChatMessage> _messageController =
      StreamController<ChatMessage>.broadcast();
  final StreamController<ChatEvent> _eventController =
      StreamController<ChatEvent>.broadcast();
  final StreamController<ConnectionState> _connectionController =
      StreamController<ConnectionState>.broadcast();

  KickChatProvider({
    required AuthState authState,
    KickApi? api,
    KickWebSocket? websocket,
  })  : _authState = authState,
        _api = api ?? KickApi(),
        _websocket = websocket ?? KickWebSocket() {
    _websocket.messageStream.listen((message) {
      _messageController.add(message);
    });

    _websocket.connectionState.listen((state) {
      _connectionController.add(state);
    });

    // TODO: Subscribe to event stream when Kick websocket supports events
  }

  @override
  PlatformType get platform => PlatformType.kick;

  @override
  String get platformDisplayName => 'Kick';

  @override
  Stream<ChatMessage> get messageStream => _messageController.stream;

  @override
  Stream<ChatEvent> get eventStream => _eventController.stream;

  @override
  Stream<ConnectionState> get connectionState => _connectionController.stream;

  @override
  AuthState get authState => _authState;

  @override
  bool get canSendMessages => _authState.isAuthenticated;

  @override
  bool get isConnected => _websocket.isConnected;

  @override
  Future<void> connect(Channel channel) async {
    _currentChannel = channel;

    final channelInfo = await _api.getChannel(channel.name);
    if (channelInfo == null) {
      throw Exception('Channel not found: ${channel.name}');
    }

    await _websocket.connect(chatroomId: channelInfo.chatroomId);
  }

  @override
  Future<void> disconnect() async {
    await _websocket.disconnect();
    _currentChannel = null;
  }

  @override
  Future<void> sendMessage(String message) async {
    if (!canSendMessages) {
      throw StateError('Cannot send messages in anonymous mode');
    }

    if (_currentChannel == null) {
      throw StateError('Not connected to a channel');
    }

    // Kick API for sending messages requires authentication
    // This would use their authenticated API endpoint
    throw UnimplementedError('Kick message sending requires authenticated session');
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
    _websocket.dispose();
    _messageController.close();
    _eventController.close();
    _connectionController.close();
  }
}

class KickChatProviderFactory implements ChatProviderFactory {
  @override
  PlatformType get platform => PlatformType.kick;

  @override
  ChatProvider create({required AuthState authState}) {
    return KickChatProvider(authState: authState);
  }
}
