import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:stream_chat_core/stream_chat_core.dart';

import '../../providers/chat_providers.dart';
import '../dialogs/emote_picker.dart';

class ChatInput extends ConsumerStatefulWidget {
  final ChatTab tab;
  final Future<void> Function(String message) onSendMessage;

  const ChatInput({
    super.key,
    required this.tab,
    required this.onSendMessage,
  });

  @override
  ConsumerState<ChatInput> createState() => _ChatInputState();
}

class _ChatInputState extends ConsumerState<ChatInput> {
  final TextEditingController _controller = TextEditingController();
  final FocusNode _focusNode = FocusNode();
  bool _isSending = false;

  @override
  void dispose() {
    _controller.dispose();
    _focusNode.dispose();
    super.dispose();
  }

  int get _maxLength {
    switch (widget.tab.platform) {
      case PlatformType.twitch:
        return 500;
      case PlatformType.kick:
        return 500;
      case PlatformType.youtube:
        return 200;
    }
  }

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    final canSend = widget.tab.canSendMessages;

    return Container(
      decoration: BoxDecoration(
        color: theme.colorScheme.surface,
        border: Border(
          top: BorderSide(
            color: theme.dividerColor,
            width: 1,
          ),
        ),
      ),
      padding: const EdgeInsets.all(8),
      child: Column(
        mainAxisSize: MainAxisSize.min,
        children: [
          if (!canSend) ...[
            _AnonymousBanner(platform: widget.tab.platform),
            const SizedBox(height: 8),
          ],
          Row(
            children: [
              IconButton(
                icon: const Icon(Icons.emoji_emotions_outlined),
                onPressed: canSend ? _showEmotePicker : null,
                tooltip: 'Emotes',
              ),
              Expanded(
                child: TextField(
                  controller: _controller,
                  focusNode: _focusNode,
                  enabled: canSend,
                  maxLength: _maxLength,
                  maxLines: 3,
                  minLines: 1,
                  decoration: InputDecoration(
                    hintText: canSend
                        ? 'Send a message'
                        : 'Log in to send messages',
                    border: OutlineInputBorder(
                      borderRadius: BorderRadius.circular(8),
                      borderSide: BorderSide.none,
                    ),
                    filled: true,
                    fillColor: theme.colorScheme.surface,
                    contentPadding: const EdgeInsets.symmetric(
                      horizontal: 12,
                      vertical: 8,
                    ),
                    counterText: '',
                    suffixIcon: _controller.text.isNotEmpty
                        ? Text(
                            '${_controller.text.length}/$_maxLength',
                            style: theme.textTheme.bodySmall?.copyWith(
                              color: theme.colorScheme.outline,
                            ),
                          )
                        : null,
                  ),
                  onChanged: (_) => setState(() {}),
                  onSubmitted: canSend ? (_) => _sendMessage() : null,
                  inputFormatters: [
                    LengthLimitingTextInputFormatter(_maxLength),
                  ],
                ),
              ),
              const SizedBox(width: 8),
              IconButton.filled(
                icon: _isSending
                    ? const SizedBox(
                        width: 20,
                        height: 20,
                        child: CircularProgressIndicator(strokeWidth: 2),
                      )
                    : const Icon(Icons.send),
                onPressed: canSend && !_isSending && _controller.text.trim().isNotEmpty
                    ? _sendMessage
                    : null,
                tooltip: 'Send',
              ),
            ],
          ),
        ],
      ),
    );
  }

  Future<void> _sendMessage() async {
    final message = _controller.text.trim();
    if (message.isEmpty) return;

    setState(() => _isSending = true);

    try {
      await widget.onSendMessage(message);
      _controller.clear();
      _focusNode.requestFocus();
    } catch (e) {
      if (mounted) {
        ScaffoldMessenger.of(context).showSnackBar(
          SnackBar(
            content: Text('Failed to send message: $e'),
            backgroundColor: Theme.of(context).colorScheme.error,
          ),
        );
      }
    } finally {
      if (mounted) {
        setState(() => _isSending = false);
      }
    }
  }

  void _showEmotePicker() {
    showModalBottomSheet(
      context: context,
      isScrollControlled: true,
      builder: (context) => DraggableScrollableSheet(
        initialChildSize: 0.5,
        minChildSize: 0.3,
        maxChildSize: 0.8,
        expand: false,
        builder: (context, scrollController) => EmotePicker(
          channelId: widget.tab.channel.id,
          platform: widget.tab.platform,
          scrollController: scrollController,
          onEmoteSelected: (emote) {
            final currentText = _controller.text;
            final selection = _controller.selection;
            final newText = currentText.isEmpty
                ? emote.code
                : '${currentText.substring(0, selection.start)} ${emote.code} ${currentText.substring(selection.end)}';
            _controller.text = newText;
            _controller.selection = TextSelection.collapsed(
              offset: selection.start + emote.code.length + 2,
            );
            Navigator.of(context).pop();
            _focusNode.requestFocus();
          },
        ),
      ),
    );
  }
}

class _AnonymousBanner extends StatelessWidget {
  final PlatformType platform;

  const _AnonymousBanner({required this.platform});

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);

    return Container(
      padding: const EdgeInsets.symmetric(horizontal: 12, vertical: 8),
      decoration: BoxDecoration(
        color: theme.colorScheme.primaryContainer.withValues(alpha: 0.3),
        borderRadius: BorderRadius.circular(8),
      ),
      child: Row(
        children: [
          Icon(
            Icons.info_outline,
            size: 16,
            color: theme.colorScheme.primary,
          ),
          const SizedBox(width: 8),
          Expanded(
            child: Text(
              'You are viewing as anonymous',
              style: theme.textTheme.bodySmall?.copyWith(
                color: theme.colorScheme.onSurface,
              ),
              overflow: TextOverflow.ellipsis,
              maxLines: 1,
            ),
          ),
          TextButton.icon(
            onPressed: () {
              Navigator.of(context).pushNamed('/login/${platform.id}');
            },
            icon: const Icon(Icons.login, size: 16),
            label: const Text('Log in'),
            style: TextButton.styleFrom(
              padding: const EdgeInsets.symmetric(horizontal: 8),
              minimumSize: Size.zero,
              tapTargetSize: MaterialTapTargetSize.shrinkWrap,
            ),
          ),
        ],
      ),
    );
  }
}

