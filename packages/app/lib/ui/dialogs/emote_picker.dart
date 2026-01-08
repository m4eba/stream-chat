import 'package:flutter/material.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:stream_chat_core/stream_chat_core.dart';

import '../../providers/emote_providers.dart';
import '../widgets/emote_widget.dart';

class EmotePicker extends ConsumerStatefulWidget {
  final String channelId;
  final PlatformType platform;
  final ScrollController scrollController;
  final ValueChanged<Emote> onEmoteSelected;

  const EmotePicker({
    super.key,
    required this.channelId,
    required this.platform,
    required this.scrollController,
    required this.onEmoteSelected,
  });

  @override
  ConsumerState<EmotePicker> createState() => _EmotePickerState();
}

class _EmotePickerState extends ConsumerState<EmotePicker>
    with SingleTickerProviderStateMixin {
  late TabController _tabController;
  final TextEditingController _searchController = TextEditingController();
  String _searchQuery = '';

  @override
  void initState() {
    super.initState();
    _tabController = TabController(length: 4, vsync: this);
  }

  @override
  void dispose() {
    _tabController.dispose();
    _searchController.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    final emoteCache = ref.watch(emoteServiceProvider);
    final allEmotes = emoteCache.getEmotesForChannel(
      '${widget.platform.id}:${widget.channelId}',
    );

    final filteredEmotes = _searchQuery.isEmpty
        ? allEmotes.values.toList()
        : allEmotes.values
            .where((e) =>
                e.code.toLowerCase().contains(_searchQuery.toLowerCase()))
            .toList();

    final groupedEmotes = _groupEmotes(filteredEmotes);

    return Container(
      decoration: BoxDecoration(
        color: theme.colorScheme.surface,
        borderRadius: const BorderRadius.vertical(top: Radius.circular(16)),
      ),
      child: Column(
        children: [
          Container(
            margin: const EdgeInsets.only(top: 8),
            width: 40,
            height: 4,
            decoration: BoxDecoration(
              color: theme.colorScheme.outline,
              borderRadius: BorderRadius.circular(2),
            ),
          ),
          Padding(
            padding: const EdgeInsets.all(16),
            child: TextField(
              controller: _searchController,
              decoration: InputDecoration(
                hintText: 'Search emotes...',
                prefixIcon: const Icon(Icons.search),
                border: OutlineInputBorder(
                  borderRadius: BorderRadius.circular(8),
                ),
                contentPadding: const EdgeInsets.symmetric(horizontal: 12),
              ),
              onChanged: (value) => setState(() => _searchQuery = value),
            ),
          ),
          TabBar(
            controller: _tabController,
            tabs: [
              Tab(text: widget.platform.displayName),
              const Tab(text: '7TV'),
              const Tab(text: 'BTTV'),
              const Tab(text: 'FFZ'),
            ],
          ),
          Expanded(
            child: TabBarView(
              controller: _tabController,
              children: [
                _EmoteGrid(
                  emotes: groupedEmotes[EmoteProvider.twitch] ?? [],
                  onEmoteSelected: widget.onEmoteSelected,
                  scrollController: widget.scrollController,
                ),
                _EmoteGrid(
                  emotes: groupedEmotes[EmoteProvider.seventv] ?? [],
                  onEmoteSelected: widget.onEmoteSelected,
                  scrollController: widget.scrollController,
                ),
                _EmoteGrid(
                  emotes: groupedEmotes[EmoteProvider.betterttv] ?? [],
                  onEmoteSelected: widget.onEmoteSelected,
                  scrollController: widget.scrollController,
                ),
                _EmoteGrid(
                  emotes: groupedEmotes[EmoteProvider.frankerfacez] ?? [],
                  onEmoteSelected: widget.onEmoteSelected,
                  scrollController: widget.scrollController,
                ),
              ],
            ),
          ),
        ],
      ),
    );
  }

  Map<EmoteProvider, List<Emote>> _groupEmotes(List<Emote> emotes) {
    final grouped = <EmoteProvider, List<Emote>>{};
    for (final emote in emotes) {
      grouped.putIfAbsent(emote.provider, () => []).add(emote);
    }
    return grouped;
  }
}

class _EmoteGrid extends StatelessWidget {
  final List<Emote> emotes;
  final ValueChanged<Emote> onEmoteSelected;
  final ScrollController scrollController;

  const _EmoteGrid({
    required this.emotes,
    required this.onEmoteSelected,
    required this.scrollController,
  });

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);

    if (emotes.isEmpty) {
      return Center(
        child: Column(
          mainAxisAlignment: MainAxisAlignment.center,
          children: [
            Icon(
              Icons.emoji_emotions_outlined,
              size: 48,
              color: theme.colorScheme.outline,
            ),
            const SizedBox(height: 16),
            Text(
              'No emotes found',
              style: theme.textTheme.bodyLarge?.copyWith(
                color: theme.colorScheme.outline,
              ),
            ),
          ],
        ),
      );
    }

    return GridView.builder(
      controller: scrollController,
      padding: const EdgeInsets.all(8),
      gridDelegate: const SliverGridDelegateWithFixedCrossAxisCount(
        crossAxisCount: 8,
        crossAxisSpacing: 4,
        mainAxisSpacing: 4,
      ),
      itemCount: emotes.length,
      itemBuilder: (context, index) {
        final emote = emotes[index];
        return InkWell(
          onTap: () => onEmoteSelected(emote),
          borderRadius: BorderRadius.circular(4),
          child: Padding(
            padding: const EdgeInsets.all(4),
            child: EmoteWidget(
              emote: emote,
              size: 32,
            ),
          ),
        );
      },
    );
  }
}
