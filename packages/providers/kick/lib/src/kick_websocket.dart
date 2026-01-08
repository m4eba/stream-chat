import 'dart:async';
import 'dart:convert';

import 'package:stream_chat_core/stream_chat_core.dart';
import 'package:web_socket_channel/web_socket_channel.dart';

class KickWebSocket {
  static const String _wsUrl = 'wss://ws-us2.pusher.com/app/32cbd69e4b950bf97679';

  WebSocketChannel? _channel;
  StreamSubscription? _subscription;
  bool _isConnected = false;
  String? _socketId;
  int? _chatroomId;

  final StreamController<ChatMessage> _messageController =
      StreamController<ChatMessage>.broadcast();
  final StreamController<ConnectionState> _connectionController =
      StreamController<ConnectionState>.broadcast();

  Stream<ChatMessage> get messageStream => _messageController.stream;
  Stream<ConnectionState> get connectionState => _connectionController.stream;
  bool get isConnected => _isConnected;

  Future<void> connect({required int chatroomId}) async {
    _chatroomId = chatroomId;
    _connectionController.add(const ConnectionState.connecting());

    try {
      final uri = Uri.parse('$_wsUrl?protocol=7&client=js&version=7.6.0&flash=false');
      _channel = WebSocketChannel.connect(uri);
      await _channel!.ready;

      _subscription = _channel!.stream.listen(
        _handleMessage,
        onError: _handleError,
        onDone: _handleDone,
      );
    } catch (e) {
      _connectionController.add(ConnectionState.error(
        message: 'Failed to connect: $e',
        error: e,
      ));
      rethrow;
    }
  }

  Future<void> disconnect() async {
    if (_chatroomId != null) {
      _unsubscribe('chatrooms.$_chatroomId.v2');
    }

    await _subscription?.cancel();
    await _channel?.sink.close();

    _channel = null;
    _chatroomId = null;
    _socketId = null;
    _isConnected = false;
    _connectionController.add(const ConnectionState.disconnected());
  }

  void _handleMessage(dynamic data) {
    try {
      final message = jsonDecode(data as String) as Map<String, dynamic>;
      final event = message['event'] as String?;
      final messageData = message['data'];
      switch (event) {
        case 'pusher:connection_established':
          _handleConnectionEstablished(messageData);
          break;
        case 'pusher:error':
          _connectionController.add(ConnectionState.error(
            message: 'Pusher error: $messageData',
            error: messageData,
          ));
          break;
        case 'pusher_internal:subscription_succeeded':
          // Subscription confirmed
          break;
        case 'App\\Events\\ChatMessageEvent':
          _handleChatMessage(messageData);
          break;
        case 'App\\Events\\MessageDeletedEvent':
          _handleMessageDeleted(messageData);
          break;
        case 'App\\Events\\UserBannedEvent':
          // Handle user ban
          break;
      }
    } catch (e) {
      print('Error parsing Kick message: $e');
    }
  }

  void _handleConnectionEstablished(dynamic data) {
    final parsed = data is String ? jsonDecode(data) : data;
    _socketId = parsed['socket_id'] as String?;

    _isConnected = true;
    _connectionController.add(const ConnectionState.connected());

    if (_chatroomId != null) {
      _subscribe('chatrooms.$_chatroomId.v2');
    }
  }

  void _handleChatMessage(dynamic data) {
    try {
      final parsed = data is String ? jsonDecode(data) as Map<String, dynamic> : data as Map<String, dynamic>;

      final id = parsed['id'] as String? ?? DateTime.now().millisecondsSinceEpoch.toString();
      final content = parsed['content'] as String? ?? '';
      final sender = parsed['sender'] as Map<String, dynamic>?;

      if (sender == null) return;

      final userId = sender['id']?.toString() ?? '';
      final username = sender['username'] as String? ?? '';
      final slug = sender['slug'] as String? ?? username;

      final identity = sender['identity'] as Map<String, dynamic>?;
      final color = identity?['color'] as String?;

      final badges = <UserBadge>[];
      final badgesList = identity?['badges'] as List?;
      if (badgesList != null) {
        for (final badge in badgesList) {
          final b = badge as Map<String, dynamic>;
          final badgeType = b['type'] as String? ?? '';
          badges.add(UserBadge(
            id: badgeType,
            name: b['text'] as String? ?? '',
            imageUrl: _getBadgeUrl(badgeType),
          ));
        }
      }

      final user = ChatUser(
        id: userId,
        username: slug,
        displayName: username,
        platform: PlatformType.kick,
        color: color,
        badges: badges,
        isModerator: badgesList?.any((b) => b['type'] == 'moderator') ?? false,
        isSubscriber: badgesList?.any((b) => b['type'] == 'subscriber') ?? false,
        isVip: badgesList?.any((b) => b['type'] == 'vip') ?? false,
        isBroadcaster: badgesList?.any((b) => b['type'] == 'broadcaster') ?? false,
      );

      // Parse content for Kick emotes [emote:ID:name]
      final fragments = _parseKickEmotes(content);

      final message = ChatMessage(
        id: id,
        channelId: _chatroomId?.toString() ?? '',
        platform: PlatformType.kick,
        user: user,
        rawContent: content,
        fragments: fragments,
        timestamp: DateTime.now(),
        type: MessageType.chat,
      );

      _messageController.add(message);
    } catch (e) {
      print('Error parsing Kick chat message: $e');
    }
  }

  /// Parse Kick emote syntax [emote:ID:name] from message content
  List<MessageFragment> _parseKickEmotes(String content) {
    final fragments = <MessageFragment>[];
    final emoteRegex = RegExp(r'\[emote:(\d+):([^\]]+)\]');

    int lastEnd = 0;
    for (final match in emoteRegex.allMatches(content)) {
      // Add text before the emote
      if (match.start > lastEnd) {
        final textBefore = content.substring(lastEnd, match.start);
        if (textBefore.isNotEmpty) {
          fragments.add(MessageFragment.text(text: textBefore));
        }
      }

      // Add the emote
      final emoteId = match.group(1)!;
      final emoteName = match.group(2)!;
      final emoteUrl = 'https://files.kick.com/emotes/$emoteId/fullsize';

      fragments.add(MessageFragment.emote(
        text: emoteName,
        emote: Emote(
          id: emoteId,
          code: emoteName,
          provider: EmoteProvider.kick,
          scope: EmoteScope.channel,
          urls: EmoteUrls(
            url1x: emoteUrl,
            url2x: emoteUrl,
            url4x: emoteUrl,
          ),
        ),
      ));

      lastEnd = match.end;
    }

    // Add any remaining text after the last emote
    if (lastEnd < content.length) {
      final remainingText = content.substring(lastEnd);
      if (remainingText.isNotEmpty) {
        fragments.add(MessageFragment.text(text: remainingText));
      }
    }

    // If no emotes found, return the whole content as text
    if (fragments.isEmpty) {
      fragments.add(MessageFragment.text(text: content));
    }

    return fragments;
  }

  /// Get badge URL for Kick badge types
  String _getBadgeUrl(String badgeType) {
    // Badge SVGs from kickdatabase.com
    const baseUrl = 'https://www.kickdatabase.com/kickBadges';
    switch (badgeType) {
      case 'subscriber':
        return '$baseUrl/subscriber.svg';
      case 'moderator':
        return '$baseUrl/moderator.svg';
      case 'vip':
        return '$baseUrl/vip.svg';
      case 'broadcaster':
        return '$baseUrl/broadcaster.svg';
      case 'verified':
        return '$baseUrl/verified.svg';
      case 'og':
        return '$baseUrl/og.svg';
      case 'founder':
        return '$baseUrl/founder.svg';
      case 'staff':
        return '$baseUrl/staff.svg';
      case 'sub_gifter':
        return '$baseUrl/subGifter.svg';
      default:
        return '';
    }
  }

  void _handleMessageDeleted(dynamic data) {
    // Handle message deletion
    // Would need to emit an event or update message state
  }

  void _subscribe(String channel) {
    final message = {
      'event': 'pusher:subscribe',
      'data': {'channel': channel},
    };
    _send(message);
  }

  void _unsubscribe(String channel) {
    final message = {
      'event': 'pusher:unsubscribe',
      'data': {'channel': channel},
    };
    _send(message);
  }

  void _send(Map<String, dynamic> message) {
    _channel?.sink.add(jsonEncode(message));
  }

  void _handleError(Object error) {
    _connectionController.add(ConnectionState.error(
      message: 'WebSocket error: $error',
      error: error,
    ));
  }

  void _handleDone() {
    _isConnected = false;
    _connectionController.add(const ConnectionState.disconnected());
  }

  void dispose() {
    disconnect();
    _messageController.close();
    _connectionController.close();
  }
}
