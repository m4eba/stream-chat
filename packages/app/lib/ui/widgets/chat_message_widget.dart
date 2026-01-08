import 'dart:ui';

import 'package:flutter/material.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_svg/flutter_svg.dart';
import 'package:stream_chat_core/stream_chat_core.dart';

import '../../providers/settings_providers.dart';
import 'emote_widget.dart';

class ChatMessageWidget extends ConsumerWidget {
  final ChatMessage message;
  final String channelId;
  final PlatformType platform;
  final bool showTimestamp;
  final TimestampFormat timestampFormat;
  final bool showBadges;
  final bool compactMode;
  final bool isTimedOut;
  final bool isHighlighted;
  final void Function(String username, String? userId)? onUserTap;

  const ChatMessageWidget({
    super.key,
    required this.message,
    required this.channelId,
    required this.platform,
    this.showTimestamp = true,
    this.timestampFormat = TimestampFormat.time24h,
    this.showBadges = true,
    this.compactMode = false,
    this.isTimedOut = false,
    this.isHighlighted = false,
    this.onUserTap,
  });

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final theme = Theme.of(context);

    if (message.isDeleted) {
      return _DeletedMessage(
        message: message,
        showTimestamp: showTimestamp,
        timestampFormat: timestampFormat,
        compactMode: compactMode,
      );
    }

    final badgeCount = message.user.badges.length.clamp(0, 5);
    final opacity = isTimedOut ? 0.5 : 1.0;

    return Opacity(
      opacity: opacity,
      child: Container(
        color: isHighlighted
            ? theme.colorScheme.primary.withValues(alpha: 0.15)
            : null,
        padding: EdgeInsets.symmetric(
          vertical: compactMode ? 1 : 4,
          horizontal: isHighlighted ? 4 : 0,
        ),
        child: Row(
          crossAxisAlignment: CrossAxisAlignment.baseline,
          textBaseline: TextBaseline.alphabetic,
          children: [
            if (showTimestamp) ...[
              Text(
                _formatTimestamp(message.timestamp),
                style: theme.textTheme.bodyMedium?.copyWith(
                  color: theme.colorScheme.outline,
                  fontFeatures: const [FontFeature.tabularFigures()],
                ),
              ),
              const SizedBox(width: 6),
            ],
            if (showBadges && badgeCount > 0)
              Padding(
                padding: const EdgeInsets.only(right: 4, top: 2),
                child: _BadgesRow(badges: message.user.badges),
              ),
            Expanded(
              child: SelectableText.rich(
                TextSpan(
                  children: [
                    WidgetSpan(
                      alignment: PlaceholderAlignment.baseline,
                      baseline: TextBaseline.alphabetic,
                      child: GestureDetector(
                        onTap: onUserTap != null
                            ? () => onUserTap!(
                                  message.user.username,
                                  message.user.id,
                                )
                            : null,
                        child: MouseRegion(
                          cursor: onUserTap != null
                              ? SystemMouseCursors.click
                              : SystemMouseCursors.text,
                          child: Text(
                            message.user.displayName,
                            style: TextStyle(
                              fontWeight: FontWeight.bold,
                              color: _getUserColor(message.user, theme),
                            ),
                          ),
                        ),
                      ),
                    ),
                    TextSpan(
                      text: ': ',
                      style: TextStyle(color: theme.colorScheme.outline),
                    ),
                    ..._buildMessageFragments(context, ref),
                  ],
                ),
                style: theme.textTheme.bodyMedium,
              ),
            ),
          ],
        ),
      ),
    );
  }

  List<InlineSpan> _buildMessageFragments(BuildContext context, WidgetRef ref) {
    return message.fragments.map((fragment) {
      return fragment.when(
        text: (text) => TextSpan(text: text),
        emote: (text, emote) => WidgetSpan(
          alignment: PlaceholderAlignment.middle,
          child: EmoteWidget(
            emote: emote,
            size: 24,
          ),
        ),
        mention: (text, userId, username) => TextSpan(
          text: text,
          style: TextStyle(
            color: Theme.of(context).colorScheme.primary,
            fontWeight: FontWeight.bold,
          ),
        ),
        link: (text, url) => TextSpan(
          text: text,
          style: TextStyle(
            color: Theme.of(context).colorScheme.primary,
            decoration: TextDecoration.underline,
          ),
        ),
      );
    }).toList();
  }

  Color _getUserColor(ChatUser user, ThemeData theme) {
    if (user.color != null) {
      try {
        final colorValue = int.parse(user.color!.replaceFirst('#', ''), radix: 16);
        return Color(colorValue | 0xFF000000);
      } catch (_) {}
    }

    final colors = [
      Colors.red,
      Colors.blue,
      Colors.green,
      Colors.purple,
      Colors.orange,
      Colors.teal,
      Colors.pink,
      Colors.indigo,
    ];

    final hash = user.username.hashCode.abs();
    return colors[hash % colors.length];
  }

  double _getTimestampWidth(TimestampFormat format) {
    switch (format) {
      case TimestampFormat.time12h:
        return 72; // "12:34 PM"
      case TimestampFormat.time24h:
        return 42; // "12:34"
      case TimestampFormat.relative:
        return 32; // "now", "5m", "12h"
      case TimestampFormat.none:
        return 0;
    }
  }

  String _formatTimestamp(DateTime timestamp) {
    switch (timestampFormat) {
      case TimestampFormat.time12h:
        final hour = timestamp.hour % 12 == 0 ? 12 : timestamp.hour % 12;
        final period = timestamp.hour < 12 ? 'AM' : 'PM';
        return '${hour.toString().padLeft(2)}:${timestamp.minute.toString().padLeft(2, '0')} $period';
      case TimestampFormat.time24h:
        return '${timestamp.hour.toString().padLeft(2, '0')}:${timestamp.minute.toString().padLeft(2, '0')}';
      case TimestampFormat.relative:
        final now = DateTime.now();
        final diff = now.difference(timestamp);
        if (diff.inMinutes < 1) return 'now';
        if (diff.inMinutes < 60) return '${diff.inMinutes}m';
        if (diff.inHours < 24) return '${diff.inHours}h';
        return '${diff.inDays}d';
      case TimestampFormat.none:
        return '';
    }
  }
}

class _BadgesRow extends StatelessWidget {
  final List<UserBadge> badges;

  const _BadgesRow({required this.badges});

  @override
  Widget build(BuildContext context) {
    return Row(
      mainAxisSize: MainAxisSize.min,
      children: badges.take(5).map((badge) {
        if (badge.imageUrl.isEmpty) return const SizedBox.shrink();

        return Padding(
          padding: const EdgeInsets.only(right: 2),
          child: SizedBox(
            width: 18,
            height: 18,
            child: Tooltip(
              message: badge.name,
              child: _buildBadgeImage(badge.imageUrl),
            ),
          ),
        );
      }).toList(),
    );
  }

  Widget _buildBadgeImage(String url) {
    if (url.endsWith('.svg')) {
      return SvgPicture.network(
        url,
        width: 18,
        height: 18,
        fit: BoxFit.contain,
        placeholderBuilder: (_) => const SizedBox.shrink(),
      );
    }
    return Image.network(
      url,
      width: 18,
      height: 18,
      fit: BoxFit.contain,
      errorBuilder: (_, __, ___) => const SizedBox.shrink(),
    );
  }
}

class _DeletedMessage extends StatelessWidget {
  final ChatMessage message;
  final bool showTimestamp;
  final TimestampFormat timestampFormat;
  final bool compactMode;

  const _DeletedMessage({
    required this.message,
    required this.showTimestamp,
    required this.timestampFormat,
    required this.compactMode,
  });

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);

    return Padding(
      padding: EdgeInsets.symmetric(vertical: compactMode ? 1 : 4),
      child: Row(
        crossAxisAlignment: CrossAxisAlignment.baseline,
        textBaseline: TextBaseline.alphabetic,
        children: [
          if (showTimestamp) ...[
            Text(
              _formatTimestamp(message.timestamp),
              style: theme.textTheme.bodyMedium?.copyWith(
                color: theme.colorScheme.outline,
                fontFeatures: const [FontFeature.tabularFigures()],
              ),
            ),
            const SizedBox(width: 6),
          ],
          Expanded(
            child: Text(
              '<message deleted>',
              style: theme.textTheme.bodyMedium?.copyWith(
                color: theme.colorScheme.outline,
                fontStyle: FontStyle.italic,
              ),
            ),
          ),
        ],
      ),
    );
  }

  double _getTimestampWidth(TimestampFormat format) {
    switch (format) {
      case TimestampFormat.time12h:
        return 85;
      case TimestampFormat.time24h:
        return 50;
      case TimestampFormat.relative:
        return 40;
      case TimestampFormat.none:
        return 0;
    }
  }

  String _formatTimestamp(DateTime timestamp) {
    switch (timestampFormat) {
      case TimestampFormat.time12h:
        final hour = timestamp.hour % 12 == 0 ? 12 : timestamp.hour % 12;
        final period = timestamp.hour < 12 ? 'AM' : 'PM';
        return '${hour.toString().padLeft(2)}:${timestamp.minute.toString().padLeft(2, '0')} $period';
      case TimestampFormat.time24h:
        return '${timestamp.hour.toString().padLeft(2, '0')}:${timestamp.minute.toString().padLeft(2, '0')}';
      case TimestampFormat.relative:
        final now = DateTime.now();
        final diff = now.difference(timestamp);
        if (diff.inMinutes < 1) return 'now';
        if (diff.inMinutes < 60) return '${diff.inMinutes}m';
        if (diff.inHours < 24) return '${diff.inHours}h';
        return '${diff.inDays}d';
      case TimestampFormat.none:
        return '';
    }
  }
}
