import 'package:flutter/material.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:stream_chat_core/stream_chat_core.dart';

import '../../providers/chat_providers.dart';
import '../widgets/chat_message_list.dart';
import '../widgets/chat_input.dart';

class ChatScreen extends ConsumerWidget {
  final String platform;
  final String channelId;

  const ChatScreen({
    super.key,
    required this.platform,
    required this.channelId,
  });

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final tabs = ref.watch(chatTabsManagerProvider);
    final matchingTab = tabs.where(
      (t) => t.platform.id == platform && t.channel.id == channelId,
    ).firstOrNull;

    if (matchingTab == null) {
      return Scaffold(
        appBar: AppBar(
          title: Text('$platform / $channelId'),
        ),
        body: const Center(
          child: Text('Channel not found'),
        ),
      );
    }

    return Scaffold(
      appBar: AppBar(
        title: Row(
          children: [
            _PlatformIcon(platform: matchingTab.platform),
            const SizedBox(width: 8),
            Text(matchingTab.channel.displayName),
            if (matchingTab.channel.isLive) ...[
              const SizedBox(width: 8),
              Container(
                padding: const EdgeInsets.symmetric(horizontal: 6, vertical: 2),
                decoration: BoxDecoration(
                  color: Colors.red,
                  borderRadius: BorderRadius.circular(4),
                ),
                child: const Text(
                  'LIVE',
                  style: TextStyle(
                    fontSize: 10,
                    fontWeight: FontWeight.bold,
                    color: Colors.white,
                  ),
                ),
              ),
            ],
          ],
        ),
        actions: [
          IconButton(
            icon: Icon(
              matchingTab.isConnected ? Icons.wifi : Icons.wifi_off,
              color: matchingTab.isConnected ? Colors.green : Colors.red,
            ),
            onPressed: null,
            tooltip: matchingTab.isConnected ? 'Connected' : 'Disconnected',
          ),
        ],
      ),
      body: Column(
        children: [
          Expanded(
            child: ChatMessageList(
              messages: matchingTab.messages,
              channelId: channelId,
              platform: matchingTab.platform,
              authState: matchingTab.authState,
              timedOutUserIds: matchingTab.timedOutUserIds,
            ),
          ),
          ChatInput(
            tab: matchingTab,
            onSendMessage: (message) async {
              // TODO: Send message through provider
            },
          ),
        ],
      ),
    );
  }
}

class _PlatformIcon extends StatelessWidget {
  final PlatformType platform;

  const _PlatformIcon({required this.platform});

  @override
  Widget build(BuildContext context) {
    IconData icon;
    Color color;

    switch (platform) {
      case PlatformType.twitch:
        icon = Icons.sports_esports;
        color = const Color(0xFF9146FF);
      case PlatformType.kick:
        icon = Icons.flash_on;
        color = const Color(0xFF53FC18);
      case PlatformType.youtube:
        icon = Icons.play_circle_filled;
        color = const Color(0xFFFF0000);
    }

    return Icon(icon, color: color, size: 20);
  }
}
