import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shared_preferences/shared_preferences.dart';

final sharedPreferencesProvider = FutureProvider<SharedPreferences>((ref) async {
  return await SharedPreferences.getInstance();
});

enum TimestampFormat { time12h, time24h, relative, none }

enum EmoteSize { small, medium, large }

class AppSettings {
  final bool showTimestamps;
  final TimestampFormat timestampFormat;
  final bool showBadges;
  final bool showDeletedMessages;
  final EmoteSize emoteSize;
  final bool animateEmotes;
  final int messageHistoryLimit;
  final bool enableNotifications;
  final bool compactMode;
  // Logging settings
  final bool enableChatLogging;
  final String? chatLogPath;
  final bool enableRawLogging;
  // Tab settings
  final bool multiRowTabs;
  final int maxTabRows;

  const AppSettings({
    this.showTimestamps = true,
    this.timestampFormat = TimestampFormat.time24h,
    this.showBadges = true,
    this.showDeletedMessages = false,
    this.emoteSize = EmoteSize.medium,
    this.animateEmotes = true,
    this.messageHistoryLimit = 500,
    this.enableNotifications = true,
    this.compactMode = false,
    this.enableChatLogging = false,
    this.chatLogPath,
    this.enableRawLogging = false,
    this.multiRowTabs = true,
    this.maxTabRows = 3,
  });

  AppSettings copyWith({
    bool? showTimestamps,
    TimestampFormat? timestampFormat,
    bool? showBadges,
    bool? showDeletedMessages,
    EmoteSize? emoteSize,
    bool? animateEmotes,
    int? messageHistoryLimit,
    bool? enableNotifications,
    bool? compactMode,
    bool? enableChatLogging,
    String? chatLogPath,
    bool? enableRawLogging,
    bool? multiRowTabs,
    int? maxTabRows,
  }) {
    return AppSettings(
      showTimestamps: showTimestamps ?? this.showTimestamps,
      timestampFormat: timestampFormat ?? this.timestampFormat,
      showBadges: showBadges ?? this.showBadges,
      showDeletedMessages: showDeletedMessages ?? this.showDeletedMessages,
      emoteSize: emoteSize ?? this.emoteSize,
      animateEmotes: animateEmotes ?? this.animateEmotes,
      messageHistoryLimit: messageHistoryLimit ?? this.messageHistoryLimit,
      enableNotifications: enableNotifications ?? this.enableNotifications,
      compactMode: compactMode ?? this.compactMode,
      enableChatLogging: enableChatLogging ?? this.enableChatLogging,
      chatLogPath: chatLogPath ?? this.chatLogPath,
      enableRawLogging: enableRawLogging ?? this.enableRawLogging,
      multiRowTabs: multiRowTabs ?? this.multiRowTabs,
      maxTabRows: maxTabRows ?? this.maxTabRows,
    );
  }
}

final settingsProvider = StateNotifierProvider<SettingsNotifier, AppSettings>((ref) {
  return SettingsNotifier(ref);
});

class SettingsNotifier extends StateNotifier<AppSettings> {
  final Ref _ref;

  static const _keyShowTimestamps = 'show_timestamps';
  static const _keyTimestampFormat = 'timestamp_format';
  static const _keyShowBadges = 'show_badges';
  static const _keyShowDeletedMessages = 'show_deleted_messages';
  static const _keyEmoteSize = 'emote_size';
  static const _keyAnimateEmotes = 'animate_emotes';
  static const _keyMessageHistoryLimit = 'message_history_limit';
  static const _keyEnableNotifications = 'enable_notifications';
  static const _keyCompactMode = 'compact_mode';
  static const _keyEnableChatLogging = 'enable_chat_logging';
  static const _keyChatLogPath = 'chat_log_path';
  static const _keyEnableRawLogging = 'enable_raw_logging';
  static const _keyMultiRowTabs = 'multi_row_tabs';
  static const _keyMaxTabRows = 'max_tab_rows';

  SettingsNotifier(this._ref) : super(const AppSettings()) {
    _loadSettings();
  }

  Future<void> _loadSettings() async {
    final prefsAsync = await _ref.read(sharedPreferencesProvider.future);

    state = AppSettings(
      showTimestamps: prefsAsync.getBool(_keyShowTimestamps) ?? true,
      timestampFormat: TimestampFormat.values[prefsAsync.getInt(_keyTimestampFormat) ?? 1],
      showBadges: prefsAsync.getBool(_keyShowBadges) ?? true,
      showDeletedMessages: prefsAsync.getBool(_keyShowDeletedMessages) ?? false,
      emoteSize: EmoteSize.values[prefsAsync.getInt(_keyEmoteSize) ?? 1],
      animateEmotes: prefsAsync.getBool(_keyAnimateEmotes) ?? true,
      messageHistoryLimit: prefsAsync.getInt(_keyMessageHistoryLimit) ?? 500,
      enableNotifications: prefsAsync.getBool(_keyEnableNotifications) ?? true,
      compactMode: prefsAsync.getBool(_keyCompactMode) ?? false,
      enableChatLogging: prefsAsync.getBool(_keyEnableChatLogging) ?? false,
      chatLogPath: prefsAsync.getString(_keyChatLogPath),
      enableRawLogging: prefsAsync.getBool(_keyEnableRawLogging) ?? false,
      multiRowTabs: prefsAsync.getBool(_keyMultiRowTabs) ?? true,
      maxTabRows: prefsAsync.getInt(_keyMaxTabRows) ?? 3,
    );
  }

  Future<void> updateSettings(AppSettings Function(AppSettings) update) async {
    final newSettings = update(state);
    state = newSettings;

    final prefs = await _ref.read(sharedPreferencesProvider.future);
    await prefs.setBool(_keyShowTimestamps, newSettings.showTimestamps);
    await prefs.setInt(_keyTimestampFormat, newSettings.timestampFormat.index);
    await prefs.setBool(_keyShowBadges, newSettings.showBadges);
    await prefs.setBool(_keyShowDeletedMessages, newSettings.showDeletedMessages);
    await prefs.setInt(_keyEmoteSize, newSettings.emoteSize.index);
    await prefs.setBool(_keyAnimateEmotes, newSettings.animateEmotes);
    await prefs.setInt(_keyMessageHistoryLimit, newSettings.messageHistoryLimit);
    await prefs.setBool(_keyEnableNotifications, newSettings.enableNotifications);
    await prefs.setBool(_keyCompactMode, newSettings.compactMode);
    await prefs.setBool(_keyEnableChatLogging, newSettings.enableChatLogging);
    if (newSettings.chatLogPath != null) {
      await prefs.setString(_keyChatLogPath, newSettings.chatLogPath!);
    } else {
      await prefs.remove(_keyChatLogPath);
    }
    await prefs.setBool(_keyEnableRawLogging, newSettings.enableRawLogging);
    await prefs.setBool(_keyMultiRowTabs, newSettings.multiRowTabs);
    await prefs.setInt(_keyMaxTabRows, newSettings.maxTabRows);
  }
}
