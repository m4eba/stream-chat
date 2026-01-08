import 'package:flutter/material.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:intl/intl.dart';
import 'package:stream_chat_core/stream_chat_core.dart';
import 'package:url_launcher/url_launcher.dart';

import '../../providers/chat_providers.dart';
import '../../providers/settings_providers.dart';
import '../../providers/user_info_provider.dart';
import '../../services/chat_log_service.dart';
import 'chat_message_widget.dart';

class UserLogView extends ConsumerStatefulWidget {
  final String username;
  final String? userId;
  final String channelId;
  final PlatformType platform;

  const UserLogView({
    super.key,
    required this.username,
    this.userId,
    required this.channelId,
    required this.platform,
  });

  @override
  ConsumerState<UserLogView> createState() => _UserLogViewState();
}

class _UserLogViewState extends ConsumerState<UserLogView> {
  final ScrollController _scrollController = ScrollController();
  List<String> _loggedMessages = [];
  bool _isLoading = true;
  String? _error;

  @override
  void initState() {
    super.initState();
    _loadUserLog();
  }

  @override
  void didUpdateWidget(UserLogView oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (oldWidget.username != widget.username ||
        oldWidget.channelId != widget.channelId ||
        oldWidget.platform != widget.platform) {
      _loadUserLog();
    }
  }

  @override
  void dispose() {
    _scrollController.dispose();
    super.dispose();
  }

  Future<void> _loadUserLog() async {
    setState(() {
      _isLoading = true;
      _error = null;
    });

    try {
      final logService = ref.read(chatLogServiceProvider);
      final messages = await logService.readUserLog(
        widget.platform,
        widget.channelId,
        widget.username,
        DateTime.now(),
      );

      if (mounted) {
        setState(() {
          _loggedMessages = messages;
          _isLoading = false;
        });
      }
    } catch (e) {
      if (mounted) {
        setState(() {
          _error = e.toString();
          _isLoading = false;
        });
      }
    }
  }

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    final settings = ref.watch(settingsProvider);
    final tabs = ref.watch(chatTabsManagerProvider);

    // Find the tab for this channel to get live messages
    final tab = tabs.where((t) =>
        t.channel.id == widget.channelId && t.platform == widget.platform).firstOrNull;

    // Filter messages from this user in the current session
    final sessionMessages = tab?.messages
            .where((m) =>
                m.user.username.toLowerCase() == widget.username.toLowerCase() ||
                m.user.id == widget.userId)
            .toList() ??
        [];

    return Column(
      children: [
        // Header with user info
        Container(
          padding: const EdgeInsets.all(12),
          decoration: BoxDecoration(
            color: theme.colorScheme.surfaceContainerHighest,
            border: Border(
              bottom: BorderSide(
                color: theme.colorScheme.outlineVariant,
              ),
            ),
          ),
          child: Row(
            children: [
              CircleAvatar(
                radius: 16,
                backgroundColor: theme.colorScheme.primary,
                child: Text(
                  widget.username[0].toUpperCase(),
                  style: TextStyle(
                    color: theme.colorScheme.onPrimary,
                    fontWeight: FontWeight.bold,
                  ),
                ),
              ),
              const SizedBox(width: 12),
              Expanded(
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    Text(
                      widget.username,
                      style: theme.textTheme.titleSmall?.copyWith(
                        fontWeight: FontWeight.bold,
                      ),
                    ),
                    Text(
                      'in ${tab?.channel.displayName ?? widget.channelId}',
                      style: theme.textTheme.bodySmall?.copyWith(
                        color: theme.colorScheme.onSurfaceVariant,
                      ),
                    ),
                  ],
                ),
              ),
              IconButton(
                icon: const Icon(Icons.person_search),
                onPressed: widget.userId != null
                    ? () => _showUserInspectDialog(context)
                    : null,
                tooltip: 'Inspect user',
              ),
              IconButton(
                icon: const Icon(Icons.refresh),
                onPressed: _loadUserLog,
                tooltip: 'Refresh log',
              ),
            ],
          ),
        ),

        // Tab bar for log sources
        DefaultTabController(
          length: 2,
          child: Expanded(
            child: Column(
              children: [
                TabBar(
                  tabs: [
                    Tab(
                      child: Row(
                        mainAxisSize: MainAxisSize.min,
                        children: [
                          const Icon(Icons.chat, size: 16),
                          const SizedBox(width: 8),
                          Text('Session (${sessionMessages.length})'),
                        ],
                      ),
                    ),
                    Tab(
                      child: Row(
                        mainAxisSize: MainAxisSize.min,
                        children: [
                          const Icon(Icons.history, size: 16),
                          const SizedBox(width: 8),
                          Text('Log (${_loggedMessages.length})'),
                        ],
                      ),
                    ),
                  ],
                ),
                Expanded(
                  child: TabBarView(
                    children: [
                      // Session messages tab
                      _buildSessionMessages(sessionMessages, settings, theme),
                      // Logged messages tab
                      _buildLoggedMessages(settings, theme),
                    ],
                  ),
                ),
              ],
            ),
          ),
        ),
      ],
    );
  }

  Widget _buildSessionMessages(
    List<ChatMessage> messages,
    AppSettings settings,
    ThemeData theme,
  ) {
    if (messages.isEmpty) {
      return Center(
        child: Column(
          mainAxisAlignment: MainAxisAlignment.center,
          children: [
            Icon(
              Icons.chat_bubble_outline,
              size: 48,
              color: theme.colorScheme.outline,
            ),
            const SizedBox(height: 16),
            Text(
              'No messages from ${widget.username} this session',
              style: theme.textTheme.bodyMedium?.copyWith(
                color: theme.colorScheme.outline,
              ),
            ),
          ],
        ),
      );
    }

    return ListView.builder(
      controller: _scrollController,
      padding: const EdgeInsets.all(8),
      itemCount: messages.length,
      itemBuilder: (context, index) {
        final message = messages[index];
        return ChatMessageWidget(
          message: message,
          channelId: widget.channelId,
          platform: widget.platform,
          showTimestamp: settings.showTimestamps,
          timestampFormat: settings.timestampFormat,
          showBadges: settings.showBadges,
          compactMode: settings.compactMode,
        );
      },
    );
  }

  Widget _buildLoggedMessages(AppSettings settings, ThemeData theme) {
    if (_isLoading) {
      return const Center(
        child: CircularProgressIndicator(),
      );
    }

    if (_error != null) {
      return Center(
        child: Column(
          mainAxisAlignment: MainAxisAlignment.center,
          children: [
            Icon(
              Icons.error_outline,
              size: 48,
              color: theme.colorScheme.error,
            ),
            const SizedBox(height: 16),
            Text(
              'Error loading log',
              style: theme.textTheme.bodyLarge?.copyWith(
                color: theme.colorScheme.error,
              ),
            ),
            const SizedBox(height: 8),
            Text(
              _error!,
              style: theme.textTheme.bodySmall?.copyWith(
                color: theme.colorScheme.outline,
              ),
              textAlign: TextAlign.center,
            ),
            const SizedBox(height: 16),
            TextButton(
              onPressed: _loadUserLog,
              child: const Text('Retry'),
            ),
          ],
        ),
      );
    }

    if (!settings.enableChatLogging) {
      return Center(
        child: Column(
          mainAxisAlignment: MainAxisAlignment.center,
          children: [
            Icon(
              Icons.history_toggle_off,
              size: 48,
              color: theme.colorScheme.outline,
            ),
            const SizedBox(height: 16),
            Text(
              'Chat logging is disabled',
              style: theme.textTheme.bodyLarge?.copyWith(
                color: theme.colorScheme.outline,
              ),
            ),
            const SizedBox(height: 8),
            Text(
              'Enable logging in settings to view message history',
              style: theme.textTheme.bodySmall?.copyWith(
                color: theme.colorScheme.outline,
              ),
            ),
          ],
        ),
      );
    }

    if (_loggedMessages.isEmpty) {
      return Center(
        child: Column(
          mainAxisAlignment: MainAxisAlignment.center,
          children: [
            Icon(
              Icons.history,
              size: 48,
              color: theme.colorScheme.outline,
            ),
            const SizedBox(height: 16),
            Text(
              'No logged messages from ${widget.username}',
              style: theme.textTheme.bodyMedium?.copyWith(
                color: theme.colorScheme.outline,
              ),
            ),
            const SizedBox(height: 8),
            Text(
              'Messages will appear here as they are logged',
              style: theme.textTheme.bodySmall?.copyWith(
                color: theme.colorScheme.outline,
              ),
            ),
          ],
        ),
      );
    }

    // Display raw logged messages (they're just strings from the log file)
    return ListView.builder(
      padding: const EdgeInsets.all(8),
      itemCount: _loggedMessages.length,
      itemBuilder: (context, index) {
        final line = _loggedMessages[index];
        return Padding(
          padding: const EdgeInsets.symmetric(vertical: 2),
          child: SelectableText(
            line,
            style: theme.textTheme.bodyMedium?.copyWith(
              fontFamily: 'monospace',
              fontSize: 12,
            ),
          ),
        );
      },
    );
  }

  void _showUserInspectDialog(BuildContext context) {
    if (widget.userId == null) return;

    showDialog(
      context: context,
      builder: (context) => _UserInspectDialog(
        userId: widget.userId!,
        username: widget.username,
        platform: widget.platform,
        channelId: widget.channelId,
      ),
    );
  }
}

class _UserInspectDialog extends ConsumerWidget {
  final String userId;
  final String username;
  final PlatformType platform;
  final String channelId;

  const _UserInspectDialog({
    required this.userId,
    required this.username,
    required this.platform,
    required this.channelId,
  });

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final theme = Theme.of(context);
    final userInfoAsync = ref.watch(userInfoProvider((userId: userId, platform: platform)));

    return AlertDialog(
      title: Row(
        children: [
          const Icon(Icons.person_search),
          const SizedBox(width: 8),
          Text('User Info: $username'),
        ],
      ),
      content: SizedBox(
        width: 400,
        child: userInfoAsync.when(
          loading: () => const SizedBox(
            height: 200,
            child: Center(child: CircularProgressIndicator()),
          ),
          error: (error, _) => SizedBox(
            height: 200,
            child: Center(
              child: Column(
                mainAxisAlignment: MainAxisAlignment.center,
                children: [
                  Icon(Icons.error_outline, size: 48, color: theme.colorScheme.error),
                  const SizedBox(height: 16),
                  Text(
                    'Failed to load user info',
                    style: theme.textTheme.bodyLarge,
                  ),
                  const SizedBox(height: 8),
                  Text(
                    error.toString(),
                    style: theme.textTheme.bodySmall?.copyWith(
                      color: theme.colorScheme.outline,
                    ),
                    textAlign: TextAlign.center,
                  ),
                ],
              ),
            ),
          ),
          data: (userInfo) {
            if (userInfo == null) {
              return SizedBox(
                height: 200,
                child: Center(
                  child: Column(
                    mainAxisAlignment: MainAxisAlignment.center,
                    children: [
                      Icon(Icons.person_off, size: 48, color: theme.colorScheme.outline),
                      const SizedBox(height: 16),
                      Text(
                        'User not found',
                        style: theme.textTheme.bodyLarge,
                      ),
                    ],
                  ),
                ),
              );
            }

            return Column(
              mainAxisSize: MainAxisSize.min,
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                // Profile section
                Row(
                  children: [
                    CircleAvatar(
                      radius: 32,
                      backgroundImage: userInfo.profileImageUrl != null
                          ? NetworkImage(userInfo.profileImageUrl!)
                          : null,
                      backgroundColor: theme.colorScheme.primary,
                      child: userInfo.profileImageUrl == null
                          ? Text(
                              userInfo.displayName[0].toUpperCase(),
                              style: TextStyle(
                                color: theme.colorScheme.onPrimary,
                                fontSize: 24,
                                fontWeight: FontWeight.bold,
                              ),
                            )
                          : null,
                    ),
                    const SizedBox(width: 16),
                    Expanded(
                      child: Column(
                        crossAxisAlignment: CrossAxisAlignment.start,
                        children: [
                          Text(
                            userInfo.displayName,
                            style: theme.textTheme.titleLarge?.copyWith(
                              fontWeight: FontWeight.bold,
                            ),
                          ),
                          Text(
                            '@${userInfo.login}',
                            style: theme.textTheme.bodyMedium?.copyWith(
                              color: theme.colorScheme.outline,
                            ),
                          ),
                          if (userInfo.broadcasterType != null &&
                              userInfo.broadcasterType!.isNotEmpty) ...[
                            const SizedBox(height: 4),
                            Container(
                              padding: const EdgeInsets.symmetric(
                                horizontal: 6,
                                vertical: 2,
                              ),
                              decoration: BoxDecoration(
                                color: theme.colorScheme.primaryContainer,
                                borderRadius: BorderRadius.circular(4),
                              ),
                              child: Text(
                                userInfo.broadcasterType!.toUpperCase(),
                                style: theme.textTheme.labelSmall?.copyWith(
                                  color: theme.colorScheme.onPrimaryContainer,
                                  fontWeight: FontWeight.bold,
                                ),
                              ),
                            ),
                          ],
                        ],
                      ),
                    ),
                  ],
                ),
                const SizedBox(height: 24),

                // Account creation
                _InfoRow(
                  icon: Icons.calendar_today,
                  label: 'Account Created',
                  value: DateFormat('MMMM d, yyyy').format(userInfo.createdAt),
                ),
                const SizedBox(height: 8),
                _InfoRow(
                  icon: Icons.schedule,
                  label: 'Account Age',
                  value: userInfo.accountAge,
                ),

                // Description
                if (userInfo.description != null &&
                    userInfo.description!.isNotEmpty) ...[
                  const SizedBox(height: 16),
                  Text(
                    'Bio',
                    style: theme.textTheme.labelSmall?.copyWith(
                      color: theme.colorScheme.outline,
                    ),
                  ),
                  const SizedBox(height: 4),
                  Text(
                    userInfo.description!,
                    style: theme.textTheme.bodyMedium,
                    maxLines: 4,
                    overflow: TextOverflow.ellipsis,
                  ),
                ],

                const SizedBox(height: 24),

                // Action buttons
                Wrap(
                  spacing: 8,
                  runSpacing: 8,
                  children: [
                    OutlinedButton.icon(
                      onPressed: () => _openInBrowser(userInfo.login),
                      icon: const Icon(Icons.open_in_new, size: 16),
                      label: const Text('Open Profile'),
                    ),
                    if (platform == PlatformType.twitch)
                      OutlinedButton.icon(
                        onPressed: () {
                          Navigator.of(context).pop();
                          _showTimeoutDialog(context, ref);
                        },
                        icon: Icon(
                          Icons.timer,
                          size: 16,
                          color: theme.colorScheme.error,
                        ),
                        label: Text(
                          'Timeout',
                          style: TextStyle(color: theme.colorScheme.error),
                        ),
                        style: OutlinedButton.styleFrom(
                          side: BorderSide(color: theme.colorScheme.error),
                        ),
                      ),
                  ],
                ),
              ],
            );
          },
        ),
      ),
      actions: [
        TextButton(
          onPressed: () => Navigator.of(context).pop(),
          child: const Text('Close'),
        ),
      ],
    );
  }

  Future<void> _openInBrowser(String login) async {
    final url = switch (platform) {
      PlatformType.twitch => 'https://www.twitch.tv/$login',
      PlatformType.kick => 'https://kick.com/$login',
      PlatformType.youtube => 'https://www.youtube.com/@$login',
    };

    final uri = Uri.parse(url);
    if (await canLaunchUrl(uri)) {
      await launchUrl(uri, mode: LaunchMode.externalApplication);
    }
  }

  void _showTimeoutDialog(BuildContext context, WidgetRef ref) {
    showDialog(
      context: context,
      builder: (context) => AlertDialog(
        title: Text('Timeout $username'),
        content: Column(
          mainAxisSize: MainAxisSize.min,
          children: [
            const Text('Select timeout duration:'),
            const SizedBox(height: 16),
            Wrap(
              spacing: 8,
              runSpacing: 8,
              children: [
                _TimeoutButton(duration: 1, label: '1s'),
                _TimeoutButton(duration: 60, label: '1m'),
                _TimeoutButton(duration: 600, label: '10m'),
                _TimeoutButton(duration: 3600, label: '1h'),
                _TimeoutButton(duration: 86400, label: '1d'),
              ],
            ),
          ],
        ),
        actions: [
          TextButton(
            onPressed: () => Navigator.of(context).pop(),
            child: const Text('Cancel'),
          ),
        ],
      ),
    );
  }
}

class _InfoRow extends StatelessWidget {
  final IconData icon;
  final String label;
  final String value;

  const _InfoRow({
    required this.icon,
    required this.label,
    required this.value,
  });

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);

    return Row(
      children: [
        Icon(icon, size: 16, color: theme.colorScheme.outline),
        const SizedBox(width: 8),
        Text(
          '$label: ',
          style: theme.textTheme.bodySmall?.copyWith(
            color: theme.colorScheme.outline,
          ),
        ),
        Expanded(
          child: Text(
            value,
            style: theme.textTheme.bodyMedium?.copyWith(
              fontWeight: FontWeight.w500,
            ),
          ),
        ),
      ],
    );
  }
}

class _TimeoutButton extends StatelessWidget {
  final int duration;
  final String label;

  const _TimeoutButton({
    required this.duration,
    required this.label,
  });

  @override
  Widget build(BuildContext context) {
    return OutlinedButton(
      onPressed: () {
        // TODO: Implement timeout action via chat provider
        Navigator.of(context).pop();
        ScaffoldMessenger.of(context).showSnackBar(
          SnackBar(
            content: Text('Timeout for $label would be sent (not implemented)'),
          ),
        );
      },
      child: Text(label),
    );
  }
}
