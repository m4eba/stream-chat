import 'package:flutter/material.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:stream_chat_core/stream_chat_core.dart';

import '../../providers/settings_providers.dart';
import 'chat_message_widget.dart';

class ChatMessageList extends ConsumerStatefulWidget {
  final List<ChatMessage> messages;
  final String channelId;
  final PlatformType platform;
  final AuthState authState;
  final Set<String> timedOutUserIds;
  final void Function(String username, String? userId)? onUserTap;

  const ChatMessageList({
    super.key,
    required this.messages,
    required this.channelId,
    required this.platform,
    required this.authState,
    this.timedOutUserIds = const {},
    this.onUserTap,
  });

  @override
  ConsumerState<ChatMessageList> createState() => _ChatMessageListState();
}

class _ChatMessageListState extends ConsumerState<ChatMessageList> {
  final ScrollController _scrollController = ScrollController();
  bool _isAtBottom = true;
  bool _showScrollToBottom = false;

  @override
  void initState() {
    super.initState();
    _scrollController.addListener(_onScroll);
  }

  @override
  void dispose() {
    _scrollController.removeListener(_onScroll);
    _scrollController.dispose();
    super.dispose();
  }

  void _onScroll() {
    final isAtBottom = _scrollController.position.pixels >=
        _scrollController.position.maxScrollExtent - 100;

    if (isAtBottom != _isAtBottom) {
      setState(() {
        _isAtBottom = isAtBottom;
        _showScrollToBottom = !isAtBottom;
      });
    }
  }

  @override
  void didUpdateWidget(ChatMessageList oldWidget) {
    super.didUpdateWidget(oldWidget);

    if (widget.messages.length > oldWidget.messages.length && _isAtBottom) {
      WidgetsBinding.instance.addPostFrameCallback((_) {
        _scrollToBottom(animate: false);
      });
    }
  }

  void _scrollToBottom({bool animate = true}) {
    if (_scrollController.hasClients) {
      if (animate) {
        _scrollController.animateTo(
          _scrollController.position.maxScrollExtent,
          duration: const Duration(milliseconds: 100),
          curve: Curves.easeOut,
        );
      } else {
        _scrollController.jumpTo(_scrollController.position.maxScrollExtent);
      }
    }
  }

  /// Check if a message mentions the logged-in user
  bool _isMessageMentioningUser(ChatMessage message, AuthState authState) {
    if (authState is! AuthenticatedAuthState) return false;

    final username = authState.username.toLowerCase();
    final rawContent = message.rawContent.toLowerCase();

    // Check for @username mentions
    if (rawContent.contains('@$username')) return true;

    // Also check display name if different from username
    final displayName = authState.displayName.toLowerCase();
    if (displayName != username) {
      if (rawContent.contains('@$displayName')) return true;
    }

    return false;
  }

  @override
  Widget build(BuildContext context) {
    final settings = ref.watch(settingsProvider);
    final theme = Theme.of(context);

    if (widget.messages.isEmpty) {
      return Center(
        child: Column(
          mainAxisAlignment: MainAxisAlignment.center,
          children: [
            Icon(
              Icons.chat_bubble_outline,
              size: 48,
              color: theme.colorScheme.outline,
            ),
            const SizedBox(height: 16),
            Text(
              'No messages yet',
              style: theme.textTheme.bodyLarge?.copyWith(
                color: theme.colorScheme.outline,
              ),
            ),
            const SizedBox(height: 8),
            Text(
              'Messages will appear here',
              style: theme.textTheme.bodySmall?.copyWith(
                color: theme.colorScheme.outline,
              ),
            ),
          ],
        ),
      );
    }

    return Stack(
      children: [
        ListView.builder(
          controller: _scrollController,
          padding: EdgeInsets.symmetric(
            horizontal: 8,
            vertical: settings.compactMode ? 2 : 8,
          ),
          itemCount: widget.messages.length,
          itemBuilder: (context, index) {
            final message = widget.messages[index];

            if (message.isDeleted && !settings.showDeletedMessages) {
              return const SizedBox.shrink();
            }

            // Check if user is timed out
            final isTimedOut = widget.timedOutUserIds.contains(message.user.id);

            // Check if message mentions the logged-in user
            final isHighlighted = _isMessageMentioningUser(message, widget.authState);

            return ChatMessageWidget(
              message: message,
              channelId: widget.channelId,
              platform: widget.platform,
              showTimestamp: settings.showTimestamps,
              timestampFormat: settings.timestampFormat,
              showBadges: settings.showBadges,
              compactMode: settings.compactMode,
              isTimedOut: isTimedOut,
              isHighlighted: isHighlighted,
              onUserTap: widget.onUserTap,
            );
          },
        ),
        if (_showScrollToBottom)
          Positioned(
            bottom: 16,
            right: 16,
            child: FloatingActionButton.small(
              onPressed: _scrollToBottom,
              tooltip: 'Scroll to bottom',
              child: const Icon(Icons.arrow_downward),
            ),
          ),
      ],
    );
  }
}
