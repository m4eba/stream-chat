import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

import '../../providers/chat_providers.dart';
import '../../providers/emote_providers.dart';
import '../../providers/split_view_provider.dart';
import 'chat_message_list.dart';
import 'chat_input.dart';

class ChatView extends ConsumerWidget {
  final ChatTab tab;

  const ChatView({super.key, required this.tab});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    return Focus(
      autofocus: true,
      onKeyEvent: (node, event) {
        if (event is KeyDownEvent &&
            event.logicalKey == LogicalKeyboardKey.f5) {
          _refreshEmotes(ref);
          ScaffoldMessenger.of(context).showSnackBar(
            SnackBar(
              content: Text('Refreshing emotes for ${tab.channel.displayName}...'),
              duration: const Duration(seconds: 2),
            ),
          );
          return KeyEventResult.handled;
        }
        return KeyEventResult.ignored;
      },
      child: Column(
        children: [
          _ConnectionBanner(tab: tab),
          Expanded(
            child: ChatMessageList(
              messages: tab.messages,
              channelId: tab.channel.id,
              platform: tab.platform,
              authState: tab.authState,
              timedOutUserIds: tab.timedOutUserIds,
              onUserTap: (username, userId) {
                final splitState = ref.read(splitViewProvider);

                // Enable split view if not already enabled
                if (!splitState.enabled) {
                  ref.read(splitViewProvider.notifier).enableSplit(tab.id);
                }

                // Add user log pane
                ref.read(splitViewProvider.notifier).addUserLogPane(
                  username: username,
                  userId: userId,
                  channelId: tab.channel.id,
                  platform: tab.platform,
                );
              },
            ),
          ),
          ChatInput(
            tab: tab,
            onSendMessage: (message) async {
              // TODO: Send through provider
            },
          ),
        ],
      ),
    );
  }

  void _refreshEmotes(WidgetRef ref) {
    ref.read(emoteServiceProvider.notifier).loadEmotesForChannel(
          channelId: tab.channel.id,
          platform: tab.platform,
          forceRefresh: true,
        );
  }
}

class _ConnectionBanner extends StatelessWidget {
  final ChatTab tab;

  const _ConnectionBanner({required this.tab});

  @override
  Widget build(BuildContext context) {
    if (tab.isConnected) return const SizedBox.shrink();

    final theme = Theme.of(context);

    return Container(
      width: double.infinity,
      padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 8),
      color: theme.colorScheme.errorContainer,
      child: Row(
        children: [
          Icon(
            Icons.wifi_off,
            size: 16,
            color: theme.colorScheme.onErrorContainer,
          ),
          const SizedBox(width: 8),
          Expanded(
            child: Text(
              'Disconnected from chat',
              style: TextStyle(
                color: theme.colorScheme.onErrorContainer,
              ),
            ),
          ),
          TextButton(
            onPressed: () {
              // TODO: Reconnect
            },
            child: const Text('Reconnect'),
          ),
        ],
      ),
    );
  }
}
