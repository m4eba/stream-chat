import 'dart:io';
import 'package:file_picker/file_picker.dart';
import 'package:flex_color_picker/flex_color_picker.dart';
import 'package:flutter/material.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:stream_chat_core/stream_chat_core.dart';
import 'package:stream_chat_database/stream_chat_database.dart';

import '../../providers/auth_providers.dart';
import '../../providers/settings_providers.dart';

class SettingsScreen extends ConsumerWidget {
  const SettingsScreen({super.key});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final settings = ref.watch(settingsProvider);

    return Scaffold(
      appBar: AppBar(
        title: const Text('Settings'),
      ),
      body: ListView(
        children: [
          _SectionHeader(title: 'Accounts'),
          _AccountsSection(),
          _SectionHeader(title: 'Chat'),
          SwitchListTile(
            title: const Text('Show Timestamps'),
            subtitle: const Text('Display message timestamps'),
            value: settings.showTimestamps,
            onChanged: (value) {
              ref.read(settingsProvider.notifier).updateSettings(
                    (s) => s.copyWith(showTimestamps: value),
                  );
            },
          ),
          ListTile(
            title: const Text('Timestamp Format'),
            subtitle: Text(_formatTimestampFormat(settings.timestampFormat)),
            enabled: settings.showTimestamps,
            onTap: settings.showTimestamps
                ? () => _showTimestampFormatDialog(context, ref, settings)
                : null,
          ),
          SwitchListTile(
            title: const Text('Show Badges'),
            subtitle: const Text('Display user badges'),
            value: settings.showBadges,
            onChanged: (value) {
              ref.read(settingsProvider.notifier).updateSettings(
                    (s) => s.copyWith(showBadges: value),
                  );
            },
          ),
          SwitchListTile(
            title: const Text('Show Deleted Messages'),
            subtitle: const Text('Show messages that have been deleted'),
            value: settings.showDeletedMessages,
            onChanged: (value) {
              ref.read(settingsProvider.notifier).updateSettings(
                    (s) => s.copyWith(showDeletedMessages: value),
                  );
            },
          ),
          SwitchListTile(
            title: const Text('Compact Mode'),
            subtitle: const Text('Reduce spacing between messages'),
            value: settings.compactMode,
            onChanged: (value) {
              ref.read(settingsProvider.notifier).updateSettings(
                    (s) => s.copyWith(compactMode: value),
                  );
            },
          ),
          _SectionHeader(title: 'Emotes'),
          ListTile(
            title: const Text('Emote Size'),
            subtitle: Text(_formatEmoteSize(settings.emoteSize)),
            onTap: () => _showEmoteSizeDialog(context, ref, settings),
          ),
          SwitchListTile(
            title: const Text('Animate Emotes'),
            subtitle: const Text('Play animated emotes'),
            value: settings.animateEmotes,
            onChanged: (value) {
              ref.read(settingsProvider.notifier).updateSettings(
                    (s) => s.copyWith(animateEmotes: value),
                  );
            },
          ),
          _SectionHeader(title: 'Performance'),
          ListTile(
            title: const Text('Message History Limit'),
            subtitle: Text('${settings.messageHistoryLimit} messages'),
            onTap: () => _showMessageLimitDialog(context, ref, settings),
          ),
          _SectionHeader(title: 'Notifications'),
          SwitchListTile(
            title: const Text('Enable Notifications'),
            subtitle: const Text('Show desktop notifications for mentions'),
            value: settings.enableNotifications,
            onChanged: (value) {
              ref.read(settingsProvider.notifier).updateSettings(
                    (s) => s.copyWith(enableNotifications: value),
                  );
            },
          ),
          const _SectionHeader(title: 'Chat Logging'),
          SwitchListTile(
            title: const Text('Enable Chat Logging'),
            subtitle: const Text('Save chat messages to files'),
            value: settings.enableChatLogging,
            onChanged: (value) {
              ref.read(settingsProvider.notifier).updateSettings(
                    (s) => s.copyWith(enableChatLogging: value),
                  );
            },
          ),
          ListTile(
            title: const Text('Log Directory'),
            subtitle: Text(settings.chatLogPath ?? 'Not set'),
            enabled: settings.enableChatLogging,
            trailing: settings.chatLogPath != null
                ? IconButton(
                    icon: const Icon(Icons.clear),
                    onPressed: settings.enableChatLogging
                        ? () {
                            ref.read(settingsProvider.notifier).updateSettings(
                                  (s) => s.copyWith(chatLogPath: null),
                                );
                          }
                        : null,
                  )
                : null,
            onTap: settings.enableChatLogging
                ? () => _selectLogDirectory(context, ref)
                : null,
          ),
          SwitchListTile(
            title: const Text('Enable Raw Logging'),
            subtitle: const Text('Also log raw protocol data'),
            value: settings.enableRawLogging,
            onChanged: settings.enableChatLogging
                ? (value) {
                    ref.read(settingsProvider.notifier).updateSettings(
                          (s) => s.copyWith(enableRawLogging: value),
                        );
                  }
                : null,
          ),
        ],
      ),
    );
  }

  String _formatTimestampFormat(TimestampFormat format) {
    switch (format) {
      case TimestampFormat.time12h:
        return '12-hour (3:45 PM)';
      case TimestampFormat.time24h:
        return '24-hour (15:45)';
      case TimestampFormat.relative:
        return 'Relative (2m ago)';
      case TimestampFormat.none:
        return 'None';
    }
  }

  String _formatEmoteSize(EmoteSize size) {
    switch (size) {
      case EmoteSize.small:
        return 'Small (1x)';
      case EmoteSize.medium:
        return 'Medium (2x)';
      case EmoteSize.large:
        return 'Large (4x)';
    }
  }

  void _showTimestampFormatDialog(
    BuildContext context,
    WidgetRef ref,
    AppSettings settings,
  ) {
    showDialog(
      context: context,
      builder: (context) => SimpleDialog(
        title: const Text('Timestamp Format'),
        children: TimestampFormat.values.map((format) {
          return RadioListTile<TimestampFormat>(
            title: Text(_formatTimestampFormat(format)),
            value: format,
            groupValue: settings.timestampFormat,
            onChanged: (value) {
              ref.read(settingsProvider.notifier).updateSettings(
                    (s) => s.copyWith(timestampFormat: value),
                  );
              Navigator.of(context).pop();
            },
          );
        }).toList(),
      ),
    );
  }

  void _showEmoteSizeDialog(
    BuildContext context,
    WidgetRef ref,
    AppSettings settings,
  ) {
    showDialog(
      context: context,
      builder: (context) => SimpleDialog(
        title: const Text('Emote Size'),
        children: EmoteSize.values.map((size) {
          return RadioListTile<EmoteSize>(
            title: Text(_formatEmoteSize(size)),
            value: size,
            groupValue: settings.emoteSize,
            onChanged: (value) {
              ref.read(settingsProvider.notifier).updateSettings(
                    (s) => s.copyWith(emoteSize: value),
                  );
              Navigator.of(context).pop();
            },
          );
        }).toList(),
      ),
    );
  }

  void _showMessageLimitDialog(
    BuildContext context,
    WidgetRef ref,
    AppSettings settings,
  ) {
    final options = [100, 250, 500, 1000, 2000];

    showDialog(
      context: context,
      builder: (context) => SimpleDialog(
        title: const Text('Message History Limit'),
        children: options.map((limit) {
          return RadioListTile<int>(
            title: Text('$limit messages'),
            value: limit,
            groupValue: settings.messageHistoryLimit,
            onChanged: (value) {
              ref.read(settingsProvider.notifier).updateSettings(
                    (s) => s.copyWith(messageHistoryLimit: value),
                  );
              Navigator.of(context).pop();
            },
          );
        }).toList(),
      ),
    );
  }

  Future<void> _selectLogDirectory(BuildContext context, WidgetRef ref) async {
    final result = await FilePicker.platform.getDirectoryPath(
      dialogTitle: 'Select Chat Log Directory',
    );

    if (result != null) {
      ref.read(settingsProvider.notifier).updateSettings(
            (s) => s.copyWith(chatLogPath: result),
          );
    }
  }
}

class _SectionHeader extends StatelessWidget {
  final String title;

  const _SectionHeader({required this.title});

  @override
  Widget build(BuildContext context) {
    return Padding(
      padding: const EdgeInsets.fromLTRB(16, 24, 16, 8),
      child: Text(
        title,
        style: Theme.of(context).textTheme.titleSmall?.copyWith(
              color: Theme.of(context).colorScheme.primary,
            ),
      ),
    );
  }
}

class _AccountsSection extends ConsumerWidget {
  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final theme = Theme.of(context);

    return Column(
      children: [
        // List all accounts from all platforms
        ...PlatformType.values.expand((platform) {
          final accountsAsync = ref.watch(accountsByPlatformProvider(platform));
          return accountsAsync.when(
            data: (accounts) => accounts.map((account) => _AccountTile(
                  account: account,
                  platform: platform,
                )),
            loading: () => <Widget>[],
            error: (_, __) => <Widget>[],
          );
        }),
        // Add Account button
        ListTile(
          leading: Icon(
            Icons.add_circle_outline,
            color: theme.colorScheme.primary,
          ),
          title: Text(
            'Add Account',
            style: TextStyle(color: theme.colorScheme.primary),
          ),
          onTap: () => Navigator.of(context).pushNamed('/add-account'),
        ),
      ],
    );
  }
}

class _AccountTile extends ConsumerWidget {
  final Account account;
  final PlatformType platform;

  const _AccountTile({
    required this.account,
    required this.platform,
  });

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final theme = Theme.of(context);
    final (platformColor, platformIcon) = _getPlatformStyle(platform);
    final accountColor = account.color != null ? Color(account.color!) : null;

    return ListTile(
      leading: Stack(
        children: [
          CircleAvatar(
            backgroundImage: account.profileImageUrl != null
                ? NetworkImage(account.profileImageUrl!)
                : null,
            child: account.profileImageUrl == null
                ? const Icon(Icons.person)
                : null,
          ),
          Positioned(
            right: 0,
            bottom: 0,
            child: Container(
              width: 16,
              height: 16,
              decoration: BoxDecoration(
                color: platformColor,
                shape: BoxShape.circle,
                border: Border.all(
                  color: theme.scaffoldBackgroundColor,
                  width: 2,
                ),
              ),
              child: Center(child: platformIcon),
            ),
          ),
        ],
      ),
      title: Text(account.displayName),
      subtitle: Text(
        '${platform.displayName} • @${account.username}',
        style: TextStyle(color: theme.colorScheme.outline),
      ),
      trailing: Row(
        mainAxisSize: MainAxisSize.min,
        children: [
          // Color picker button
          GestureDetector(
            onTap: () => _showColorPicker(context, ref),
            onLongPress: accountColor != null ? () => _clearColor(context, ref) : null,
            child: Tooltip(
              message: accountColor != null ? 'Tap to change, long press to clear' : 'Set account color',
              child: Container(
                width: 32,
                height: 32,
                decoration: BoxDecoration(
                  color: accountColor ?? theme.colorScheme.surfaceContainerHighest,
                  shape: BoxShape.circle,
                  border: Border.all(
                    color: theme.colorScheme.outline,
                    width: 1,
                  ),
                ),
                child: accountColor == null
                    ? Icon(Icons.palette, size: 16, color: theme.colorScheme.outline)
                    : null,
              ),
            ),
          ),
          const SizedBox(width: 12),
          // Default account marker
          GestureDetector(
            onTap: account.isActive
                ? null
                : () {
                    ref
                        .read(accountManagerProvider.notifier)
                        .setActiveAccount(platform, account.id);
                  },
            child: Tooltip(
              message: account.isActive ? 'Default account' : 'Set as default',
              child: Container(
                width: 32,
                height: 32,
                decoration: BoxDecoration(
                  color: account.isActive
                      ? theme.colorScheme.primary
                      : theme.colorScheme.surfaceContainerHighest,
                  shape: BoxShape.circle,
                  border: Border.all(
                    color: account.isActive
                        ? theme.colorScheme.primary
                        : theme.colorScheme.outline.withValues(alpha: 0.5),
                    width: 1,
                  ),
                ),
                child: Icon(
                  Icons.check,
                  size: 18,
                  color: account.isActive
                      ? theme.colorScheme.onPrimary
                      : theme.colorScheme.outline.withValues(alpha: 0.5),
                ),
              ),
            ),
          ),
        ],
      ),
    );
  }

  void _showColorPicker(BuildContext context, WidgetRef ref) async {
    final currentColor = account.color != null ? Color(account.color!) : Colors.blue;

    final Color? selectedColor = await showColorPickerDialog(
      context,
      currentColor,
      title: Text('Select Color', style: Theme.of(context).textTheme.titleLarge),
      wheelDiameter: 220,
      wheelWidth: 20,
      wheelHasBorder: true,
      enableOpacity: false,
      showColorCode: false,
      showColorName: false,
      showRecentColors: false,
      pickersEnabled: const <ColorPickerType, bool>{
        ColorPickerType.both: false,
        ColorPickerType.primary: false,
        ColorPickerType.accent: false,
        ColorPickerType.bw: false,
        ColorPickerType.custom: false,
        ColorPickerType.wheel: true,
      },
      actionButtons: const ColorPickerActionButtons(
        okButton: false,
        closeButton: false,
        dialogActionButtons: true,
        dialogActionOrder: ColorPickerActionButtonOrder.okIsRight,
      ),
      constraints: const BoxConstraints(minHeight: 300, minWidth: 300, maxWidth: 320),
    );

    if (selectedColor != null) {
      ref
          .read(accountManagerProvider.notifier)
          .updateAccountColor(account.id, selectedColor.value);
    }
  }

  void _clearColor(BuildContext context, WidgetRef ref) {
    ref
        .read(accountManagerProvider.notifier)
        .updateAccountColor(account.id, null);
  }

  (Color, Widget) _getPlatformStyle(PlatformType platform) {
    switch (platform) {
      case PlatformType.twitch:
        return (
          const Color(0xFF9146FF),
          const Icon(Icons.sports_esports, color: Colors.white, size: 8),
        );
      case PlatformType.kick:
        return (
          const Color(0xFF53FC18),
          const Text('K',
              style: TextStyle(
                  color: Colors.black,
                  fontSize: 8,
                  fontWeight: FontWeight.bold)),
        );
      case PlatformType.youtube:
        return (
          const Color(0xFFFF0000),
          const Icon(Icons.play_circle_filled, color: Colors.white, size: 8),
        );
    }
  }
}
