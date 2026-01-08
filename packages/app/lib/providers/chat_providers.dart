import 'dart:async';

import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:stream_chat_core/stream_chat_core.dart';
import 'package:stream_chat_twitch/stream_chat_twitch.dart';
import 'package:stream_chat_kick/stream_chat_kick.dart';
import 'package:stream_chat_database/stream_chat_database.dart' as db;

import '../services/chat_log_service.dart';
import '../services/window_service.dart';
import 'auth_providers.dart';
import 'database_provider.dart';
import 'emote_providers.dart';
import 'live_status_provider.dart';

/// Parses text fragments to find and replace third-party emote codes
List<MessageFragment> parseThirdPartyEmotes(
  List<MessageFragment> fragments,
  Map<String, Emote> emotes,
) {
  if (emotes.isEmpty) return fragments;

  final result = <MessageFragment>[];

  for (final fragment in fragments) {
    fragment.when(
      text: (text) {
        // Use regex to split while keeping delimiters (spaces)
        final parts = text.split(RegExp(r'(?=\s)|(?<=\s)'));
        var currentText = StringBuffer();

        for (final part in parts) {
          if (part.isEmpty) continue;

          // Check if this part is an emote
          final emote = emotes[part];
          if (emote != null) {
            // Flush any accumulated text
            if (currentText.isNotEmpty) {
              result.add(MessageFragment.text(text: currentText.toString()));
              currentText.clear();
            }
            result.add(MessageFragment.emote(text: part, emote: emote));
          } else {
            currentText.write(part);
          }
        }

        // Flush remaining text
        if (currentText.isNotEmpty) {
          result.add(MessageFragment.text(text: currentText.toString()));
        }
      },
      emote: (text, emote) => result.add(fragment),
      mention: (text, userId, username) => result.add(fragment),
      link: (text, url) => result.add(fragment),
    );
  }

  return result;
}

class ChatTab {
  final String id;
  final Channel channel;
  final PlatformType platform;
  final AuthState authState;
  final bool isConnected;
  final List<ChatMessage> messages;
  final int unreadCount;
  /// Set of user IDs that are currently timed out
  final Set<String> timedOutUserIds;

  const ChatTab({
    required this.id,
    required this.channel,
    required this.platform,
    required this.authState,
    this.isConnected = false,
    this.messages = const [],
    this.unreadCount = 0,
    this.timedOutUserIds = const {},
  });

  ChatTab copyWith({
    String? id,
    Channel? channel,
    PlatformType? platform,
    AuthState? authState,
    bool? isConnected,
    List<ChatMessage>? messages,
    int? unreadCount,
    Set<String>? timedOutUserIds,
  }) {
    return ChatTab(
      id: id ?? this.id,
      channel: channel ?? this.channel,
      platform: platform ?? this.platform,
      authState: authState ?? this.authState,
      isConnected: isConnected ?? this.isConnected,
      messages: messages ?? this.messages,
      unreadCount: unreadCount ?? this.unreadCount,
      timedOutUserIds: timedOutUserIds ?? this.timedOutUserIds,
    );
  }

  bool get canSendMessages => authState.canSendMessages;

  /// Check if a user is timed out
  bool isUserTimedOut(String userId) => timedOutUserIds.contains(userId);
}

final chatTabsManagerProvider = StateNotifierProvider<ChatTabsManager, List<ChatTab>>((ref) {
  return ChatTabsManager(ref);
});

class ChatTabsManager extends StateNotifier<List<ChatTab>> {
  final Ref _ref;
  final Map<String, ChatProvider> _providers = {};
  final Map<String, StreamSubscription> _messageSubscriptions = {};
  final Map<String, StreamSubscription> _eventSubscriptions = {};
  final Map<String, StreamSubscription> _connectionSubscriptions = {};
  StreamSubscription<EmoteNotification>? _emoteNotificationSubscription;
  bool _initialized = false;

  ChatTabsManager(this._ref) : super([]) {
    _init();
  }

  Future<void> _init() async {
    if (_initialized) return;
    _initialized = true;

    // Subscribe to emote notifications
    _emoteNotificationSubscription = _ref
        .read(emoteServiceProvider.notifier)
        .notifications
        .listen(_handleEmoteNotification);

    await restoreOpenChannels();
  }

  void _handleEmoteNotification(EmoteNotification notification) {
    // Find tabs for this channel and add system message
    state = state.map((tab) {
      if (tab.channel.id == notification.channelId &&
          tab.platform == notification.platform) {
        final systemMessage = _createSystemMessage(
          channelId: tab.channel.id,
          platform: tab.platform,
          content: notification.message,
        );
        return tab.copyWith(
          messages: [...tab.messages, systemMessage],
        );
      }
      return tab;
    }).toList();
  }

  db.ChannelDao get _channelDao => _ref.read(channelDaoProvider);

  /// Restores previously open channels from the database
  Future<void> restoreOpenChannels() async {
    final openChannels = await _channelDao.getOpenChannels();
    final accountDao = _ref.read(accountDaoProvider);

    // First, resolve all auth states and prepare tab data
    final tabsToOpen = <({Channel channel, AuthState authState, String? accountId})>[];

    for (final dbChannel in openChannels) {
      final channel = dbChannel.toCoreChannel();
      final accountId = dbChannel.accountId;

      // Determine auth state based on saved account
      AuthState authState;
      if (accountId != null) {
        // Try to get the saved account
        final account = await accountDao.getAccountByUniqueId(accountId);
        if (account != null) {
          authState = account.toAuthState();
        } else {
          // Account no longer exists, use anonymous
          authState = AuthState.anonymous(platform: channel.platform);
        }
      } else {
        authState = AuthState.anonymous(platform: channel.platform);
      }

      tabsToOpen.add((channel: channel, authState: authState, accountId: accountId));
    }

    // Open all tabs at once (they will appear immediately, connections happen in background)
    for (final tabData in tabsToOpen) {
      _openTabInternal(tabData.channel, tabData.authState, tabData.accountId);
    }
  }

  @override
  void dispose() {
    _emoteNotificationSubscription?.cancel();
    for (final sub in _messageSubscriptions.values) {
      sub.cancel();
    }
    for (final sub in _eventSubscriptions.values) {
      sub.cancel();
    }
    for (final sub in _connectionSubscriptions.values) {
      sub.cancel();
    }
    for (final provider in _providers.values) {
      provider.dispose();
    }
    super.dispose();
  }

  String _generateTabId(Channel channel) {
    return '${channel.platform.id}:${channel.id}:${DateTime.now().millisecondsSinceEpoch}';
  }

  Future<void> openTab(Channel channel, {db.Account? account}) async {
    final platform = channel.platform;

    // Determine auth state
    AuthState authState;
    String? accountId;

    if (account != null) {
      // Use the provided account
      authState = account.toAuthState();
      accountId = account.uniqueId;
    } else {
      // Use the default account for the platform
      authState = await _ref.read(accountManagerProvider.notifier).getAuthStateForPlatformAsync(platform);
      if (authState is AuthenticatedAuthState) {
        accountId = authState.id;
      }
    }

    await _openTabInternal(channel, authState, accountId);

    // Save to database
    final tabOrder = state.length - 1;
    await _channelDao.saveOpenChannel(
      channel,
      tabOrder: tabOrder,
      accountId: accountId,
    );
  }

  Future<void> _openTabInternal(Channel channel, AuthState authState, String? accountId) async {
    final tabId = _generateTabId(channel);
    final platform = channel.platform;

    final tab = ChatTab(
      id: tabId,
      channel: channel,
      platform: platform,
      authState: authState,
    );

    // Add tab to state immediately so it appears in the UI right away
    state = [...state, tab];

    // Create chat provider based on platform
    final ChatProvider provider;
    switch (platform) {
      case PlatformType.twitch:
        // TODO: Move these to proper config
        const twitchClientId = 'xrw001nfk846uw3qoad5zfzdut9xm6';
        const badgeProxyUrl = 'http://localhost:8688';
        provider = TwitchChatProvider(
          authState: authState,
          clientId: twitchClientId,
          badgeProxyUrl: badgeProxyUrl,
        );
      case PlatformType.kick:
        provider = KickChatProvider(authState: authState);
      case PlatformType.youtube:
        // YouTube not yet implemented, just return for now
        return;
    }

    _providers[tabId] = provider;

    // Subscribe to connection state changes
    final connectionSub = provider.connectionState.listen((state) {
      if (state is Connected) {
        setConnected(tabId, true);
      } else if (state is Disconnected || state is ConnectionError) {
        setConnected(tabId, false);
      }
    });

    // Subscribe to messages
    final messageSub = provider.messageStream.listen((message) {
      addMessage(tabId, message);
    });

    // Subscribe to events (timeouts, bans, subs, etc.)
    final eventSub = provider.eventStream.listen((event) {
      handleEvent(tabId, event);
    });

    _messageSubscriptions[tabId] = messageSub;
    _eventSubscriptions[tabId] = eventSub;
    _connectionSubscriptions[tabId] = connectionSub;

    // Run connection, emote loading, and status check in background (don't await)
    // This allows the tab to appear immediately while these load
    _initializeTabAsync(tabId, provider, channel, platform);
  }

  /// Initialize tab connections and data in the background
  Future<void> _initializeTabAsync(
    String tabId,
    ChatProvider provider,
    Channel channel,
    PlatformType platform,
  ) async {
    // Connect to the channel
    try {
      await provider.connect(channel);
    } catch (e) {
      print('Failed to connect to ${channel.name}: $e');
    }

    // Load emotes and check status in parallel
    await Future.wait([
      _ref.read(emoteServiceProvider.notifier).loadEmotesForChannel(
            channelId: channel.id,
            platform: platform,
          ),
      _ref.read(liveStatusServiceProvider).checkChannelStatus(channel),
    ]);
  }

  Future<void> closeTab(String tabId) async {
    // Find the tab before removing it to get channel info for database update
    final tab = state.firstWhere((t) => t.id == tabId, orElse: () => throw StateError('Tab not found'));

    await _messageSubscriptions[tabId]?.cancel();
    _messageSubscriptions.remove(tabId);

    await _eventSubscriptions[tabId]?.cancel();
    _eventSubscriptions.remove(tabId);

    await _connectionSubscriptions[tabId]?.cancel();
    _connectionSubscriptions.remove(tabId);

    _providers[tabId]?.dispose();
    _providers.remove(tabId);

    state = state.where((t) => t.id != tabId).toList();

    // Mark channel as closed in database
    await _channelDao.setChannelOpen(
      tab.channel.id,
      tab.channel.platform,
      isOpen: false,
    );
  }

  void addMessage(String tabId, ChatMessage message) {
    // Log message to file
    _ref.read(chatLogServiceProvider).logMessage(message);

    state = state.map((tab) {
      if (tab.id == tabId) {
        // Parse third-party emotes in the message
        final emotes = _ref.read(emoteServiceProvider).getEmotesForChannel(
          '${tab.platform.id}:${tab.channel.id}',
        );
        final parsedFragments = parseThirdPartyEmotes(message.fragments, emotes);
        final processedMessage = message.copyWith(fragments: parsedFragments);

        // Remove user from timed-out list when they send a new message
        var timedOutUserIds = tab.timedOutUserIds;
        if (timedOutUserIds.contains(message.user.id)) {
          timedOutUserIds = Set.from(timedOutUserIds)..remove(message.user.id);
        }

        return tab.copyWith(
          messages: [...tab.messages, processedMessage],
          unreadCount: tab.unreadCount + 1,
          timedOutUserIds: timedOutUserIds,
        );
      }
      return tab;
    }).toList();
  }

  /// Handle chat events (timeouts, bans, subscriptions, etc.)
  void handleEvent(String tabId, ChatEvent event) {
    state = state.map((tab) {
      if (tab.id == tabId) {
        return event.when(
          timeout: (channelId, platform, targetUserId, targetUsername, duration, reason, timestamp) {
            // Add user to timed-out set
            final timedOutUserIds = Set<String>.from(tab.timedOutUserIds)..add(targetUserId);

            // Create system message for the timeout
            final durationStr = _formatDuration(duration);
            final systemMessage = _createSystemMessage(
              channelId: tab.channel.id,
              platform: tab.platform,
              content: '$targetUsername has been timed out for $durationStr',
            );

            return tab.copyWith(
              messages: [...tab.messages, systemMessage],
              timedOutUserIds: timedOutUserIds,
            );
          },
          ban: (channelId, platform, targetUserId, targetUsername, reason, timestamp) {
            // Add user to timed-out set (they won't send messages anyway)
            final timedOutUserIds = Set<String>.from(tab.timedOutUserIds)..add(targetUserId);

            final systemMessage = _createSystemMessage(
              channelId: tab.channel.id,
              platform: tab.platform,
              content: '$targetUsername has been permanently banned',
            );

            return tab.copyWith(
              messages: [...tab.messages, systemMessage],
              timedOutUserIds: timedOutUserIds,
            );
          },
          unban: (channelId, platform, targetUserId, targetUsername, timestamp) {
            // Remove user from timed-out set
            final timedOutUserIds = Set<String>.from(tab.timedOutUserIds)..remove(targetUserId);

            return tab.copyWith(timedOutUserIds: timedOutUserIds);
          },
          chatCleared: (channelId, platform, timestamp) {
            final systemMessage = _createSystemMessage(
              channelId: tab.channel.id,
              platform: tab.platform,
              content: 'Chat has been cleared by a moderator',
            );

            return tab.copyWith(
              messages: [...tab.messages, systemMessage],
            );
          },
          messageDeleted: (channelId, platform, messageId, targetUserId, timestamp) {
            // Mark the specific message as deleted
            final updatedMessages = tab.messages.map((msg) {
              if (msg.id == messageId) {
                return msg.copyWith(isDeleted: true);
              }
              return msg;
            }).toList();

            return tab.copyWith(messages: updatedMessages);
          },
          subscription: (channelId, platform, userId, username, displayName, tier, subType, months, cumulativeMonths, giftCount, recipientUsername, message, timestamp) {
            final subMessage = _createSubscriptionMessage(
              channelId: tab.channel.id,
              platform: tab.platform,
              displayName: displayName,
              tier: tier,
              subType: subType,
              months: months,
              cumulativeMonths: cumulativeMonths,
              giftCount: giftCount,
              recipientUsername: recipientUsername,
            );

            return tab.copyWith(
              messages: [...tab.messages, subMessage],
            );
          },
          raid: (channelId, platform, raiderUsername, raiderDisplayName, viewerCount, timestamp) {
            final systemMessage = _createSystemMessage(
              channelId: tab.channel.id,
              platform: tab.platform,
              content: '$raiderDisplayName is raiding with $viewerCount viewers!',
            );

            return tab.copyWith(
              messages: [...tab.messages, systemMessage],
            );
          },
        );
      }
      return tab;
    }).toList();
  }

  String _formatDuration(Duration duration) {
    if (duration.inDays > 0) {
      return '${duration.inDays} day${duration.inDays > 1 ? 's' : ''}';
    } else if (duration.inHours > 0) {
      return '${duration.inHours} hour${duration.inHours > 1 ? 's' : ''}';
    } else if (duration.inMinutes > 0) {
      return '${duration.inMinutes} minute${duration.inMinutes > 1 ? 's' : ''}';
    } else {
      return '${duration.inSeconds} second${duration.inSeconds > 1 ? 's' : ''}';
    }
  }

  ChatMessage _createSystemMessage({
    required String channelId,
    required PlatformType platform,
    required String content,
  }) {
    return ChatMessage(
      id: 'system-${DateTime.now().millisecondsSinceEpoch}',
      channelId: channelId,
      platform: platform,
      user: ChatUser(
        id: 'system',
        username: 'system',
        displayName: 'System',
        platform: platform,
      ),
      rawContent: content,
      fragments: [MessageFragment.text(text: content)],
      timestamp: DateTime.now(),
      type: MessageType.system,
    );
  }

  ChatMessage _createSubscriptionMessage({
    required String channelId,
    required PlatformType platform,
    required String displayName,
    required SubscriptionTier tier,
    required SubscriptionType subType,
    int? months,
    int? cumulativeMonths,
    int? giftCount,
    String? recipientUsername,
  }) {
    final tierName = switch (tier) {
      SubscriptionTier.prime => 'Prime',
      SubscriptionTier.tier1 => 'Tier 1',
      SubscriptionTier.tier2 => 'Tier 2',
      SubscriptionTier.tier3 => 'Tier 3',
    };

    final content = switch (subType) {
      SubscriptionType.newSub => '$displayName subscribed with $tierName!',
      SubscriptionType.resub => '$displayName resubscribed with $tierName for ${cumulativeMonths ?? months ?? 0} months!',
      SubscriptionType.giftSub => '$displayName gifted a $tierName sub to $recipientUsername!',
      SubscriptionType.anonGiftSub => 'An anonymous user gifted a $tierName sub to $recipientUsername!',
      SubscriptionType.massGiftSub => '$displayName gifted ${giftCount ?? 0} $tierName subs!',
      SubscriptionType.giftPaidUpgrade => '$displayName continued their gift sub!',
    };

    return ChatMessage(
      id: 'sub-${DateTime.now().millisecondsSinceEpoch}',
      channelId: channelId,
      platform: platform,
      user: ChatUser(
        id: 'system',
        username: 'system',
        displayName: 'System',
        platform: platform,
      ),
      rawContent: content,
      fragments: [MessageFragment.text(text: content)],
      timestamp: DateTime.now(),
      type: MessageType.subscription,
    );
  }

  void clearUnread(String tabId) {
    state = state.map((tab) {
      if (tab.id == tabId) {
        return tab.copyWith(unreadCount: 0);
      }
      return tab;
    }).toList();
  }

  void updateAuthState(String tabId, AuthState authState) {
    state = state.map((tab) {
      if (tab.id == tabId) {
        return tab.copyWith(authState: authState);
      }
      return tab;
    }).toList();
  }

  void setConnected(String tabId, bool connected) {
    state = state.map((tab) {
      if (tab.id == tabId) {
        return tab.copyWith(isConnected: connected);
      }
      return tab;
    }).toList();
  }

  void updateChannelInfo(Channel updatedChannel) {
    state = state.map((tab) {
      if (tab.channel.platform == updatedChannel.platform &&
          tab.channel.name.toLowerCase() == updatedChannel.name.toLowerCase()) {
        return tab.copyWith(channel: updatedChannel);
      }
      return tab;
    }).toList();
  }

  /// Toggle favorite status for a channel
  Future<void> toggleFavorite(String tabId) async {
    final tabIndex = state.indexWhere((t) => t.id == tabId);
    if (tabIndex == -1) return;

    final tab = state[tabIndex];
    final newFavorite = !tab.channel.isFavorite;

    // Update database
    await _channelDao.setFavorite(
      tab.channel.id,
      tab.platform,
      newFavorite,
    );

    // Update state
    state = [
      ...state.sublist(0, tabIndex),
      tab.copyWith(channel: tab.channel.copyWith(isFavorite: newFavorite)),
      ...state.sublist(tabIndex + 1),
    ];
  }

  /// Reorder tabs by moving a tab from oldIndex to newIndex
  Future<void> reorderTabs(int oldIndex, int newIndex) async {
    if (oldIndex < newIndex) {
      newIndex -= 1;
    }

    final newState = List<ChatTab>.from(state);
    final item = newState.removeAt(oldIndex);
    newState.insert(newIndex, item);
    state = newState;

    // Persist new order to database
    await _persistTabOrder();
  }

  /// Persist the current tab order to the database
  Future<void> _persistTabOrder() async {
    final updates = <({String id, String platform, int order})>[];
    for (var i = 0; i < state.length; i++) {
      final tab = state[i];
      updates.add((
        id: tab.channel.id,
        platform: tab.platform.id,
        order: i,
      ));
    }
    await _channelDao.updateTabOrders(updates);
  }

  /// Detach a tab to a new window
  Future<bool> detachToNewWindow(String tabId) async {
    if (!WindowService.isDesktop) return false;

    final tabIndex = state.indexWhere((t) => t.id == tabId);
    if (tabIndex == -1) return false;

    final tab = state[tabIndex];

    // Get account ID if authenticated
    String? accountId;
    if (tab.authState is AuthenticatedAuthState) {
      accountId = (tab.authState as AuthenticatedAuthState).id;
    }

    // Open new window with the channel
    final window = await WindowService.detachTab(
      channel: tab.channel,
      accountId: accountId,
    );

    if (window == null) return false;

    // Close the tab in this window (but keep it open in DB for the new window)
    await _closeTabWithoutDbUpdate(tabId);

    return true;
  }

  /// Close a tab without updating the database (used when detaching to new window)
  Future<void> _closeTabWithoutDbUpdate(String tabId) async {
    await _messageSubscriptions[tabId]?.cancel();
    _messageSubscriptions.remove(tabId);

    await _eventSubscriptions[tabId]?.cancel();
    _eventSubscriptions.remove(tabId);

    await _connectionSubscriptions[tabId]?.cancel();
    _connectionSubscriptions.remove(tabId);

    _providers[tabId]?.dispose();
    _providers.remove(tabId);

    state = state.where((t) => t.id != tabId).toList();
  }

  /// Open a tab from window arguments (used for detached windows)
  Future<void> openFromWindowArgs(WindowArgs args) async {
    if (args.channelId == null || args.platform == null) return;

    final platformType = PlatformType.values.firstWhere(
      (p) => p.id == args.platform,
      orElse: () => PlatformType.twitch,
    );

    final channel = Channel(
      id: args.channelId!,
      name: args.channelName ?? args.channelId!,
      displayName: args.displayName ?? args.channelId!,
      platform: platformType,
      profileImageUrl: args.profileImageUrl,
    );

    // Determine auth state
    AuthState authState;
    if (args.accountId != null) {
      final accountDao = _ref.read(accountDaoProvider);
      final account = await accountDao.getAccountByUniqueId(args.accountId!);
      if (account != null) {
        authState = account.toAuthState();
      } else {
        authState = AuthState.anonymous(platform: platformType);
      }
    } else {
      authState = AuthState.anonymous(platform: platformType);
    }

    await _openTabInternal(channel, authState, args.accountId);
  }
}

final activeTabIndexProvider = StateProvider<int>((ref) => 0);

/// Provider for initializing a detached window with its tab
final detachedWindowInitProvider = FutureProvider.family<void, WindowArgs?>((ref, windowArgs) async {
  if (windowArgs == null || !windowArgs.isDetached) return;

  await ref.read(chatTabsManagerProvider.notifier).openFromWindowArgs(windowArgs);
});

final activeTabProvider = Provider<ChatTab?>((ref) {
  final tabs = ref.watch(chatTabsManagerProvider);
  final index = ref.watch(activeTabIndexProvider);

  if (tabs.isEmpty || index >= tabs.length) {
    return null;
  }

  return tabs[index];
});
