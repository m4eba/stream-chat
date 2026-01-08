import 'package:flutter/material.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:stream_chat_core/stream_chat_core.dart';
import 'package:stream_chat_database/stream_chat_database.dart' as db;

import '../../providers/auth_providers.dart';

/// Result from the join channel dialog
class JoinChannelResult {
  final Channel channel;
  final db.Account? account; // null means anonymous

  const JoinChannelResult({
    required this.channel,
    this.account,
  });
}

class JoinChannelDialog extends ConsumerStatefulWidget {
  final ValueChanged<JoinChannelResult> onJoin;

  const JoinChannelDialog({super.key, required this.onJoin});

  @override
  ConsumerState<JoinChannelDialog> createState() => _JoinChannelDialogState();
}

class _JoinChannelDialogState extends ConsumerState<JoinChannelDialog> {
  final TextEditingController _controller = TextEditingController();
  final FocusNode _focusNode = FocusNode();
  PlatformType _selectedPlatform = PlatformType.twitch;
  db.Account? _selectedAccount; // null means anonymous
  bool _isLoading = false;
  String? _error;
  bool _accountInitialized = false;

  @override
  void dispose() {
    _controller.dispose();
    _focusNode.dispose();
    super.dispose();
  }

  void _initDefaultAccount(List<db.Account> accounts) {
    if (_accountInitialized) return;
    _accountInitialized = true;

    // Set default account (first active one, or first in list)
    final activeAccount = accounts.where((a) => a.isActive).firstOrNull;
    _selectedAccount = activeAccount ?? accounts.firstOrNull;
  }

  void _onPlatformChanged(PlatformType platform) {
    setState(() {
      _selectedPlatform = platform;
      _error = null;
      _accountInitialized = false; // Reset to pick new default for this platform
    });
    _focusNode.requestFocus();
  }

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    final accountsAsync = ref.watch(accountsByPlatformProvider(_selectedPlatform));

    return AlertDialog(
      title: const Text('Join Channel'),
      content: SizedBox(
        width: 400,
        child: Column(
          mainAxisSize: MainAxisSize.min,
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            SegmentedButton<PlatformType>(
              segments: PlatformType.values.map((platform) {
                return ButtonSegment<PlatformType>(
                  value: platform,
                  label: Text(platform.displayName),
                  icon: _getPlatformIcon(platform),
                );
              }).toList(),
              selected: {_selectedPlatform},
              onSelectionChanged: (selection) {
                _onPlatformChanged(selection.first);
              },
            ),
            const SizedBox(height: 16),
            TextField(
              controller: _controller,
              focusNode: _focusNode,
              decoration: InputDecoration(
                labelText: 'Channel name',
                hintText: _getHintText(),
                prefixIcon: const Icon(Icons.tag),
                border: const OutlineInputBorder(),
                errorText: _error,
              ),
              onChanged: (_) => setState(() => _error = null),
              onSubmitted: (_) => _joinChannel(),
              autofocus: true,
            ),
            const SizedBox(height: 16),
            // Account selector
            accountsAsync.when(
              data: (accounts) {
                _initDefaultAccount(accounts);
                return _buildAccountSelector(theme, accounts);
              },
              loading: () => const SizedBox(
                height: 56,
                child: Center(child: CircularProgressIndicator()),
              ),
              error: (_, __) => _buildAccountSelector(theme, []),
            ),
            const SizedBox(height: 8),
            Text(
              _getHelperText(),
              style: theme.textTheme.bodySmall?.copyWith(
                color: theme.colorScheme.outline,
              ),
            ),
          ],
        ),
      ),
      actions: [
        TextButton(
          onPressed: () => Navigator.of(context).pop(),
          child: const Text('Cancel'),
        ),
        FilledButton(
          onPressed: _isLoading ? null : _joinChannel,
          child: _isLoading
              ? const SizedBox(
                  width: 20,
                  height: 20,
                  child: CircularProgressIndicator(strokeWidth: 2),
                )
              : const Text('Join'),
        ),
      ],
    );
  }

  Widget _getPlatformIcon(PlatformType platform) {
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

    return Icon(icon, color: color, size: 18);
  }

  String _getHintText() {
    switch (_selectedPlatform) {
      case PlatformType.twitch:
        return 'e.g., xqc, pokimane';
      case PlatformType.kick:
        return 'e.g., xqc, adin';
      case PlatformType.youtube:
        return 'e.g., @channelhandle or channel ID';
    }
  }

  String _getHelperText() {
    switch (_selectedPlatform) {
      case PlatformType.twitch:
        return 'Enter the Twitch username of the channel';
      case PlatformType.kick:
        return 'Enter the Kick username of the channel';
      case PlatformType.youtube:
        return 'Enter the YouTube channel handle or video/stream ID';
    }
  }

  Widget _buildAccountSelector(ThemeData theme, List<db.Account> accounts) {
    // Sort accounts: active first, then by display name
    final sortedAccounts = List<db.Account>.from(accounts)
      ..sort((a, b) {
        if (a.isActive != b.isActive) {
          return a.isActive ? -1 : 1;
        }
        return a.displayName.compareTo(b.displayName);
      });

    return DropdownButtonFormField<db.Account?>(
      value: _selectedAccount,
      decoration: InputDecoration(
        labelText: 'Account',
        prefixIcon: const Icon(Icons.person),
        border: const OutlineInputBorder(),
      ),
      items: [
        // Account options
        ...sortedAccounts.map((account) {
          final accountColor = account.color != null ? Color(account.color!) : null;
          return DropdownMenuItem<db.Account?>(
            value: account,
            child: Row(
              children: [
                // Account color indicator
                Container(
                  width: 12,
                  height: 12,
                  margin: const EdgeInsets.only(right: 8),
                  decoration: BoxDecoration(
                    color: accountColor ?? theme.colorScheme.surfaceContainerHighest,
                    shape: BoxShape.circle,
                    border: Border.all(
                      color: theme.colorScheme.outline.withValues(alpha: 0.5),
                      width: 1,
                    ),
                  ),
                ),
                Text(account.displayName),
                if (account.isActive) ...[
                  const SizedBox(width: 8),
                  Text(
                    '(default)',
                    style: theme.textTheme.bodySmall?.copyWith(
                      color: theme.colorScheme.outline,
                    ),
                  ),
                ],
              ],
            ),
          );
        }),
        // Anonymous option
        DropdownMenuItem<db.Account?>(
          value: null,
          child: Row(
            children: [
              Container(
                width: 12,
                height: 12,
                margin: const EdgeInsets.only(right: 8),
                decoration: BoxDecoration(
                  color: theme.colorScheme.surfaceContainerHighest,
                  shape: BoxShape.circle,
                  border: Border.all(
                    color: theme.colorScheme.outline.withValues(alpha: 0.5),
                    width: 1,
                  ),
                ),
                child: Icon(
                  Icons.visibility_off,
                  size: 8,
                  color: theme.colorScheme.outline,
                ),
              ),
              const Text('Anonymous'),
              const SizedBox(width: 8),
              Text(
                '(read-only)',
                style: theme.textTheme.bodySmall?.copyWith(
                  color: theme.colorScheme.outline,
                ),
              ),
            ],
          ),
        ),
      ],
      onChanged: (account) {
        setState(() {
          _selectedAccount = account;
        });
      },
    );
  }

  Future<void> _joinChannel() async {
    final channelName = _controller.text.trim().toLowerCase();

    if (channelName.isEmpty) {
      setState(() => _error = 'Please enter a channel name');
      return;
    }

    setState(() {
      _isLoading = true;
      _error = null;
    });

    try {
      // TODO: Validate channel exists via API
      // For now, create a mock channel

      final channel = Channel(
        id: channelName,
        name: channelName,
        displayName: channelName,
        platform: _selectedPlatform,
      );

      widget.onJoin(JoinChannelResult(
        channel: channel,
        account: _selectedAccount,
      ));
    } catch (e) {
      setState(() {
        _error = 'Failed to join channel: $e';
      });
    } finally {
      if (mounted) {
        setState(() => _isLoading = false);
      }
    }
  }
}
