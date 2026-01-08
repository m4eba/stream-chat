import 'dart:io';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:intl/intl.dart';
import 'package:path/path.dart' as path;
import 'package:stream_chat_core/stream_chat_core.dart';

import '../providers/settings_providers.dart';

final chatLogServiceProvider = Provider<ChatLogService>((ref) {
  final settings = ref.watch(settingsProvider);
  return ChatLogService(
    enabled: settings.enableChatLogging,
    basePath: settings.chatLogPath,
    rawLoggingEnabled: settings.enableRawLogging,
  );
});

class ChatLogService {
  final bool enabled;
  final String? basePath;
  final bool rawLoggingEnabled;

  final _dateFormat = DateFormat('yyyy-MM-dd');
  final _timeFormat = DateFormat('HH:mm:ss');

  /// Cache of recently logged message IDs to prevent duplicates
  /// Used when multiple accounts are connected to the same channel
  static final Set<String> _recentMessageIds = {};
  static DateTime _lastCacheCleanup = DateTime.now();

  ChatLogService({
    required this.enabled,
    this.basePath,
    this.rawLoggingEnabled = false,
  });

  /// Log a chat message to file
  /// Format: platform/channel/channel-year-month-day.txt
  /// Automatically deduplicates messages when multiple accounts are connected
  Future<void> logMessage(ChatMessage message) async {
    if (!enabled || basePath == null) return;

    try {
      final platform = message.platform.id;
      final channel = message.channelId;
      final date = _dateFormat.format(message.timestamp);
      final time = _timeFormat.format(message.timestamp);

      // Check for duplicate message (from multiple accounts in same channel)
      if (_recentMessageIds.contains(message.id)) {
        return; // Already logged, skip
      }

      // Build path: basePath/platform/channel/channel-date.txt
      final dirPath = path.join(basePath!, platform, channel);
      final filePath = path.join(dirPath, '$channel-$date.txt');

      // Ensure directory exists
      final dir = Directory(dirPath);
      if (!await dir.exists()) {
        await dir.create(recursive: true);
      }

      // Format message line
      final line = _formatMessageLine(message, time);

      // Append to file
      final file = File(filePath);
      await file.writeAsString('$line\n', mode: FileMode.append);

      // Mark message as logged
      _recentMessageIds.add(message.id);
      _cleanupIfNeeded();
    } catch (e) {
      print('ChatLogService: error logging message: $e');
    }
  }

  /// Clear cache if more than 30 seconds since last cleanup
  void _cleanupIfNeeded() {
    final now = DateTime.now();
    if (now.difference(_lastCacheCleanup).inSeconds > 30) {
      _recentMessageIds.clear();
      _lastCacheCleanup = now;
    }
  }

  /// Log raw message data
  Future<void> logRawMessage(
    PlatformType platform,
    String channel,
    String rawData,
  ) async {
    if (!enabled || !rawLoggingEnabled || basePath == null) return;

    try {
      final date = _dateFormat.format(DateTime.now());
      final time = _timeFormat.format(DateTime.now());

      // Build path: basePath/platform/channel/raw/channel-date.raw.txt
      final dirPath = path.join(basePath!, platform.id, channel, 'raw');
      final filePath = path.join(dirPath, '$channel-$date.raw.txt');

      // Ensure directory exists
      final dir = Directory(dirPath);
      if (!await dir.exists()) {
        await dir.create(recursive: true);
      }

      // Append to file
      final file = File(filePath);
      await file.writeAsString('[$time] $rawData\n', mode: FileMode.append);
    } catch (e) {
      print('ChatLogService: error logging raw message: $e');
    }
  }

  /// Log a system notice (ban, timeout, sub, etc.)
  Future<void> logNotice(
    PlatformType platform,
    String channel,
    String notice,
  ) async {
    if (!enabled || basePath == null) return;

    try {
      final date = _dateFormat.format(DateTime.now());
      final time = _timeFormat.format(DateTime.now());

      final dirPath = path.join(basePath!, platform.id, channel);
      final filePath = path.join(dirPath, '$channel-$date.txt');

      final dir = Directory(dirPath);
      if (!await dir.exists()) {
        await dir.create(recursive: true);
      }

      final file = File(filePath);
      await file.writeAsString('[$time] *** $notice ***\n', mode: FileMode.append);
    } catch (e) {
      print('ChatLogService: error logging notice: $e');
    }
  }

  /// Read log file for a specific user on a specific day
  Future<List<String>> readUserLog(
    PlatformType platform,
    String channel,
    String username,
    DateTime date,
  ) async {
    if (basePath == null) return [];

    try {
      final dateStr = _dateFormat.format(date);
      final filePath = path.join(basePath!, platform.id, channel, '$channel-$dateStr.txt');
      final file = File(filePath);

      if (!await file.exists()) return [];

      final lines = await file.readAsLines();
      // Filter lines for this user
      return lines.where((line) {
        // Match format: [HH:mm:ss] username: message
        final match = RegExp(r'^\[\d{2}:\d{2}:\d{2}\] (.+?): ').firstMatch(line);
        if (match != null) {
          return match.group(1)?.toLowerCase() == username.toLowerCase();
        }
        return false;
      }).toList();
    } catch (e) {
      print('ChatLogService: error reading user log: $e');
      return [];
    }
  }

  /// Read entire log file for a channel on a specific day
  Future<List<String>> readChannelLog(
    PlatformType platform,
    String channel,
    DateTime date,
  ) async {
    if (basePath == null) return [];

    try {
      final dateStr = _dateFormat.format(date);
      final filePath = path.join(basePath!, platform.id, channel, '$channel-$dateStr.txt');
      final file = File(filePath);

      if (!await file.exists()) return [];

      return await file.readAsLines();
    } catch (e) {
      print('ChatLogService: error reading channel log: $e');
      return [];
    }
  }

  String _formatMessageLine(ChatMessage message, String time) {
    final username = message.user.displayName;
    final content = message.displayContent;

    switch (message.type) {
      case MessageType.action:
        return '[$time] * $username $content';
      case MessageType.subscription:
        return '[$time] *** $username subscribed! $content ***';
      case MessageType.raid:
        return '[$time] *** $username raided with ${message.metadata?['viewers'] ?? '?'} viewers ***';
      case MessageType.announcement:
        return '[$time] *** ANNOUNCEMENT: $username: $content ***';
      case MessageType.system:
        return '[$time] *** $content ***';
      default:
        return '[$time] $username: $content';
    }
  }
}
