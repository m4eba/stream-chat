import 'dart:async';

import 'package:stream_chat_core/stream_chat_core.dart';
import 'package:web_socket_channel/web_socket_channel.dart';

class TwitchIrcClient {
  static const String _wsUrl = 'wss://irc-ws.chat.twitch.tv:443';
  static const String _anonymousUsername = 'justinfan12345';

  WebSocketChannel? _channel;
  String? _currentChannelName;
  String? _username;
  bool _isConnected = false;

  /// Badge map: "badge_set/version" -> image URL
  Map<String, String> _badgeMap = {};

  final StreamController<ChatMessage> _messageController =
      StreamController<ChatMessage>.broadcast();
  final StreamController<ChatEvent> _eventController =
      StreamController<ChatEvent>.broadcast();
  final StreamController<ConnectionState> _connectionController =
      StreamController<ConnectionState>.broadcast();

  StreamSubscription? _subscription;
  Timer? _pingTimer;

  Stream<ChatMessage> get messageStream => _messageController.stream;
  Stream<ChatEvent> get eventStream => _eventController.stream;
  Stream<ConnectionState> get connectionState => _connectionController.stream;
  bool get isConnected => _isConnected;

  /// Set the badge map for resolving badge URLs
  void setBadgeMap(Map<String, String> badgeMap) {
    _badgeMap = badgeMap;
  }

  Future<void> connect({
    required String channel,
    String? oauthToken,
    String? username,
  }) async {
    _connectionController.add(const ConnectionState.connecting());

    try {
      _channel = WebSocketChannel.connect(Uri.parse(_wsUrl));
      await _channel!.ready;

      _subscription = _channel!.stream.listen(
        _handleMessage,
        onError: _handleError,
        onDone: _handleDone,
      );

      if (oauthToken != null && username != null) {
        _username = username;
        _send('PASS oauth:$oauthToken');
        _send('NICK $username');
      } else {
        _username = _anonymousUsername;
        _send('PASS oauth:anonymous');
        _send('NICK $_anonymousUsername');
      }

      _send('CAP REQ :twitch.tv/tags twitch.tv/commands twitch.tv/membership');

      _currentChannelName = channel.toLowerCase();
      _send('JOIN #$_currentChannelName');

      _startPingTimer();
      _isConnected = true;
      _connectionController.add(const ConnectionState.connected());
    } catch (e) {
      _connectionController.add(ConnectionState.error(
        message: 'Failed to connect: $e',
        error: e,
      ));
      rethrow;
    }
  }

  Future<void> disconnect() async {
    _pingTimer?.cancel();
    _pingTimer = null;

    if (_currentChannelName != null) {
      _send('PART #$_currentChannelName');
    }

    await _subscription?.cancel();
    await _channel?.sink.close();

    _channel = null;
    _currentChannelName = null;
    _isConnected = false;
    _connectionController.add(const ConnectionState.disconnected());
  }

  Future<void> sendMessage(String message) async {
    if (_currentChannelName == null) {
      throw StateError('Not connected to a channel');
    }

    _send('PRIVMSG #$_currentChannelName :$message');
  }

  void _send(String message) {
    _channel?.sink.add(message);
  }

  void _startPingTimer() {
    _pingTimer?.cancel();
    _pingTimer = Timer.periodic(const Duration(minutes: 4), (_) {
      _send('PING :tmi.twitch.tv');
    });
  }

  void _handleMessage(dynamic data) {
    final lines = (data as String).split('\r\n');

    for (final line in lines) {
      if (line.isEmpty) continue;

      if (line.startsWith('PING')) {
        _send('PONG :tmi.twitch.tv');
        continue;
      }

      final ircMessage = IrcMessage.parse(line);
      if (ircMessage == null) continue;

      switch (ircMessage.command) {
        case 'PRIVMSG':
          final message = _parsePrivMsg(ircMessage);
          if (message != null) {
            _messageController.add(message);
          }
        case 'CLEARCHAT':
          final event = _parseClearChat(ircMessage);
          if (event != null) {
            _eventController.add(event);
          }
        case 'CLEARMSG':
          final event = _parseClearMsg(ircMessage);
          if (event != null) {
            _eventController.add(event);
          }
        case 'USERNOTICE':
          final result = _parseUserNotice(ircMessage);
          if (result != null) {
            if (result.message != null) {
              _messageController.add(result.message!);
            }
            if (result.event != null) {
              _eventController.add(result.event!);
            }
          }
      }
    }
  }

  ChatMessage? _parsePrivMsg(IrcMessage ircMessage) {
    final tags = ircMessage.tags;
    final channel = ircMessage.params.isNotEmpty
        ? ircMessage.params[0].replaceFirst('#', '')
        : _currentChannelName ?? '';
    final content =
        ircMessage.params.length > 1 ? ircMessage.params[1] : '';

    final userId = tags['user-id'] ?? '';
    final username = ircMessage.prefix?.split('!').first ?? '';
    final displayName = tags['display-name'] ?? username;
    final color = tags['color'];
    final messageId = tags['id'] ?? DateTime.now().millisecondsSinceEpoch.toString();

    final badges = _parseBadges(tags['badges']);
    final isModerator = badges.any((b) => b.id == 'moderator');
    final isSubscriber = badges.any((b) => b.id == 'subscriber');
    final isVip = badges.any((b) => b.id == 'vip');
    final isBroadcaster = badges.any((b) => b.id == 'broadcaster');

    final user = ChatUser(
      id: userId,
      username: username,
      displayName: displayName,
      platform: PlatformType.twitch,
      color: color,
      badges: badges,
      isModerator: isModerator,
      isSubscriber: isSubscriber,
      isVip: isVip,
      isBroadcaster: isBroadcaster,
    );

    final emotePositions = _parseEmotes(tags['emotes'], content);

    final fragments = _parseMessageContent(content, emotePositions);

    final isFirstMsg = tags['first-msg'] == '1';
    final isAction = content.startsWith('\x01ACTION ') && content.endsWith('\x01');
    final cleanContent = isAction
        ? content.substring(8, content.length - 1)
        : content;

    return ChatMessage(
      id: messageId,
      channelId: channel,
      platform: PlatformType.twitch,
      user: user,
      rawContent: cleanContent,
      fragments: fragments,
      timestamp: DateTime.now(),
      type: isAction ? MessageType.action : MessageType.chat,
      isFirstMessage: isFirstMsg,
      replyToMessageId: tags['reply-parent-msg-id'],
      replyToUsername: tags['reply-parent-user-login'],
    );
  }

  List<UserBadge> _parseBadges(String? badgesStr) {
    if (badgesStr == null || badgesStr.isEmpty) return [];

    final badges = <UserBadge>[];
    final badgeParts = badgesStr.split(',');

    for (final part in badgeParts) {
      final split = part.split('/');
      if (split.length != 2) continue;

      final badgeId = split[0];
      final version = split[1];
      final key = '$badgeId/$version';

      // Look up badge URL from the map, skip if not found
      final imageUrl = _badgeMap[key];
      if (imageUrl == null) continue;

      badges.add(UserBadge(
        id: badgeId,
        name: _getBadgeName(badgeId),
        imageUrl: imageUrl,
      ));
    }

    return badges;
  }

  String _getBadgeName(String badgeId) {
    switch (badgeId) {
      case 'broadcaster':
        return 'Broadcaster';
      case 'moderator':
        return 'Moderator';
      case 'vip':
        return 'VIP';
      case 'subscriber':
        return 'Subscriber';
      case 'premium':
        return 'Turbo';
      case 'partner':
        return 'Verified';
      case 'staff':
        return 'Staff';
      default:
        return badgeId;
    }
  }

  List<TwitchEmotePosition> _parseEmotes(String? emotesStr, String content) {
    if (emotesStr == null || emotesStr.isEmpty) return [];

    final positions = <TwitchEmotePosition>[];
    final emoteParts = emotesStr.split('/');

    for (final part in emoteParts) {
      final split = part.split(':');
      if (split.length != 2) continue;

      final emoteId = split[0];
      final ranges = split[1].split(',');

      for (final range in ranges) {
        final rangeSplit = range.split('-');
        if (rangeSplit.length != 2) continue;

        final start = int.tryParse(rangeSplit[0]);
        final end = int.tryParse(rangeSplit[1]);

        if (start == null || end == null) continue;

        final code = content.substring(start, end + 1);

        positions.add(TwitchEmotePosition(
          emote: Emote(
            id: emoteId,
            code: code,
            provider: EmoteProvider.twitch,
            scope: EmoteScope.channel,
            urls: EmoteUrls(
              url1x: 'https://static-cdn.jtvnw.net/emoticons/v2/$emoteId/default/dark/1.0',
              url2x: 'https://static-cdn.jtvnw.net/emoticons/v2/$emoteId/default/dark/2.0',
              url4x: 'https://static-cdn.jtvnw.net/emoticons/v2/$emoteId/default/dark/3.0',
            ),
          ),
          startIndex: start,
          endIndex: end,
        ));
      }
    }

    return positions;
  }

  List<MessageFragment> _parseMessageContent(
    String content,
    List<TwitchEmotePosition> emotePositions,
  ) {
    if (emotePositions.isEmpty) {
      return [MessageFragment.text(text: content)];
    }

    final sorted = List<TwitchEmotePosition>.from(emotePositions)
      ..sort((a, b) => a.startIndex.compareTo(b.startIndex));

    final fragments = <MessageFragment>[];
    var currentIndex = 0;

    for (final position in sorted) {
      if (position.startIndex > currentIndex) {
        fragments.add(MessageFragment.text(
          text: content.substring(currentIndex, position.startIndex),
        ));
      }

      fragments.add(MessageFragment.emote(
        text: content.substring(position.startIndex, position.endIndex + 1),
        emote: position.emote,
      ));

      currentIndex = position.endIndex + 1;
    }

    if (currentIndex < content.length) {
      fragments.add(MessageFragment.text(
        text: content.substring(currentIndex),
      ));
    }

    return fragments;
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
    _eventController.close();
    _connectionController.close();
  }

  /// Parse CLEARCHAT command
  /// Format: @tags :tmi.twitch.tv CLEARCHAT #channel :username (for timeout/ban)
  /// Format: @tags :tmi.twitch.tv CLEARCHAT #channel (for chat clear)
  ChatEvent? _parseClearChat(IrcMessage ircMessage) {
    final tags = ircMessage.tags;
    final channel = ircMessage.params.isNotEmpty
        ? ircMessage.params[0].replaceFirst('#', '')
        : _currentChannelName ?? '';
    final targetUsername = ircMessage.params.length > 1 ? ircMessage.params[1] : null;
    final now = DateTime.now();

    if (targetUsername == null || targetUsername.isEmpty) {
      // Chat was cleared
      return ChatEvent.chatCleared(
        channelId: channel,
        platform: PlatformType.twitch,
        timestamp: now,
      );
    }

    final targetUserId = tags['target-user-id'] ?? '';
    final banDurationStr = tags['ban-duration'];

    if (banDurationStr != null) {
      // Timeout
      final seconds = int.tryParse(banDurationStr) ?? 0;
      return ChatEvent.timeout(
        channelId: channel,
        platform: PlatformType.twitch,
        targetUserId: targetUserId,
        targetUsername: targetUsername,
        duration: Duration(seconds: seconds),
        timestamp: now,
      );
    } else {
      // Permanent ban
      return ChatEvent.ban(
        channelId: channel,
        platform: PlatformType.twitch,
        targetUserId: targetUserId,
        targetUsername: targetUsername,
        timestamp: now,
      );
    }
  }

  /// Parse CLEARMSG command (single message deletion)
  /// Format: @tags :tmi.twitch.tv CLEARMSG #channel :message
  ChatEvent? _parseClearMsg(IrcMessage ircMessage) {
    final tags = ircMessage.tags;
    final channel = ircMessage.params.isNotEmpty
        ? ircMessage.params[0].replaceFirst('#', '')
        : _currentChannelName ?? '';
    final targetMsgId = tags['target-msg-id'] ?? '';
    final targetUserId = tags['login'] ?? '';

    return ChatEvent.messageDeleted(
      channelId: channel,
      platform: PlatformType.twitch,
      messageId: targetMsgId,
      targetUserId: targetUserId,
      timestamp: DateTime.now(),
    );
  }

  /// Parse USERNOTICE command (subs, raids, etc.)
  _UserNoticeResult? _parseUserNotice(IrcMessage ircMessage) {
    final tags = ircMessage.tags;
    final channel = ircMessage.params.isNotEmpty
        ? ircMessage.params[0].replaceFirst('#', '')
        : _currentChannelName ?? '';
    final userMessage = ircMessage.params.length > 1 ? ircMessage.params[1] : null;
    final now = DateTime.now();

    final msgId = tags['msg-id'];
    final userId = tags['user-id'] ?? '';
    final username = tags['login'] ?? '';
    final displayName = tags['display-name'] ?? username;

    // Create user message if there's one attached
    ChatMessage? message;
    if (userMessage != null && userMessage.isNotEmpty) {
      final badges = _parseBadges(tags['badges']);
      final emotePositions = _parseEmotes(tags['emotes'], userMessage);
      final fragments = _parseMessageContent(userMessage, emotePositions);

      message = ChatMessage(
        id: tags['id'] ?? now.millisecondsSinceEpoch.toString(),
        channelId: channel,
        platform: PlatformType.twitch,
        user: ChatUser(
          id: userId,
          username: username,
          displayName: displayName,
          platform: PlatformType.twitch,
          color: tags['color'],
          badges: badges,
        ),
        rawContent: userMessage,
        fragments: fragments,
        timestamp: now,
        type: MessageType.subscription,
      );
    }

    // Parse the event based on msg-id
    ChatEvent? event;
    switch (msgId) {
      case 'sub':
      case 'resub':
        event = ChatEvent.subscription(
          channelId: channel,
          platform: PlatformType.twitch,
          userId: userId,
          username: username,
          displayName: displayName,
          tier: _parseSubTier(tags['msg-param-sub-plan']),
          subType: msgId == 'sub' ? SubscriptionType.newSub : SubscriptionType.resub,
          months: int.tryParse(tags['msg-param-months'] ?? '0'),
          cumulativeMonths: int.tryParse(tags['msg-param-cumulative-months'] ?? '0'),
          message: userMessage,
          timestamp: now,
        );
      case 'subgift':
        event = ChatEvent.subscription(
          channelId: channel,
          platform: PlatformType.twitch,
          userId: userId,
          username: username,
          displayName: displayName,
          tier: _parseSubTier(tags['msg-param-sub-plan']),
          subType: SubscriptionType.giftSub,
          recipientUsername: tags['msg-param-recipient-user-name'],
          timestamp: now,
        );
      case 'submysterygift':
        event = ChatEvent.subscription(
          channelId: channel,
          platform: PlatformType.twitch,
          userId: userId,
          username: username,
          displayName: displayName,
          tier: _parseSubTier(tags['msg-param-sub-plan']),
          subType: SubscriptionType.massGiftSub,
          giftCount: int.tryParse(tags['msg-param-mass-gift-count'] ?? '0'),
          timestamp: now,
        );
      case 'anonsubgift':
        event = ChatEvent.subscription(
          channelId: channel,
          platform: PlatformType.twitch,
          userId: '',
          username: 'AnAnonymousGifter',
          displayName: 'An Anonymous Gifter',
          tier: _parseSubTier(tags['msg-param-sub-plan']),
          subType: SubscriptionType.anonGiftSub,
          recipientUsername: tags['msg-param-recipient-user-name'],
          timestamp: now,
        );
      case 'raid':
        event = ChatEvent.raid(
          channelId: channel,
          platform: PlatformType.twitch,
          raiderUsername: tags['msg-param-login'] ?? username,
          raiderDisplayName: tags['msg-param-displayName'] ?? displayName,
          viewerCount: int.tryParse(tags['msg-param-viewerCount'] ?? '0') ?? 0,
          timestamp: now,
        );
    }

    if (message == null && event == null) return null;
    return _UserNoticeResult(message: message, event: event);
  }

  SubscriptionTier _parseSubTier(String? plan) {
    switch (plan) {
      case 'Prime':
        return SubscriptionTier.prime;
      case '1000':
        return SubscriptionTier.tier1;
      case '2000':
        return SubscriptionTier.tier2;
      case '3000':
        return SubscriptionTier.tier3;
      default:
        return SubscriptionTier.tier1;
    }
  }
}

class _UserNoticeResult {
  final ChatMessage? message;
  final ChatEvent? event;

  _UserNoticeResult({this.message, this.event});
}

class IrcMessage {
  final Map<String, String> tags;
  final String? prefix;
  final String command;
  final List<String> params;

  IrcMessage({
    required this.tags,
    this.prefix,
    required this.command,
    required this.params,
  });

  static IrcMessage? parse(String raw) {
    if (raw.isEmpty) return null;

    var remaining = raw;
    final tags = <String, String>{};
    String? prefix;

    if (remaining.startsWith('@')) {
      final spaceIndex = remaining.indexOf(' ');
      if (spaceIndex == -1) return null;

      final tagsStr = remaining.substring(1, spaceIndex);
      remaining = remaining.substring(spaceIndex + 1);

      for (final tag in tagsStr.split(';')) {
        final parts = tag.split('=');
        if (parts.length == 2) {
          tags[parts[0]] = parts[1];
        } else if (parts.isNotEmpty) {
          tags[parts[0]] = '';
        }
      }
    }

    if (remaining.startsWith(':')) {
      final spaceIndex = remaining.indexOf(' ');
      if (spaceIndex == -1) return null;

      prefix = remaining.substring(1, spaceIndex);
      remaining = remaining.substring(spaceIndex + 1);
    }

    final colonIndex = remaining.indexOf(' :');
    String commandAndParams;
    String? trailing;

    if (colonIndex != -1) {
      commandAndParams = remaining.substring(0, colonIndex);
      trailing = remaining.substring(colonIndex + 2);
    } else {
      commandAndParams = remaining;
    }

    final parts = commandAndParams.split(' ').where((p) => p.isNotEmpty).toList();
    if (parts.isEmpty) return null;

    final command = parts.first;
    final params = parts.skip(1).toList();
    if (trailing != null) {
      params.add(trailing);
    }

    return IrcMessage(
      tags: tags,
      prefix: prefix,
      command: command,
      params: params,
    );
  }
}

class TwitchEmotePosition {
  final Emote emote;
  final int startIndex;
  final int endIndex;

  TwitchEmotePosition({
    required this.emote,
    required this.startIndex,
    required this.endIndex,
  });
}
