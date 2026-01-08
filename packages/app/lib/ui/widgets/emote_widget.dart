import 'package:cached_network_image/cached_network_image.dart';
import 'package:flutter/material.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:stream_chat_core/stream_chat_core.dart';

import '../../providers/settings_providers.dart';

class EmoteWidget extends ConsumerWidget {
  final Emote emote;
  final double size;
  final bool showTooltip;

  const EmoteWidget({
    super.key,
    required this.emote,
    this.size = 28,
    this.showTooltip = true,
  });

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final settings = ref.watch(settingsProvider);

    final effectiveSize = _getEffectiveSize(settings.emoteSize, size);
    final url = _getBestUrl(effectiveSize);

    Widget emoteImage = CachedNetworkImage(
      imageUrl: url,
      height: effectiveSize,
      fit: BoxFit.contain,
      placeholder: (context, url) => SizedBox(
        width: effectiveSize,
        height: effectiveSize,
      ),
      errorWidget: (context, url, error) => SizedBox(
        width: effectiveSize,
        height: effectiveSize,
        child: Tooltip(
          message: 'Failed to load: ${emote.code}',
          child: Icon(
            Icons.broken_image_outlined,
            size: effectiveSize * 0.6,
            color: Theme.of(context).colorScheme.outline,
          ),
        ),
      ),
    );

    if (emote.isZeroWidth) {
      emoteImage = Positioned(
        child: emoteImage,
      );
    }

    if (showTooltip) {
      return Tooltip(
        message: '${emote.code}\n${emote.provider.displayName}',
        child: emoteImage,
      );
    }

    return emoteImage;
  }

  double _getEffectiveSize(EmoteSize emoteSizeSetting, double baseSize) {
    switch (emoteSizeSetting) {
      case EmoteSize.small:
        return baseSize * 0.75;
      case EmoteSize.medium:
        return baseSize;
      case EmoteSize.large:
        return baseSize * 1.5;
    }
  }

  String _getBestUrl(double size) {
    if (size > 56 && emote.urls.url4x != null) {
      return emote.urls.url4x!;
    }
    if (size > 28 && emote.urls.url2x != null) {
      return emote.urls.url2x!;
    }
    return emote.urls.url1x;
  }
}

class EmoteGridWidget extends StatelessWidget {
  final List<Emote> emotes;
  final ValueChanged<Emote> onEmoteSelected;
  final double emoteSize;
  final int crossAxisCount;

  const EmoteGridWidget({
    super.key,
    required this.emotes,
    required this.onEmoteSelected,
    this.emoteSize = 32,
    this.crossAxisCount = 8,
  });

  @override
  Widget build(BuildContext context) {
    return GridView.builder(
      padding: const EdgeInsets.all(8),
      gridDelegate: SliverGridDelegateWithFixedCrossAxisCount(
        crossAxisCount: crossAxisCount,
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
              size: emoteSize,
            ),
          ),
        );
      },
    );
  }
}
