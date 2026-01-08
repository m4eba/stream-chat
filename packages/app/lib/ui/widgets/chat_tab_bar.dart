import 'package:flutter/material.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:stream_chat_core/stream_chat_core.dart';

import '../../providers/auth_providers.dart';
import '../../providers/chat_providers.dart';
import '../../providers/settings_providers.dart';

class ChatTabBar extends ConsumerWidget {
  final List<ChatTab> tabs;
  final int activeIndex;
  final ValueChanged<int> onTabSelected;
  final ValueChanged<String> onTabClosed;
  final void Function(int oldIndex, int newIndex)? onReorder;
  final void Function(String tabId)? onToggleFavorite;
  final void Function(String tabId)? onDetachTab;

  const ChatTabBar({
    super.key,
    required this.tabs,
    required this.activeIndex,
    required this.onTabSelected,
    required this.onTabClosed,
    this.onReorder,
    this.onToggleFavorite,
    this.onDetachTab,
  });

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final theme = Theme.of(context);
    final settings = ref.watch(settingsProvider);

    // Always use multi-row layout for automatic wrapping
    return _buildMultiRowLayout(context, theme, settings);
  }

  Widget _buildSingleRowLayout(BuildContext context, ThemeData theme) {
    return Container(
      height: 40,
      decoration: BoxDecoration(
        color: theme.colorScheme.surface,
        border: Border(
          bottom: BorderSide(
            color: theme.dividerColor,
            width: 1,
          ),
        ),
      ),
      child: ReorderableListView.builder(
        scrollDirection: Axis.horizontal,
        buildDefaultDragHandles: false,
        proxyDecorator: _proxyDecorator,
        itemCount: tabs.length,
        onReorder: (oldIndex, newIndex) {
          onReorder?.call(oldIndex, newIndex);
        },
        itemBuilder: (context, index) {
          final tab = tabs[index];
          final isActive = index == activeIndex;

          return ReorderableDragStartListener(
            key: ValueKey(tab.id),
            index: index,
            child: _ChatTab(
              tab: tab,
              isActive: isActive,
              onTap: () => onTabSelected(index),
              onClose: () => onTabClosed(tab.id),
              onToggleFavorite: onToggleFavorite != null
                  ? () => onToggleFavorite!(tab.id)
                  : null,
              onDetachTab: onDetachTab != null
                  ? () => onDetachTab!(tab.id)
                  : null,
            ),
          );
        },
      ),
    );
  }

  Widget _buildMultiRowLayout(BuildContext context, ThemeData theme, AppSettings settings) {
    return Container(
      constraints: BoxConstraints(
        maxHeight: 40.0 * settings.maxTabRows,
      ),
      decoration: BoxDecoration(
        color: theme.colorScheme.surface,
        border: Border(
          bottom: BorderSide(
            color: theme.dividerColor,
            width: 1,
          ),
        ),
      ),
      child: SingleChildScrollView(
        child: Wrap(
          spacing: 0,
          runSpacing: 0,
          children: tabs.asMap().entries.map((entry) {
            final index = entry.key;
            final tab = entry.value;
            final isActive = index == activeIndex;

            return Draggable<int>(
              key: ValueKey(tab.id),
              data: index,
              feedback: Material(
                elevation: 4,
                color: Colors.transparent,
                child: Opacity(
                  opacity: 0.8,
                  child: _ChatTab(
                    tab: tab,
                    isActive: true,
                    onTap: () {},
                    onClose: () {},
                  ),
                ),
              ),
              childWhenDragging: Opacity(
                opacity: 0.3,
                child: _ChatTab(
                  tab: tab,
                  isActive: isActive,
                  onTap: () {},
                  onClose: () {},
                ),
              ),
              child: DragTarget<int>(
                onWillAcceptWithDetails: (details) => details.data != index,
                onAcceptWithDetails: (details) {
                  onReorder?.call(details.data, index);
                },
                builder: (context, candidateData, rejectedData) {
                  return Container(
                    decoration: candidateData.isNotEmpty
                        ? BoxDecoration(
                            border: Border(
                              left: BorderSide(
                                color: theme.colorScheme.primary,
                                width: 2,
                              ),
                            ),
                          )
                        : null,
                    child: _ChatTab(
                      tab: tab,
                      isActive: isActive,
                      onTap: () => onTabSelected(index),
                      onClose: () => onTabClosed(tab.id),
                      onToggleFavorite: onToggleFavorite != null
                          ? () => onToggleFavorite!(tab.id)
                          : null,
                      onDetachTab: onDetachTab != null
                          ? () => onDetachTab!(tab.id)
                          : null,
                    ),
                  );
                },
              ),
            );
          }).toList(),
        ),
      ),
    );
  }

  Widget _proxyDecorator(Widget child, int index, Animation<double> animation) {
    return AnimatedBuilder(
      animation: animation,
      builder: (context, child) {
        final scale = Tween<double>(begin: 1.0, end: 1.05).animate(animation);
        return Transform.scale(
          scale: scale.value,
          child: Material(
            elevation: 4,
            color: Colors.transparent,
            child: child,
          ),
        );
      },
      child: child,
    );
  }
}

class _ChatTab extends ConsumerWidget {
  final ChatTab tab;
  final bool isActive;
  final VoidCallback onTap;
  final VoidCallback onClose;
  final VoidCallback? onToggleFavorite;
  final VoidCallback? onDetachTab;

  const _ChatTab({
    required this.tab,
    required this.isActive,
    required this.onTap,
    required this.onClose,
    this.onToggleFavorite,
    this.onDetachTab,
  });

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final theme = Theme.of(context);

    // Get account color if authenticated
    Color? accountColor;
    if (tab.authState is AuthenticatedAuthState) {
      final authState = tab.authState as AuthenticatedAuthState;
      final accountAsync = ref.watch(accountByUniqueIdProvider(authState.id));
      accountColor = accountAsync.whenOrNull(
        data: (account) => account?.color != null ? Color(account!.color!) : null,
      );
    }

    return GestureDetector(
      onTap: onTap,
      onSecondaryTap: () => _showContextMenu(context),
      child: Container(
        height: 40,
        constraints: const BoxConstraints(
          minWidth: 120,
          maxWidth: 200,
        ),
        padding: const EdgeInsets.symmetric(horizontal: 12),
        decoration: BoxDecoration(
          color: isActive
              ? theme.colorScheme.primaryContainer.withValues(alpha: 0.3)
              : theme.colorScheme.surface,
          border: Border(
            bottom: BorderSide(
              color: isActive ? theme.colorScheme.primary : Colors.transparent,
              width: 2,
            ),
          ),
        ),
        child: Row(
          mainAxisSize: MainAxisSize.min,
          children: [
            // Drag handle indicator with account color
            Icon(
              Icons.drag_indicator,
              size: 14,
              color: accountColor ?? theme.colorScheme.outline.withValues(alpha: 0.5),
            ),
            const SizedBox(width: 4),
            // Favorite star
            if (tab.channel.isFavorite) ...[
              Icon(
                Icons.star,
                size: 12,
                color: Colors.amber.shade600,
              ),
              const SizedBox(width: 4),
            ],
            _PlatformIcon(platform: tab.platform, size: 16),
            const SizedBox(width: 8),
            Flexible(
              child: Text(
                tab.channel.displayName,
                style: theme.textTheme.bodyMedium?.copyWith(
                  fontWeight: isActive ? FontWeight.bold : FontWeight.normal,
                ),
                overflow: TextOverflow.ellipsis,
              ),
            ),
            if (tab.channel.isLive) ...[
              const SizedBox(width: 6),
              Container(
                width: 8,
                height: 8,
                decoration: const BoxDecoration(
                  color: Colors.red,
                  shape: BoxShape.circle,
                ),
              ),
            ],
            const SizedBox(width: 4),
            InkWell(
              onTap: onClose,
              borderRadius: BorderRadius.circular(12),
              child: Padding(
                padding: const EdgeInsets.all(4),
                child: Icon(
                  Icons.close,
                  size: 14,
                  color: theme.colorScheme.outline,
                ),
              ),
            ),
          ],
        ),
      ),
    );
  }

  void _showContextMenu(BuildContext context) {
    final RenderBox renderBox = context.findRenderObject() as RenderBox;
    final offset = renderBox.localToGlobal(Offset.zero);

    showMenu(
      context: context,
      position: RelativeRect.fromLTRB(
        offset.dx,
        offset.dy + renderBox.size.height,
        offset.dx + renderBox.size.width,
        offset.dy + renderBox.size.height,
      ),
      items: <PopupMenuEntry<void>>[
        // Favorite toggle
        PopupMenuItem<void>(
          child: Row(
            children: [
              Icon(
                tab.channel.isFavorite ? Icons.star : Icons.star_border,
                size: 18,
                color: tab.channel.isFavorite ? Colors.amber : null,
              ),
              const SizedBox(width: 8),
              Text(tab.channel.isFavorite ? 'Remove from Favorites' : 'Add to Favorites'),
            ],
          ),
          onTap: onToggleFavorite,
        ),
        const PopupMenuDivider(),
        PopupMenuItem<void>(
          child: const Row(
            children: [
              Icon(Icons.open_in_new, size: 18),
              SizedBox(width: 8),
              Text('Open in New Window'),
            ],
          ),
          onTap: onDetachTab,
        ),
        PopupMenuItem<void>(
          child: const Row(
            children: [
              Icon(Icons.copy, size: 18),
              SizedBox(width: 8),
              Text('Duplicate Tab'),
            ],
          ),
          onTap: () {
            // TODO: Implement tab duplication
          },
        ),
        const PopupMenuDivider(),
        PopupMenuItem<void>(
          child: Row(
            children: [
              Icon(Icons.close, size: 18, color: Theme.of(context).colorScheme.error),
              const SizedBox(width: 8),
              Text('Close', style: TextStyle(color: Theme.of(context).colorScheme.error)),
            ],
          ),
          onTap: onClose,
        ),
      ],
    );
  }
}

class _PlatformIcon extends StatelessWidget {
  final PlatformType platform;
  final double size;

  const _PlatformIcon({required this.platform, this.size = 20});

  @override
  Widget build(BuildContext context) {
    switch (platform) {
      case PlatformType.twitch:
        return Icon(Icons.sports_esports, color: const Color(0xFF9146FF), size: size);
      case PlatformType.kick:
        return Text(
          'K',
          style: TextStyle(
            color: const Color(0xFF53FC18),
            fontSize: size,
            fontWeight: FontWeight.bold,
          ),
        );
      case PlatformType.youtube:
        return Icon(Icons.play_circle_filled, color: const Color(0xFFFF0000), size: size);
    }
  }
}
