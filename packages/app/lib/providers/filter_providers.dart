import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:stream_chat_core/stream_chat_core.dart';

import 'chat_providers.dart';

/// Filter modes for channel status
enum ChannelStatusFilter {
  all,
  online,
  offline,
  favorites,
}

/// State for channel filtering
class FilterState {
  final ChannelStatusFilter statusFilter;
  final Set<PlatformType> platformFilters;
  final String searchQuery;

  const FilterState({
    this.statusFilter = ChannelStatusFilter.all,
    this.platformFilters = const {},
    this.searchQuery = '',
  });

  FilterState copyWith({
    ChannelStatusFilter? statusFilter,
    Set<PlatformType>? platformFilters,
    String? searchQuery,
  }) {
    return FilterState(
      statusFilter: statusFilter ?? this.statusFilter,
      platformFilters: platformFilters ?? this.platformFilters,
      searchQuery: searchQuery ?? this.searchQuery,
    );
  }

  /// Check if any filters are active
  bool get hasActiveFilters =>
      statusFilter != ChannelStatusFilter.all ||
      platformFilters.isNotEmpty ||
      searchQuery.isNotEmpty;
}

/// Notifier for filter state management
class FilterNotifier extends StateNotifier<FilterState> {
  FilterNotifier() : super(const FilterState());

  void setStatusFilter(ChannelStatusFilter filter) {
    state = state.copyWith(statusFilter: filter);
  }

  void togglePlatformFilter(PlatformType platform) {
    final newFilters = Set<PlatformType>.from(state.platformFilters);
    if (newFilters.contains(platform)) {
      newFilters.remove(platform);
    } else {
      newFilters.add(platform);
    }
    state = state.copyWith(platformFilters: newFilters);
  }

  void setPlatformFilters(Set<PlatformType> platforms) {
    state = state.copyWith(platformFilters: platforms);
  }

  void setSearchQuery(String query) {
    state = state.copyWith(searchQuery: query);
  }

  void clearAllFilters() {
    state = const FilterState();
  }

  void clearSearchQuery() {
    state = state.copyWith(searchQuery: '');
  }
}

/// Provider for filter state
final channelFilterProvider =
    StateNotifierProvider<FilterNotifier, FilterState>((ref) {
  return FilterNotifier();
});

/// Provider that returns filtered tabs based on current filter state
final filteredTabsProvider = Provider<List<ChatTab>>((ref) {
  final tabs = ref.watch(chatTabsManagerProvider);
  final filter = ref.watch(channelFilterProvider);

  if (!filter.hasActiveFilters) {
    return tabs;
  }

  return tabs.where((tab) {
    // Status filter
    switch (filter.statusFilter) {
      case ChannelStatusFilter.online:
        if (!tab.channel.isLive) return false;
      case ChannelStatusFilter.offline:
        if (tab.channel.isLive) return false;
      case ChannelStatusFilter.favorites:
        if (!tab.channel.isFavorite) return false;
      case ChannelStatusFilter.all:
        break;
    }

    // Platform filter (if any platforms selected, must match one)
    if (filter.platformFilters.isNotEmpty &&
        !filter.platformFilters.contains(tab.platform)) {
      return false;
    }

    // Search filter
    if (filter.searchQuery.isNotEmpty) {
      final query = filter.searchQuery.toLowerCase();
      final displayName = tab.channel.displayName.toLowerCase();
      final channelName = tab.channel.name.toLowerCase();
      if (!displayName.contains(query) && !channelName.contains(query)) {
        return false;
      }
    }

    return true;
  }).toList();
});

/// Provider for count of tabs by status
final tabCountsProvider = Provider<({int total, int online, int offline, int favorites})>((ref) {
  final tabs = ref.watch(chatTabsManagerProvider);

  int online = 0;
  int offline = 0;
  int favorites = 0;

  for (final tab in tabs) {
    if (tab.channel.isLive) {
      online++;
    } else {
      offline++;
    }
    if (tab.channel.isFavorite) {
      favorites++;
    }
  }

  return (
    total: tabs.length,
    online: online,
    offline: offline,
    favorites: favorites,
  );
});
