import 'package:flutter/material.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

import '../../providers/chat_providers.dart';
import '../../providers/split_view_provider.dart';
import 'chat_view.dart';
import 'user_log_view.dart';

class SplitChatContainer extends ConsumerWidget {
  const SplitChatContainer({super.key});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final splitState = ref.watch(splitViewProvider);
    final tabs = ref.watch(chatTabsManagerProvider);
    final activeIndex = ref.watch(activeTabIndexProvider);

    // If split view is not enabled or no panes, show regular view
    if (!splitState.enabled || splitState.panes.isEmpty) {
      if (tabs.isEmpty) {
        return const SizedBox.shrink();
      }

      final activeTab = activeIndex < tabs.length ? tabs[activeIndex] : tabs.first;
      return ChatView(tab: activeTab);
    }

    // Build split view
    final children = <Widget>[];

    for (var i = 0; i < splitState.panes.length; i++) {
      final pane = splitState.panes[i];

      if (i > 0) {
        // Add resizable divider between panes
        children.add(
          _SplitDivider(
            orientation: splitState.orientation,
            onDrag: (delta) {
              _handleDividerDrag(ref, splitState, i - 1, i, delta);
            },
          ),
        );
      }

      children.add(
        Expanded(
          flex: (pane.flex * 100).round(),
          child: _SplitPaneWidget(
            pane: pane,
            tabs: tabs,
            onClose: splitState.panes.length > 1
                ? () => ref.read(splitViewProvider.notifier).removePane(pane.id)
                : null,
            onChangeContent: (content) {
              ref.read(splitViewProvider.notifier).updatePaneContent(pane.id, content);
            },
          ),
        ),
      );
    }

    if (splitState.orientation == SplitOrientation.horizontal) {
      return Row(children: children);
    } else {
      return Column(children: children);
    }
  }

  void _handleDividerDrag(
    WidgetRef ref,
    SplitViewState state,
    int leftIndex,
    int rightIndex,
    double delta,
  ) {
    final leftPane = state.panes[leftIndex];
    final rightPane = state.panes[rightIndex];

    // Calculate new flex values based on drag
    final totalFlex = leftPane.flex + rightPane.flex;
    final deltaRatio = delta / 500; // Adjust sensitivity

    final newLeftFlex = (leftPane.flex + deltaRatio).clamp(0.2, totalFlex - 0.2);
    final newRightFlex = totalFlex - newLeftFlex;

    ref.read(splitViewProvider.notifier).updatePaneFlex(leftPane.id, newLeftFlex);
    ref.read(splitViewProvider.notifier).updatePaneFlex(rightPane.id, newRightFlex);
  }
}

class _SplitPaneWidget extends ConsumerWidget {
  final SplitPane pane;
  final List<ChatTab> tabs;
  final VoidCallback? onClose;
  final void Function(SplitPaneContent content) onChangeContent;

  const _SplitPaneWidget({
    required this.pane,
    required this.tabs,
    this.onClose,
    required this.onChangeContent,
  });

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final theme = Theme.of(context);

    return Container(
      decoration: BoxDecoration(
        border: Border.all(
          color: theme.colorScheme.outlineVariant,
          width: 1,
        ),
      ),
      child: Column(
        children: [
          // Pane header with controls
          _PaneHeader(
            pane: pane,
            tabs: tabs,
            onClose: onClose,
            onChangeContent: onChangeContent,
          ),
          // Pane content
          Expanded(
            child: _buildContent(context, ref),
          ),
        ],
      ),
    );
  }

  Widget _buildContent(BuildContext context, WidgetRef ref) {
    switch (pane.content) {
      case ChatTabContent(tabId: final tabId):
        final tab = tabs.where((t) => t.id == tabId).firstOrNull;
        if (tab == null) {
          return _NoContentWidget(
            message: 'Tab not found',
            onSelectTab: tabs.isNotEmpty
                ? () => onChangeContent(ChatTabContent(tabId: tabs.first.id))
                : null,
          );
        }
        return ChatView(tab: tab);

      case UserLogContent(
          username: final username,
          userId: final userId,
          channelId: final channelId,
          platform: final platform,
        ):
        return UserLogView(
          username: username,
          userId: userId,
          channelId: channelId,
          platform: platform,
        );
    }
  }
}

class _PaneHeader extends ConsumerWidget {
  final SplitPane pane;
  final List<ChatTab> tabs;
  final VoidCallback? onClose;
  final void Function(SplitPaneContent content) onChangeContent;

  const _PaneHeader({
    required this.pane,
    required this.tabs,
    this.onClose,
    required this.onChangeContent,
  });

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final theme = Theme.of(context);

    String title;
    IconData icon;

    switch (pane.content) {
      case ChatTabContent(tabId: final tabId):
        final tab = tabs.where((t) => t.id == tabId).firstOrNull;
        title = tab?.channel.displayName ?? 'Unknown';
        icon = Icons.chat;

      case UserLogContent(username: final username):
        title = '$username\'s Log';
        icon = Icons.person;
    }

    return Container(
      height: 32,
      padding: const EdgeInsets.symmetric(horizontal: 8),
      decoration: BoxDecoration(
        color: theme.colorScheme.surfaceContainerHighest,
        border: Border(
          bottom: BorderSide(
            color: theme.colorScheme.outlineVariant,
            width: 1,
          ),
        ),
      ),
      child: Row(
        children: [
          Icon(icon, size: 16, color: theme.colorScheme.onSurfaceVariant),
          const SizedBox(width: 8),
          Expanded(
            child: Text(
              title,
              style: theme.textTheme.labelMedium?.copyWith(
                color: theme.colorScheme.onSurfaceVariant,
              ),
              overflow: TextOverflow.ellipsis,
            ),
          ),
          // Tab selector dropdown
          if (tabs.isNotEmpty && pane.content is ChatTabContent)
            PopupMenuButton<String>(
              icon: Icon(
                Icons.swap_horiz,
                size: 16,
                color: theme.colorScheme.onSurfaceVariant,
              ),
              tooltip: 'Switch channel',
              iconSize: 16,
              padding: EdgeInsets.zero,
              constraints: const BoxConstraints(
                minWidth: 24,
                minHeight: 24,
              ),
              onSelected: (tabId) {
                onChangeContent(ChatTabContent(tabId: tabId));
              },
              itemBuilder: (context) => tabs.map((tab) {
                return PopupMenuItem(
                  value: tab.id,
                  child: Text(tab.channel.displayName),
                );
              }).toList(),
            ),
          if (onClose != null) ...[
            const SizedBox(width: 4),
            InkWell(
              onTap: onClose,
              borderRadius: BorderRadius.circular(4),
              child: Padding(
                padding: const EdgeInsets.all(4),
                child: Icon(
                  Icons.close,
                  size: 14,
                  color: theme.colorScheme.onSurfaceVariant,
                ),
              ),
            ),
          ],
        ],
      ),
    );
  }
}

class _SplitDivider extends StatefulWidget {
  final SplitOrientation orientation;
  final void Function(double delta) onDrag;

  const _SplitDivider({
    required this.orientation,
    required this.onDrag,
  });

  @override
  State<_SplitDivider> createState() => _SplitDividerState();
}

class _SplitDividerState extends State<_SplitDivider> {
  bool _isHovered = false;
  bool _isDragging = false;

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    final isHorizontal = widget.orientation == SplitOrientation.horizontal;

    return MouseRegion(
      cursor: isHorizontal
          ? SystemMouseCursors.resizeColumn
          : SystemMouseCursors.resizeRow,
      onEnter: (_) => setState(() => _isHovered = true),
      onExit: (_) => setState(() => _isHovered = false),
      child: GestureDetector(
        onPanStart: (_) => setState(() => _isDragging = true),
        onPanEnd: (_) => setState(() => _isDragging = false),
        onPanUpdate: (details) {
          widget.onDrag(
            isHorizontal ? details.delta.dx : details.delta.dy,
          );
        },
        child: Container(
          width: isHorizontal ? 6 : double.infinity,
          height: isHorizontal ? double.infinity : 6,
          color: (_isHovered || _isDragging)
              ? theme.colorScheme.primary.withValues(alpha: 0.3)
              : theme.colorScheme.outlineVariant,
          child: Center(
            child: Container(
              width: isHorizontal ? 2 : 32,
              height: isHorizontal ? 32 : 2,
              decoration: BoxDecoration(
                color: (_isHovered || _isDragging)
                    ? theme.colorScheme.primary
                    : theme.colorScheme.outline,
                borderRadius: BorderRadius.circular(1),
              ),
            ),
          ),
        ),
      ),
    );
  }
}

class _NoContentWidget extends StatelessWidget {
  final String message;
  final VoidCallback? onSelectTab;

  const _NoContentWidget({
    required this.message,
    this.onSelectTab,
  });

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);

    return Center(
      child: Column(
        mainAxisAlignment: MainAxisAlignment.center,
        children: [
          Icon(
            Icons.warning_amber,
            size: 48,
            color: theme.colorScheme.outline,
          ),
          const SizedBox(height: 16),
          Text(
            message,
            style: theme.textTheme.bodyLarge?.copyWith(
              color: theme.colorScheme.outline,
            ),
          ),
          if (onSelectTab != null) ...[
            const SizedBox(height: 16),
            TextButton(
              onPressed: onSelectTab,
              child: const Text('Select a channel'),
            ),
          ],
        ],
      ),
    );
  }
}
