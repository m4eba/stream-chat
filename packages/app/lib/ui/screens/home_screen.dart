import 'package:flutter/material.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

import '../../providers/chat_providers.dart';
import '../../providers/split_view_provider.dart';
import '../widgets/chat_tab_bar.dart';
import '../widgets/chat_view.dart';
import '../widgets/split_chat_container.dart';
import '../widgets/channel_sidebar.dart';
import '../dialogs/join_channel_dialog.dart';

class HomeScreen extends ConsumerWidget {
  const HomeScreen({super.key});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final tabs = ref.watch(chatTabsManagerProvider);
    final activeIndex = ref.watch(activeTabIndexProvider);
    final splitState = ref.watch(splitViewProvider);

    return Scaffold(
      body: Row(
        children: [
          const ChannelSidebar(),
          Expanded(
            child: Column(
              children: [
                if (tabs.isNotEmpty) ...[
                  // Tab bar with split controls
                  Row(
                    children: [
                      Expanded(
                        child: ChatTabBar(
                          tabs: tabs,
                          activeIndex: activeIndex,
                          onTabSelected: (index) {
                            ref.read(activeTabIndexProvider.notifier).state = index;
                          },
                          onTabClosed: (tabId) {
                            // Handle tab close in split view
                            final nextTabId = tabs.length > 1
                                ? tabs
                                    .where((t) => t.id != tabId)
                                    .first
                                    .id
                                : null;
                            ref
                                .read(splitViewProvider.notifier)
                                .handleTabClosed(tabId, nextTabId);
                            ref
                                .read(chatTabsManagerProvider.notifier)
                                .closeTab(tabId);
                          },
                          onReorder: (oldIndex, newIndex) {
                            ref
                                .read(chatTabsManagerProvider.notifier)
                                .reorderTabs(oldIndex, newIndex);
                          },
                          onToggleFavorite: (tabId) {
                            ref
                                .read(chatTabsManagerProvider.notifier)
                                .toggleFavorite(tabId);
                          },
                          onDetachTab: (tabId) {
                            ref
                                .read(chatTabsManagerProvider.notifier)
                                .detachToNewWindow(tabId);
                          },
                        ),
                      ),
                      // Split view controls
                      _SplitViewControls(
                        tabs: tabs,
                        activeIndex: activeIndex,
                        splitState: splitState,
                      ),
                    ],
                  ),
                  // Chat content area
                  Expanded(
                    child: splitState.enabled
                        ? const SplitChatContainer()
                        : IndexedStack(
                            index: activeIndex,
                            children:
                                tabs.map((tab) => ChatView(tab: tab)).toList(),
                          ),
                  ),
                ] else ...[
                  Expanded(
                    child: _EmptyState(
                      onJoinChannel: () => _showJoinChannelDialog(context, ref),
                    ),
                  ),
                ],
              ],
            ),
          ),
        ],
      ),
      floatingActionButton: FloatingActionButton(
        onPressed: () => _showJoinChannelDialog(context, ref),
        tooltip: 'Join Channel',
        child: const Icon(Icons.add),
      ),
    );
  }

  void _showJoinChannelDialog(BuildContext context, WidgetRef ref) {
    showDialog(
      context: context,
      builder: (context) => JoinChannelDialog(
        onJoin: (result) {
          ref.read(chatTabsManagerProvider.notifier).openTab(
            result.channel,
            account: result.account,
          );
          Navigator.of(context).pop();
        },
      ),
    );
  }
}

class _SplitViewControls extends ConsumerWidget {
  final List<ChatTab> tabs;
  final int activeIndex;
  final SplitViewState splitState;

  const _SplitViewControls({
    required this.tabs,
    required this.activeIndex,
    required this.splitState,
  });

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final theme = Theme.of(context);

    return Container(
      padding: const EdgeInsets.symmetric(horizontal: 8),
      decoration: BoxDecoration(
        border: Border(
          bottom: BorderSide(
            color: theme.colorScheme.outlineVariant,
          ),
        ),
      ),
      child: Row(
        mainAxisSize: MainAxisSize.min,
        children: [
          // Toggle split view
          IconButton(
            icon: Icon(
              splitState.enabled ? Icons.view_agenda : Icons.view_column,
              size: 20,
            ),
            onPressed: tabs.isNotEmpty
                ? () {
                    final currentTabId =
                        activeIndex < tabs.length ? tabs[activeIndex].id : tabs.first.id;
                    ref.read(splitViewProvider.notifier).toggleSplit(currentTabId);
                  }
                : null,
            tooltip: splitState.enabled ? 'Disable split view' : 'Enable split view',
            visualDensity: VisualDensity.compact,
          ),
          if (splitState.enabled) ...[
            // Toggle orientation
            IconButton(
              icon: Icon(
                splitState.orientation == SplitOrientation.horizontal
                    ? Icons.view_column
                    : Icons.view_agenda,
                size: 20,
              ),
              onPressed: () {
                ref.read(splitViewProvider.notifier).toggleOrientation();
              },
              tooltip: splitState.orientation == SplitOrientation.horizontal
                  ? 'Switch to vertical split'
                  : 'Switch to horizontal split',
              visualDensity: VisualDensity.compact,
            ),
            // Add pane
            PopupMenuButton<String>(
              icon: const Icon(Icons.add, size: 20),
              tooltip: 'Add pane',
              onSelected: (tabId) {
                ref.read(splitViewProvider.notifier).addChatPane(tabId);
              },
              itemBuilder: (context) {
                // Show tabs that are not already in split view
                final currentPaneTabIds = splitState.panes
                    .whereType<SplitPane>()
                    .map((p) => p.content)
                    .whereType<ChatTabContent>()
                    .map((c) => c.tabId)
                    .toSet();

                final availableTabs =
                    tabs.where((t) => !currentPaneTabIds.contains(t.id)).toList();

                if (availableTabs.isEmpty) {
                  return [
                    const PopupMenuItem(
                      enabled: false,
                      child: Text('All channels are in view'),
                    ),
                  ];
                }

                return availableTabs.map((tab) {
                  return PopupMenuItem(
                    value: tab.id,
                    child: Row(
                      children: [
                        const Icon(Icons.chat, size: 16),
                        const SizedBox(width: 8),
                        Text(tab.channel.displayName),
                      ],
                    ),
                  );
                }).toList();
              },
            ),
          ],
        ],
      ),
    );
  }
}

class _EmptyState extends StatelessWidget {
  final VoidCallback onJoinChannel;

  const _EmptyState({required this.onJoinChannel});

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);

    return Center(
      child: Column(
        mainAxisAlignment: MainAxisAlignment.center,
        children: [
          Icon(
            Icons.chat_bubble_outline,
            size: 64,
            color: theme.colorScheme.outline,
          ),
          const SizedBox(height: 16),
          Text(
            'No channels open',
            style: theme.textTheme.headlineSmall?.copyWith(
              color: theme.colorScheme.onSurface,
            ),
          ),
          const SizedBox(height: 8),
          Text(
            'Join a channel to start chatting',
            style: theme.textTheme.bodyMedium?.copyWith(
              color: theme.colorScheme.outline,
            ),
          ),
          const SizedBox(height: 24),
          FilledButton.icon(
            onPressed: onJoinChannel,
            icon: const Icon(Icons.add),
            label: const Text('Join Channel'),
          ),
        ],
      ),
    );
  }
}
