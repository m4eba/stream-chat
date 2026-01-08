import 'dart:convert';
import 'dart:io';
import 'dart:ui';

import 'package:desktop_multi_window/desktop_multi_window.dart';
import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';
import 'package:stream_chat_core/stream_chat_core.dart';

class WindowArgs {
  final String? channelId;
  final String? channelName;
  final String? displayName;
  final String? platform;
  final int? windowId;
  final String? accountId;
  final bool isDetached;
  final String? profileImageUrl;

  const WindowArgs({
    this.channelId,
    this.channelName,
    this.displayName,
    this.platform,
    this.windowId,
    this.accountId,
    this.isDetached = false,
    this.profileImageUrl,
  });

  Map<String, dynamic> toJson() => {
        'channelId': channelId,
        'channelName': channelName,
        'displayName': displayName,
        'platform': platform,
        'windowId': windowId,
        'accountId': accountId,
        'isDetached': isDetached,
        'profileImageUrl': profileImageUrl,
      };

  factory WindowArgs.fromJson(Map<String, dynamic> json) => WindowArgs(
        channelId: json['channelId'] as String?,
        channelName: json['channelName'] as String?,
        displayName: json['displayName'] as String?,
        platform: json['platform'] as String?,
        windowId: json['windowId'] as int?,
        accountId: json['accountId'] as String?,
        isDetached: json['isDetached'] as bool? ?? false,
        profileImageUrl: json['profileImageUrl'] as String?,
      );
}

class WindowService {
  static bool get isDesktop =>
      !kIsWeb && (Platform.isWindows || Platform.isLinux || Platform.isMacOS);

  static Future<WindowController?> openChatWindow({
    required Channel channel,
    String? accountId,
  }) async {
    if (!isDesktop) return null;

    final args = WindowArgs(
      channelId: channel.id,
      channelName: channel.name,
      displayName: channel.displayName,
      platform: channel.platform.id,
      accountId: accountId,
      isDetached: true,
      profileImageUrl: channel.profileImageUrl,
    );

    final window = await DesktopMultiWindow.createWindow(jsonEncode(args.toJson()));

    window
      ..setFrame(const Offset(100, 100) & const Size(500, 700))
      ..setTitle('${channel.displayName} - Stream Chat')
      ..show();

    return window;
  }

  /// Detach a tab from the main window to a new window
  static Future<WindowController?> detachTab({
    required Channel channel,
    required String? accountId,
  }) async {
    return openChatWindow(channel: channel, accountId: accountId);
  }

  static Future<void> closeWindow(int windowId) async {
    if (!isDesktop) return;

    final controller = WindowController.fromWindowId(windowId);
    await controller.close();
  }

  static WindowArgs? parseWindowArgs(List<String> args) {
    if (args.isEmpty) return null;

    try {
      final jsonStr = args.first;
      final json = jsonDecode(jsonStr) as Map<String, dynamic>;
      return WindowArgs.fromJson(json);
    } catch (e) {
      return null;
    }
  }

  static Future<void> sendMessage(int windowId, String message) async {
    if (!isDesktop) return;

    await DesktopMultiWindow.invokeMethod(windowId, 'message', message);
  }

  static void setMethodHandler(Future<dynamic> Function(MethodCall call, int fromWindowId) handler) {
    if (!isDesktop) return;

    DesktopMultiWindow.setMethodHandler(handler);
  }
}
