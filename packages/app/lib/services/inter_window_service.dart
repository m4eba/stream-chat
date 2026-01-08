import 'dart:async';
import 'dart:convert';

import 'package:desktop_multi_window/desktop_multi_window.dart';
import 'package:flutter/services.dart';

/// Messages that can be sent between windows
sealed class WindowMessage {
  Map<String, dynamic> toJson();

  static WindowMessage? fromJson(Map<String, dynamic> json) {
    final type = json['type'] as String?;
    switch (type) {
      case 'tabClosed':
        return TabClosedMessage.fromJson(json);
      case 'tabMoved':
        return TabMovedMessage.fromJson(json);
      case 'refreshTabs':
        return RefreshTabsMessage.fromJson(json);
      default:
        return null;
    }
  }
}

/// Message to notify that a tab was closed in a window
class TabClosedMessage extends WindowMessage {
  final String tabId;
  final String channelId;
  final String platform;

  TabClosedMessage({
    required this.tabId,
    required this.channelId,
    required this.platform,
  });

  @override
  Map<String, dynamic> toJson() => {
        'type': 'tabClosed',
        'tabId': tabId,
        'channelId': channelId,
        'platform': platform,
      };

  factory TabClosedMessage.fromJson(Map<String, dynamic> json) {
    return TabClosedMessage(
      tabId: json['tabId'] as String,
      channelId: json['channelId'] as String,
      platform: json['platform'] as String,
    );
  }
}

/// Message to notify that a tab was moved to another window
class TabMovedMessage extends WindowMessage {
  final String tabId;
  final String channelId;
  final String platform;
  final int sourceWindowId;
  final int targetWindowId;
  final String? accountId;

  TabMovedMessage({
    required this.tabId,
    required this.channelId,
    required this.platform,
    required this.sourceWindowId,
    required this.targetWindowId,
    this.accountId,
  });

  @override
  Map<String, dynamic> toJson() => {
        'type': 'tabMoved',
        'tabId': tabId,
        'channelId': channelId,
        'platform': platform,
        'sourceWindowId': sourceWindowId,
        'targetWindowId': targetWindowId,
        'accountId': accountId,
      };

  factory TabMovedMessage.fromJson(Map<String, dynamic> json) {
    return TabMovedMessage(
      tabId: json['tabId'] as String,
      channelId: json['channelId'] as String,
      platform: json['platform'] as String,
      sourceWindowId: json['sourceWindowId'] as int,
      targetWindowId: json['targetWindowId'] as int,
      accountId: json['accountId'] as String?,
    );
  }
}

/// Message to request a window to refresh its tabs from the database
class RefreshTabsMessage extends WindowMessage {
  RefreshTabsMessage();

  @override
  Map<String, dynamic> toJson() => {
        'type': 'refreshTabs',
      };

  factory RefreshTabsMessage.fromJson(Map<String, dynamic> json) {
    return RefreshTabsMessage();
  }
}

/// Service for inter-window communication
class InterWindowService {
  static final InterWindowService _instance = InterWindowService._internal();
  factory InterWindowService() => _instance;
  InterWindowService._internal();

  final _messageController = StreamController<WindowMessage>.broadcast();

  /// Stream of incoming messages from other windows
  Stream<WindowMessage> get messages => _messageController.stream;

  /// Initialize the method handler for receiving messages
  void initialize() {
    DesktopMultiWindow.setMethodHandler(_handleMethod);
  }

  Future<dynamic> _handleMethod(MethodCall call, int fromWindowId) async {
    if (call.method == 'windowMessage') {
      try {
        final json = jsonDecode(call.arguments as String) as Map<String, dynamic>;
        final message = WindowMessage.fromJson(json);
        if (message != null) {
          _messageController.add(message);
        }
      } catch (e) {
        print('Failed to parse window message: $e');
      }
    }
    return null;
  }

  /// Send a message to a specific window
  Future<void> sendMessage(int windowId, WindowMessage message) async {
    try {
      await DesktopMultiWindow.invokeMethod(
        windowId,
        'windowMessage',
        jsonEncode(message.toJson()),
      );
    } catch (e) {
      print('Failed to send message to window $windowId: $e');
    }
  }

  /// Broadcast a message to all windows
  Future<void> broadcastMessage(WindowMessage message) async {
    try {
      final windowIds = await DesktopMultiWindow.getAllSubWindowIds();
      for (final windowId in windowIds) {
        await sendMessage(windowId, message);
      }
      // Also send to main window (id 0)
      await sendMessage(0, message);
    } catch (e) {
      print('Failed to broadcast message: $e');
    }
  }

  void dispose() {
    _messageController.close();
  }
}
