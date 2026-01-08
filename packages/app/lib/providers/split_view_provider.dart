import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:stream_chat_core/stream_chat_core.dart';

/// Represents what type of content a split pane shows
sealed class SplitPaneContent {
  const SplitPaneContent();
}

/// Shows a chat tab
class ChatTabContent extends SplitPaneContent {
  final String tabId;

  const ChatTabContent({required this.tabId});

  @override
  bool operator ==(Object other) =>
      identical(this, other) ||
      other is ChatTabContent &&
          runtimeType == other.runtimeType &&
          tabId == other.tabId;

  @override
  int get hashCode => tabId.hashCode;
}

/// Shows a user's chat log
class UserLogContent extends SplitPaneContent {
  final String username;
  final String? userId;
  final String channelId;
  final PlatformType platform;

  const UserLogContent({
    required this.username,
    this.userId,
    required this.channelId,
    required this.platform,
  });

  @override
  bool operator ==(Object other) =>
      identical(this, other) ||
      other is UserLogContent &&
          runtimeType == other.runtimeType &&
          username == other.username &&
          channelId == other.channelId &&
          platform == other.platform;

  @override
  int get hashCode => Object.hash(username, channelId, platform);
}

/// A single pane in the split view
class SplitPane {
  final String id;
  final SplitPaneContent content;
  final double flex;

  const SplitPane({
    required this.id,
    required this.content,
    this.flex = 1.0,
  });

  SplitPane copyWith({
    String? id,
    SplitPaneContent? content,
    double? flex,
  }) {
    return SplitPane(
      id: id ?? this.id,
      content: content ?? this.content,
      flex: flex ?? this.flex,
    );
  }
}

/// Split orientation
enum SplitOrientation {
  horizontal,
  vertical,
}

/// State for the split view
class SplitViewState {
  final List<SplitPane> panes;
  final SplitOrientation orientation;
  final bool enabled;

  const SplitViewState({
    this.panes = const [],
    this.orientation = SplitOrientation.horizontal,
    this.enabled = false,
  });

  SplitViewState copyWith({
    List<SplitPane>? panes,
    SplitOrientation? orientation,
    bool? enabled,
  }) {
    return SplitViewState(
      panes: panes ?? this.panes,
      orientation: orientation ?? this.orientation,
      enabled: enabled ?? this.enabled,
    );
  }

  bool get isSplit => enabled && panes.length > 1;
}

/// Provider for split view state
final splitViewProvider =
    StateNotifierProvider<SplitViewNotifier, SplitViewState>((ref) {
  return SplitViewNotifier();
});

class SplitViewNotifier extends StateNotifier<SplitViewState> {
  SplitViewNotifier() : super(const SplitViewState());

  String _generatePaneId() {
    return 'pane-${DateTime.now().millisecondsSinceEpoch}';
  }

  /// Enable split view with the given tab as the first pane
  void enableSplit(String tabId) {
    if (state.enabled) return;

    state = state.copyWith(
      enabled: true,
      panes: [
        SplitPane(
          id: _generatePaneId(),
          content: ChatTabContent(tabId: tabId),
        ),
      ],
    );
  }

  /// Disable split view
  void disableSplit() {
    state = state.copyWith(
      enabled: false,
      panes: [],
    );
  }

  /// Toggle split view
  void toggleSplit(String currentTabId) {
    if (state.enabled) {
      disableSplit();
    } else {
      enableSplit(currentTabId);
    }
  }

  /// Add a new pane with chat tab content
  void addChatPane(String tabId) {
    if (!state.enabled) {
      enableSplit(tabId);
      return;
    }

    // Check if this tab is already shown
    final existingPane = state.panes.any((p) =>
        p.content is ChatTabContent &&
        (p.content as ChatTabContent).tabId == tabId);
    if (existingPane) return;

    state = state.copyWith(
      panes: [
        ...state.panes,
        SplitPane(
          id: _generatePaneId(),
          content: ChatTabContent(tabId: tabId),
        ),
      ],
    );
  }

  /// Add a new pane with user log content
  void addUserLogPane({
    required String username,
    String? userId,
    required String channelId,
    required PlatformType platform,
  }) {
    if (!state.enabled) {
      // Can't add user log without enabling split first
      return;
    }

    state = state.copyWith(
      panes: [
        ...state.panes,
        SplitPane(
          id: _generatePaneId(),
          content: UserLogContent(
            username: username,
            userId: userId,
            channelId: channelId,
            platform: platform,
          ),
        ),
      ],
    );
  }

  /// Remove a pane by id
  void removePane(String paneId) {
    final newPanes = state.panes.where((p) => p.id != paneId).toList();

    if (newPanes.isEmpty) {
      disableSplit();
    } else {
      state = state.copyWith(panes: newPanes);
    }
  }

  /// Update the content of a pane
  void updatePaneContent(String paneId, SplitPaneContent content) {
    state = state.copyWith(
      panes: state.panes.map((p) {
        if (p.id == paneId) {
          return p.copyWith(content: content);
        }
        return p;
      }).toList(),
    );
  }

  /// Update pane flex (size ratio)
  void updatePaneFlex(String paneId, double flex) {
    state = state.copyWith(
      panes: state.panes.map((p) {
        if (p.id == paneId) {
          return p.copyWith(flex: flex.clamp(0.2, 5.0));
        }
        return p;
      }).toList(),
    );
  }

  /// Toggle split orientation
  void toggleOrientation() {
    state = state.copyWith(
      orientation: state.orientation == SplitOrientation.horizontal
          ? SplitOrientation.vertical
          : SplitOrientation.horizontal,
    );
  }

  /// Set split orientation
  void setOrientation(SplitOrientation orientation) {
    state = state.copyWith(orientation: orientation);
  }

  /// Update tab id in panes when a tab is closed
  void handleTabClosed(String closedTabId, String? replacementTabId) {
    state = state.copyWith(
      panes: state.panes.map((p) {
        if (p.content is ChatTabContent &&
            (p.content as ChatTabContent).tabId == closedTabId) {
          if (replacementTabId != null) {
            return p.copyWith(content: ChatTabContent(tabId: replacementTabId));
          }
          // Will be removed below
          return p;
        }
        return p;
      }).where((p) {
        // Remove panes that had the closed tab and no replacement
        if (p.content is ChatTabContent &&
            (p.content as ChatTabContent).tabId == closedTabId) {
          return false;
        }
        return true;
      }).toList(),
    );

    // Disable split if only one or no panes left
    if (state.panes.length <= 1) {
      disableSplit();
    }
  }
}
