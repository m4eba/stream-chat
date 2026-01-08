import 'package:flutter/material.dart';
import 'package:go_router/go_router.dart';
import 'package:stream_chat_core/stream_chat_core.dart';

class PlatformSelectScreen extends StatelessWidget {
  const PlatformSelectScreen({super.key});

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);

    return Scaffold(
      appBar: AppBar(
        title: const Text('Add Account'),
      ),
      body: Center(
        child: ConstrainedBox(
          constraints: const BoxConstraints(maxWidth: 400),
          child: Padding(
            padding: const EdgeInsets.all(24),
            child: Column(
              mainAxisAlignment: MainAxisAlignment.center,
              crossAxisAlignment: CrossAxisAlignment.stretch,
              children: [
                Icon(
                  Icons.person_add,
                  size: 64,
                  color: theme.colorScheme.primary,
                ),
                const SizedBox(height: 24),
                Text(
                  'Select Platform',
                  style: theme.textTheme.headlineSmall,
                  textAlign: TextAlign.center,
                ),
                const SizedBox(height: 8),
                Text(
                  'Choose a platform to connect your account',
                  style: theme.textTheme.bodyMedium?.copyWith(
                    color: theme.colorScheme.outline,
                  ),
                  textAlign: TextAlign.center,
                ),
                const SizedBox(height: 32),
                ...PlatformType.values.map((platform) {
                  return Padding(
                    padding: const EdgeInsets.only(bottom: 12),
                    child: _PlatformButton(platform: platform),
                  );
                }),
              ],
            ),
          ),
        ),
      ),
    );
  }
}

class _PlatformButton extends StatelessWidget {
  final PlatformType platform;

  const _PlatformButton({required this.platform});

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    final (color, icon) = _getPlatformStyle(platform);

    return OutlinedButton(
      onPressed: () => context.push('/login/${platform.id}'),
      style: OutlinedButton.styleFrom(
        padding: const EdgeInsets.symmetric(vertical: 16, horizontal: 20),
        side: BorderSide(color: color.withValues(alpha: 0.5)),
        shape: RoundedRectangleBorder(
          borderRadius: BorderRadius.circular(12),
        ),
      ),
      child: Row(
        children: [
          Container(
            width: 40,
            height: 40,
            decoration: BoxDecoration(
              color: color,
              borderRadius: BorderRadius.circular(8),
            ),
            child: Center(child: icon),
          ),
          const SizedBox(width: 16),
          Expanded(
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Text(
                  platform.displayName,
                  style: theme.textTheme.titleMedium?.copyWith(
                    fontWeight: FontWeight.bold,
                  ),
                ),
                Text(
                  _getDescription(platform),
                  style: theme.textTheme.bodySmall?.copyWith(
                    color: theme.colorScheme.outline,
                  ),
                ),
              ],
            ),
          ),
          Icon(
            Icons.chevron_right,
            color: theme.colorScheme.outline,
          ),
        ],
      ),
    );
  }

  (Color, Widget) _getPlatformStyle(PlatformType platform) {
    switch (platform) {
      case PlatformType.twitch:
        return (
          const Color(0xFF9146FF),
          const Icon(Icons.sports_esports, color: Colors.white, size: 22),
        );
      case PlatformType.kick:
        return (
          const Color(0xFF53FC18),
          const Text('K', style: TextStyle(color: Colors.black, fontWeight: FontWeight.bold, fontSize: 20)),
        );
      case PlatformType.youtube:
        return (
          const Color(0xFFFF0000),
          const Icon(Icons.play_circle_filled, color: Colors.white, size: 22),
        );
    }
  }

  String _getDescription(PlatformType platform) {
    switch (platform) {
      case PlatformType.twitch:
        return 'Chat in Twitch streams';
      case PlatformType.kick:
        return 'Chat in Kick streams';
      case PlatformType.youtube:
        return 'Chat in YouTube live streams';
    }
  }
}
