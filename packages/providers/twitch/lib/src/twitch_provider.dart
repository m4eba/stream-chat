import 'dart:async';
import 'dart:convert';

import 'package:dio/dio.dart';
import 'package:stream_chat_core/stream_chat_core.dart';

import 'twitch_api.dart';
import 'twitch_irc.dart';

class TwitchChatProvider implements ChatProvider {
  final TwitchIrcClient _ircClient;
  final TwitchApi? _api;
  final String? _badgeProxyUrl;
  final Dio _dio;
  AuthState _authState;
  Channel? _currentChannel;

  final StreamController<ChatMessage> _messageController =
      StreamController<ChatMessage>.broadcast();
  final StreamController<ChatEvent> _eventController =
      StreamController<ChatEvent>.broadcast();
  final StreamController<ConnectionState> _connectionController =
      StreamController<ConnectionState>.broadcast();

  TwitchChatProvider({
    required AuthState authState,
    String? clientId,
    String? badgeProxyUrl,
  })  : _authState = authState,
        _ircClient = TwitchIrcClient(),
        _api = clientId != null ? TwitchApi(clientId: clientId) : null,
        _badgeProxyUrl = badgeProxyUrl,
        _dio = Dio() {
    _ircClient.messageStream.listen((message) {
      _messageController.add(message);
    });

    _ircClient.eventStream.listen((event) {
      _eventController.add(event);
    });

    _ircClient.connectionState.listen((state) {
      _connectionController.add(state);
    });
  }

  @override
  PlatformType get platform => PlatformType.twitch;

  @override
  String get platformDisplayName => 'Twitch';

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
  bool get isConnected => _ircClient.isConnected;

  @override
  Future<void> connect(Channel channel) async {
    _currentChannel = channel;

    String? token;
    String? username;

    print('TwitchChatProvider.connect: authState is ${_authState.runtimeType}');
    if (_authState is AuthenticatedAuthState) {
      final auth = _authState as AuthenticatedAuthState;
      token = auth.accessToken;
      username = auth.username;
      print('TwitchChatProvider.connect: authenticated as $username');

      // Fetch badges from API and set them on the IRC client
      if (_api != null) {
        try {
          // First, look up the channel to get the broadcaster ID
          print('TwitchChatProvider.connect: looking up channel ${channel.name}');
          final channelInfo = await _api.getChannel(channel.name, token);
          final broadcasterId = channelInfo?.id ?? channel.id;
          print('TwitchChatProvider.connect: broadcasterId = $broadcasterId');

          final globalBadges = await _api.getGlobalBadges(token);
          print('TwitchChatProvider.connect: got ${globalBadges.length} global badges');
          final channelBadges = await _api.getChannelBadges(broadcasterId, token);
          print('TwitchChatProvider.connect: got ${channelBadges.length} channel badges');
          // Merge badges, channel badges override global
          final allBadges = {...globalBadges, ...channelBadges};
          print('TwitchChatProvider.connect: total ${allBadges.length} badges');
          _ircClient.setBadgeMap(allBadges);
        } catch (e, st) {
          // Badge fetch failed, try proxy as fallback
          print('Failed to fetch badges from API: $e');
          await _fetchBadgesFromProxy(channel.name);
        }
      } else {
        print('TwitchChatProvider.connect: _api is null, trying proxy');
        await _fetchBadgesFromProxy(channel.name);
      }
    } else {
      // Anonymous user - use badge proxy
      print('TwitchChatProvider.connect: not authenticated, using badge proxy');
      await _fetchBadgesFromProxy(channel.name);
    }

    await _ircClient.connect(
      channel: channel.name,
      oauthToken: token,
      username: username,
    );
  }

  Future<void> _fetchBadgesFromProxy(String channelName) async {
    if (_badgeProxyUrl == null) {
      print('TwitchChatProvider: no badge proxy URL configured');
      return;
    }

    try {
      print('TwitchChatProvider: fetching badges from proxy for $channelName');

      // Fetch global badges
      final globalResponse = await _dio.get('$_badgeProxyUrl/twitch/badges/global');
      final globalBadges = Map<String, String>.from(globalResponse.data as Map);
      print('TwitchChatProvider: got ${globalBadges.length} global badges from proxy');

      // Fetch channel badges
      final channelResponse = await _dio.get('$_badgeProxyUrl/twitch/badges/channel/$channelName');
      final channelBadges = Map<String, String>.from(channelResponse.data as Map);
      print('TwitchChatProvider: got ${channelBadges.length} channel badges from proxy');

      // Merge badges
      final allBadges = {...globalBadges, ...channelBadges};
      print('TwitchChatProvider: total ${allBadges.length} badges from proxy');
      _ircClient.setBadgeMap(allBadges);
    } catch (e) {
      print('TwitchChatProvider: failed to fetch badges from proxy: $e');
    }
  }

  @override
  Future<void> disconnect() async {
    await _ircClient.disconnect();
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

    await _ircClient.sendMessage(message);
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
    _ircClient.dispose();
    _messageController.close();
    _eventController.close();
    _connectionController.close();
  }
}

class TwitchChatProviderFactory implements ChatProviderFactory {
  @override
  PlatformType get platform => PlatformType.twitch;

  @override
  ChatProvider create({required AuthState authState}) {
    return TwitchChatProvider(authState: authState);
  }
}
