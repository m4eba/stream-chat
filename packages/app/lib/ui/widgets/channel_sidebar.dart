import 'package:flutter/material.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:go_router/go_router.dart';
import 'package:stream_chat_core/stream_chat_core.dart';

import '../../providers/auth_providers.dart';
import '../../providers/chat_providers.dart';
import '../../providers/filter_providers.dart';

class ChannelSidebar extends ConsumerStatefulWidget {
  const ChannelSidebar({super.key});

  @override
  ConsumerState<ChannelSidebar> createState() => _ChannelSidebarState();
}

class _ChannelSidebarState extends ConsumerState<ChannelSidebar> {
  bool _isExpanded = true;
  double _accountsSectionHeight = 150;
  static const double _minAccountsHeight = 80;
  static const double _maxAccountsHeight = 300;

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);

    return AnimatedContainer(
      duration: const Duration(milliseconds: 200),
      width: _isExpanded ? 280 : 60,
      decoration: BoxDecoration(
        color: theme.colorScheme.surface,
        border: Border(
          right: BorderSide(
            color: theme.dividerColor,
            width: 1,
          ),
        ),
      ),
      child: Column(
        children: [
          _SidebarHeader(
            isExpanded: _isExpanded,
            onToggle: () => setState(() => _isExpanded = !_isExpanded),
          ),
          if (_isExpanded) const _FilterPanel(),
          Expanded(
            child: _isExpanded
                ? const _ChannelList()
                : const _CollapsedSidebar(),
          ),
          if (_isExpanded) _buildResizableDivider(theme),
          _AccountsSection(
            isExpanded: _isExpanded,
            height: _accountsSectionHeight,
          ),
          _SidebarFooter(isExpanded: _isExpanded),
        ],
      ),
    );
  }

  Widget _buildResizableDivider(ThemeData theme) {
    return MouseRegion(
      cursor: SystemMouseCursors.resizeRow,
      child: GestureDetector(
        onVerticalDragUpdate: (details) {
          setState(() {
            _accountsSectionHeight = (_accountsSectionHeight - details.delta.dy)
                .clamp(_minAccountsHeight, _maxAccountsHeight);
          });
        },
        child: Container(
          height: 8,
          color: Colors.transparent,
          child: Center(
            child: Container(
              height: 4,
              margin: const EdgeInsets.symmetric(horizontal: 40),
              decoration: BoxDecoration(
                color: theme.dividerColor,
                borderRadius: BorderRadius.circular(2),
              ),
            ),
          ),
        ),
      ),
    );
  }
}

class _SidebarHeader extends StatelessWidget {
  final bool isExpanded;
  final VoidCallback onToggle;

  const _SidebarHeader({
    required this.isExpanded,
    required this.onToggle,
  });

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);

    return Container(
      height: 56,
      padding: const EdgeInsets.symmetric(horizontal: 8),
      decoration: BoxDecoration(
        border: Border(
          bottom: BorderSide(
            color: theme.dividerColor,
            width: 1,
          ),
        ),
      ),
      child: Row(
        children: [
          if (isExpanded) ...[
            const SizedBox(width: 8),
            Text(
              'Channels',
              style: theme.textTheme.titleMedium?.copyWith(
                fontWeight: FontWeight.bold,
              ),
            ),
            const Spacer(),
          ],
          IconButton(
            icon: Icon(isExpanded ? Icons.chevron_left : Icons.chevron_right),
            onPressed: onToggle,
            tooltip: isExpanded ? 'Collapse' : 'Expand',
          ),
        ],
      ),
    );
  }
}

class _FilterPanel extends ConsumerWidget {
  const _FilterPanel();

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final theme = Theme.of(context);
    final filter = ref.watch(channelFilterProvider);
    final counts = ref.watch(tabCountsProvider);

    return Container(
      padding: const EdgeInsets.all(12),
      decoration: BoxDecoration(
        color: theme.colorScheme.surfaceContainerHighest.withValues(alpha: 0.3),
        border: Border(
          bottom: BorderSide(color: theme.dividerColor),
        ),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          // Search field
          TextField(
            decoration: InputDecoration(
              hintText: 'Search channels...',
              prefixIcon: const Icon(Icons.search, size: 20),
              isDense: true,
              contentPadding: const EdgeInsets.symmetric(vertical: 8),
              border: OutlineInputBorder(
                borderRadius: BorderRadius.circular(8),
                borderSide: BorderSide.none,
              ),
              filled: true,
              fillColor: theme.colorScheme.surface,
              suffixIcon: filter.searchQuery.isNotEmpty
                  ? IconButton(
                      icon: const Icon(Icons.clear, size: 18),
                      onPressed: () {
                        ref.read(channelFilterProvider.notifier).clearSearchQuery();
                      },
                    )
                  : null,
            ),
            onChanged: (value) {
              ref.read(channelFilterProvider.notifier).setSearchQuery(value);
            },
          ),
          const SizedBox(height: 8),
          // Status filter chips
          Wrap(
            spacing: 6,
            runSpacing: 6,
            children: [
              _FilterChip(
                label: 'All (${counts.total})',
                selected: filter.statusFilter == ChannelStatusFilter.all,
                onSelected: () {
                  ref.read(channelFilterProvider.notifier).setStatusFilter(ChannelStatusFilter.all);
                },
              ),
              _FilterChip(
                label: 'Live (${counts.online})',
                selected: filter.statusFilter == ChannelStatusFilter.online,
                onSelected: () {
                  ref.read(channelFilterProvider.notifier).setStatusFilter(ChannelStatusFilter.online);
                },
                activeColor: Colors.red,
              ),
              _FilterChip(
                label: 'Offline (${counts.offline})',
                selected: filter.statusFilter == ChannelStatusFilter.offline,
                onSelected: () {
                  ref.read(channelFilterProvider.notifier).setStatusFilter(ChannelStatusFilter.offline);
                },
              ),
              _FilterChip(
                label: 'Favorites (${counts.favorites})',
                selected: filter.statusFilter == ChannelStatusFilter.favorites,
                onSelected: () {
                  ref.read(channelFilterProvider.notifier).setStatusFilter(ChannelStatusFilter.favorites);
                },
                activeColor: Colors.amber,
              ),
            ],
          ),
          const SizedBox(height: 8),
          // Platform filter icons
          Row(
            children: [
              Text(
                'Platform:',
                style: theme.textTheme.labelSmall?.copyWith(
                  color: theme.colorScheme.outline,
                ),
              ),
              const SizedBox(width: 8),
              ...PlatformType.values.map((platform) {
                final isSelected = filter.platformFilters.isEmpty ||
                    filter.platformFilters.contains(platform);
                return Padding(
                  padding: const EdgeInsets.only(right: 4),
                  child: InkWell(
                    onTap: () {
                      ref.read(channelFilterProvider.notifier).togglePlatformFilter(platform);
                    },
                    borderRadius: BorderRadius.circular(4),
                    child: Opacity(
                      opacity: isSelected ? 1.0 : 0.3,
                      child: Padding(
                        padding: const EdgeInsets.all(4),
                        child: _PlatformIcon(platform: platform, size: 20),
                      ),
                    ),
                  ),
                );
              }),
              const Spacer(),
              if (filter.hasActiveFilters)
                TextButton(
                  onPressed: () {
                    ref.read(channelFilterProvider.notifier).clearAllFilters();
                  },
                  style: TextButton.styleFrom(
                    padding: const EdgeInsets.symmetric(horizontal: 8),
                    minimumSize: Size.zero,
                    tapTargetSize: MaterialTapTargetSize.shrinkWrap,
                  ),
                  child: const Text('Clear', style: TextStyle(fontSize: 12)),
                ),
            ],
          ),
        ],
      ),
    );
  }
}

class _FilterChip extends StatelessWidget {
  final String label;
  final bool selected;
  final VoidCallback onSelected;
  final Color? activeColor;

  const _FilterChip({
    required this.label,
    required this.selected,
    required this.onSelected,
    this.activeColor,
  });

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    final color = activeColor ?? theme.colorScheme.primary;

    return InkWell(
      onTap: onSelected,
      borderRadius: BorderRadius.circular(16),
      child: Container(
        padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 4),
        decoration: BoxDecoration(
          color: selected ? color.withValues(alpha: 0.2) : theme.colorScheme.surface,
          borderRadius: BorderRadius.circular(16),
          border: Border.all(
            color: selected ? color : theme.colorScheme.outline.withValues(alpha: 0.3),
          ),
        ),
        child: Text(
          label,
          style: theme.textTheme.labelSmall?.copyWith(
            color: selected ? color : theme.colorScheme.onSurface,
            fontWeight: selected ? FontWeight.bold : FontWeight.normal,
          ),
        ),
      ),
    );
  }
}

class _ChannelList extends ConsumerWidget {
  const _ChannelList();

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final filteredTabs = ref.watch(filteredTabsProvider);
    final activeTab = ref.watch(activeTabProvider);
    final theme = Theme.of(context);

    if (filteredTabs.isEmpty) {
      return Center(
        child: Padding(
          padding: const EdgeInsets.all(16),
          child: Column(
            mainAxisSize: MainAxisSize.min,
            children: [
              Icon(
                Icons.search_off,
                size: 48,
                color: theme.colorScheme.outline,
              ),
              const SizedBox(height: 8),
              Text(
                'No channels found',
                style: theme.textTheme.bodyMedium?.copyWith(
                  color: theme.colorScheme.outline,
                ),
              ),
            ],
          ),
        ),
      );
    }

    final scrollController = ScrollController();

    return Scrollbar(
      controller: scrollController,
      thumbVisibility: true,
      interactive: true,
      child: ListView.builder(
        controller: scrollController,
        padding: const EdgeInsets.symmetric(vertical: 4),
        itemCount: filteredTabs.length,
        itemBuilder: (context, index) {
          final tab = filteredTabs[index];
          final isActive = activeTab?.id == tab.id;

          return _ChannelTile(
            tab: tab,
            isActive: isActive,
            onTap: () {
              final allTabs = ref.read(chatTabsManagerProvider);
              final tabIndex = allTabs.indexWhere((t) => t.id == tab.id);
              if (tabIndex != -1) {
                ref.read(activeTabIndexProvider.notifier).state = tabIndex;
              }
            },
            onToggleFavorite: () {
              ref.read(chatTabsManagerProvider.notifier).toggleFavorite(tab.id);
            },
          );
        },
      ),
    );
  }
}

class _ChannelTile extends StatelessWidget {
  final ChatTab tab;
  final bool isActive;
  final VoidCallback onTap;
  final VoidCallback onToggleFavorite;

  const _ChannelTile({
    required this.tab,
    required this.isActive,
    required this.onTap,
    required this.onToggleFavorite,
  });

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);

    return InkWell(
      onTap: onTap,
      child: Container(
        padding: const EdgeInsets.symmetric(horizontal: 12, vertical: 8),
        decoration: BoxDecoration(
          color: isActive
              ? theme.colorScheme.primaryContainer.withValues(alpha: 0.3)
              : null,
          border: Border(
            left: BorderSide(
              color: isActive ? theme.colorScheme.primary : Colors.transparent,
              width: 3,
            ),
          ),
        ),
        child: Row(
          children: [
            // Avatar with live indicator
            Stack(
              children: [
                CircleAvatar(
                  radius: 18,
                  backgroundImage: tab.channel.profileImageUrl != null
                      ? NetworkImage(tab.channel.profileImageUrl!)
                      : null,
                  child: tab.channel.profileImageUrl == null
                      ? Text(
                          tab.channel.displayName[0].toUpperCase(),
                          style: const TextStyle(fontWeight: FontWeight.bold),
                        )
                      : null,
                ),
                // Live indicator
                Positioned(
                  right: 0,
                  bottom: 0,
                  child: Container(
                    width: 12,
                    height: 12,
                    decoration: BoxDecoration(
                      color: tab.channel.isLive ? Colors.red : Colors.grey,
                      shape: BoxShape.circle,
                      border: Border.all(
                        color: theme.colorScheme.surface,
                        width: 2,
                      ),
                    ),
                  ),
                ),
              ],
            ),
            const SizedBox(width: 12),
            // Channel info
            Expanded(
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  Row(
                    children: [
                      if (tab.channel.isFavorite)
                        Padding(
                          padding: const EdgeInsets.only(right: 4),
                          child: Icon(
                            Icons.star,
                            size: 14,
                            color: Colors.amber.shade600,
                          ),
                        ),
                      Expanded(
                        child: Text(
                          tab.channel.displayName,
                          style: theme.textTheme.bodyMedium?.copyWith(
                            fontWeight: isActive ? FontWeight.bold : FontWeight.normal,
                          ),
                          overflow: TextOverflow.ellipsis,
                        ),
                      ),
                    ],
                  ),
                  Text(
                    tab.channel.isLive
                        ? '${_formatViewerCount(tab.channel.viewerCount ?? 0)} viewers'
                        : 'Offline',
                    style: theme.textTheme.bodySmall?.copyWith(
                      color: tab.channel.isLive
                          ? theme.colorScheme.error
                          : theme.colorScheme.outline,
                    ),
                  ),
                ],
              ),
            ),
            // Platform icon
            _PlatformIcon(platform: tab.platform, size: 16),
            // Favorite toggle
            IconButton(
              icon: Icon(
                tab.channel.isFavorite ? Icons.star : Icons.star_border,
                size: 18,
                color: tab.channel.isFavorite
                    ? Colors.amber.shade600
                    : theme.colorScheme.outline,
              ),
              onPressed: onToggleFavorite,
              visualDensity: VisualDensity.compact,
              tooltip: tab.channel.isFavorite
                  ? 'Remove from favorites'
                  : 'Add to favorites',
            ),
          ],
        ),
      ),
    );
  }

  String _formatViewerCount(int count) {
    if (count >= 1000000) {
      return '${(count / 1000000).toStringAsFixed(1)}M';
    } else if (count >= 1000) {
      return '${(count / 1000).toStringAsFixed(1)}K';
    }
    return count.toString();
  }
}

class _CollapsedSidebar extends ConsumerWidget {
  const _CollapsedSidebar();

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final filteredTabs = ref.watch(filteredTabsProvider);
    final activeTab = ref.watch(activeTabProvider);
    final theme = Theme.of(context);

    return ListView.builder(
      padding: const EdgeInsets.symmetric(vertical: 4),
      itemCount: filteredTabs.length,
      itemBuilder: (context, index) {
        final tab = filteredTabs[index];
        final isActive = activeTab?.id == tab.id;

        return Padding(
          padding: const EdgeInsets.symmetric(vertical: 2),
          child: Tooltip(
            message: '${tab.channel.displayName} (${tab.channel.isLive ? "Live" : "Offline"})',
            child: InkWell(
              onTap: () {
                final allTabs = ref.read(chatTabsManagerProvider);
                final tabIndex = allTabs.indexWhere((t) => t.id == tab.id);
                if (tabIndex != -1) {
                  ref.read(activeTabIndexProvider.notifier).state = tabIndex;
                }
              },
              child: Container(
                padding: const EdgeInsets.all(8),
                decoration: BoxDecoration(
                  color: isActive
                      ? theme.colorScheme.primaryContainer.withValues(alpha: 0.3)
                      : null,
                  border: Border(
                    left: BorderSide(
                      color: isActive ? theme.colorScheme.primary : Colors.transparent,
                      width: 3,
                    ),
                  ),
                ),
                child: Stack(
                  children: [
                    CircleAvatar(
                      radius: 18,
                      backgroundImage: tab.channel.profileImageUrl != null
                          ? NetworkImage(tab.channel.profileImageUrl!)
                          : null,
                      child: tab.channel.profileImageUrl == null
                          ? Text(tab.channel.displayName[0].toUpperCase())
                          : null,
                    ),
                    Positioned(
                      right: 0,
                      bottom: 0,
                      child: Container(
                        width: 10,
                        height: 10,
                        decoration: BoxDecoration(
                          color: tab.channel.isLive ? Colors.red : Colors.grey,
                          shape: BoxShape.circle,
                          border: Border.all(
                            color: theme.colorScheme.surface,
                            width: 2,
                          ),
                        ),
                      ),
                    ),
                  ],
                ),
              ),
            ),
          ),
        );
      },
    );
  }
}

class _AccountsSection extends ConsumerWidget {
  final bool isExpanded;
  final double height;

  const _AccountsSection({
    required this.isExpanded,
    this.height = 150,
  });

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final theme = Theme.of(context);

    if (!isExpanded) {
      return const SizedBox.shrink();
    }

    final scrollController = ScrollController();

    return SizedBox(
      height: height,
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Padding(
            padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 8),
            child: Row(
              children: [
                Icon(Icons.person, size: 16, color: theme.colorScheme.outline),
                const SizedBox(width: 8),
                Text(
                  'ACCOUNTS',
                  style: theme.textTheme.labelSmall?.copyWith(
                    color: theme.colorScheme.outline,
                    letterSpacing: 1.2,
                  ),
                ),
              ],
            ),
          ),
          Expanded(
            child: Scrollbar(
              controller: scrollController,
              thumbVisibility: true,
              interactive: true,
              child: SingleChildScrollView(
                controller: scrollController,
                child: _AccountsList(isExpanded: isExpanded),
              ),
            ),
          ),
        ],
      ),
    );
  }
}

class _AccountsList extends ConsumerWidget {
  final bool isExpanded;

  const _AccountsList({required this.isExpanded});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final theme = Theme.of(context);

    return Column(
      children: [
        // Show existing accounts
        ...PlatformType.values.map((platform) {
          final accountsAsync = ref.watch(accountsByPlatformProvider(platform));

          return accountsAsync.when(
            data: (accounts) {
              return Column(
                children: accounts.map((account) {
                  return _AccountTile(
                    platform: platform,
                    username: account.displayName,
                    isActive: account.isActive,
                    profileUrl: account.profileImageUrl,
                    accountColor: account.color != null ? Color(account.color!) : null,
                    isExpanded: isExpanded,
                  );
                }).toList(),
              );
            },
            loading: () => const SizedBox.shrink(),
            error: (_, __) => const SizedBox.shrink(),
          );
        }),
        // Add Account button
        ListTile(
          dense: true,
          leading: Icon(
            Icons.add_circle_outline,
            size: 20,
            color: theme.colorScheme.primary,
          ),
          title: Text(
            'Add Account',
            style: theme.textTheme.bodySmall?.copyWith(
              color: theme.colorScheme.primary,
              fontWeight: FontWeight.w500,
            ),
          ),
          onTap: () => context.push('/add-account'),
        ),
      ],
    );
  }
}

class _AccountTile extends StatelessWidget {
  final PlatformType platform;
  final String username;
  final bool isActive;
  final String? profileUrl;
  final Color? accountColor;
  final bool isExpanded;

  const _AccountTile({
    required this.platform,
    required this.username,
    required this.isActive,
    this.profileUrl,
    this.accountColor,
    required this.isExpanded,
  });

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);

    return ListTile(
      dense: true,
      leading: CircleAvatar(
        radius: 14,
        backgroundImage: profileUrl != null ? NetworkImage(profileUrl!) : null,
        child: profileUrl == null ? const Icon(Icons.person, size: 14) : null,
      ),
      title: Text(
        username,
        style: theme.textTheme.bodySmall,
        overflow: TextOverflow.ellipsis,
      ),
      subtitle: Text(
        platform.displayName,
        style: theme.textTheme.labelSmall?.copyWith(
          color: theme.colorScheme.outline,
        ),
      ),
      trailing: Row(
        mainAxisSize: MainAxisSize.min,
        children: [
          // Default account marker
          Container(
            width: 16,
            height: 16,
            decoration: BoxDecoration(
              color: isActive
                  ? theme.colorScheme.primary
                  : theme.colorScheme.surfaceContainerHighest,
              shape: BoxShape.circle,
              border: Border.all(
                color: isActive
                    ? theme.colorScheme.primary
                    : theme.colorScheme.outline.withValues(alpha: 0.5),
                width: 1,
              ),
            ),
            child: Icon(
              Icons.check,
              size: 10,
              color: isActive
                  ? theme.colorScheme.onPrimary
                  : theme.colorScheme.outline.withValues(alpha: 0.5),
            ),
          ),
          const SizedBox(width: 6),
          // Account color marker
          Container(
            width: 16,
            height: 16,
            decoration: BoxDecoration(
              color: accountColor ?? theme.colorScheme.surfaceContainerHighest,
              shape: BoxShape.circle,
              border: Border.all(
                color: theme.colorScheme.outline.withValues(alpha: 0.5),
                width: 1,
              ),
            ),
            child: accountColor == null
                ? Icon(
                    Icons.palette,
                    size: 8,
                    color: theme.colorScheme.outline.withValues(alpha: 0.5),
                  )
                : null,
          ),
        ],
      ),
    );
  }
}

class _SidebarFooter extends StatelessWidget {
  final bool isExpanded;

  const _SidebarFooter({required this.isExpanded});

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);

    return Container(
      decoration: BoxDecoration(
        border: Border(
          top: BorderSide(
            color: theme.dividerColor,
            width: 1,
          ),
        ),
      ),
      child: isExpanded
          ? InkWell(
              onTap: () => context.push('/settings'),
              child: const Padding(
                padding: EdgeInsets.symmetric(horizontal: 16, vertical: 12),
                child: Row(
                  children: [
                    Icon(Icons.settings, size: 24),
                    SizedBox(width: 16),
                    Text('Settings'),
                  ],
                ),
              ),
            )
          : IconButton(
              icon: const Icon(Icons.settings),
              onPressed: () => context.push('/settings'),
              tooltip: 'Settings',
            ),
    );
  }
}

class _PlatformIcon extends StatelessWidget {
  final PlatformType platform;
  final double size;

  const _PlatformIcon({required this.platform, this.size = 20});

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

    return Icon(icon, color: color, size: size);
  }
}
