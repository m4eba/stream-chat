import 'dart:async';

import 'package:dio/dio.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:stream_chat_core/stream_chat_core.dart';

import 'chat_providers.dart';

/// Polling interval for live status checks
const _pollInterval = Duration(seconds: 60);

/// Proxy server URL for API calls
const _proxyUrl = 'http://localhost:8688';

final liveStatusServiceProvider = Provider<LiveStatusService>((ref) {
  final service = LiveStatusService(ref);
  ref.onDispose(() => service.dispose());
  return service;
});

class LiveStatusService {
  final Ref _ref;
  final Dio _dio = Dio();
  Timer? _pollTimer;
  bool _isPolling = false;

  LiveStatusService(this._ref) {
    // Start polling when service is created
    _startPolling();
  }

  void _startPolling() {
    _pollTimer?.cancel();
    _pollTimer = Timer.periodic(_pollInterval, (_) => _pollAllChannels());

    // Also poll immediately on start
    _pollAllChannels();
  }

  Future<void> _pollAllChannels() async {
    if (_isPolling) return;
    _isPolling = true;

    try {
      final tabs = _ref.read(chatTabsManagerProvider);
      if (tabs.isEmpty) return;

      // Group channels by platform
      final twitchChannels = tabs
          .where((tab) => tab.platform == PlatformType.twitch)
          .map((tab) => tab.channel)
          .toList();

      if (twitchChannels.isNotEmpty) {
        await _pollTwitchChannels(twitchChannels);
      }

      // TODO: Add Kick and YouTube polling when implemented
    } catch (e) {
      print('LiveStatusService: error polling channels: $e');
    } finally {
      _isPolling = false;
    }
  }

  Future<void> _pollTwitchChannels(List<Channel> channels) async {
    try {
      // Get channel logins for the query
      final logins = channels.map((c) => c.name).toList();

      final response = await _dio.get(
        '$_proxyUrl/twitch/streams',
        queryParameters: {'logins': logins.join(',')},
      );

      final data = response.data as Map<String, dynamic>;
      final streams = data['streams'] as Map<String, dynamic>? ?? {};

      // Update each channel's live status
      for (final channel in channels) {
        final streamData = streams[channel.name.toLowerCase()];

        Channel updatedChannel;
        if (streamData != null) {
          updatedChannel = channel.copyWith(
            isLive: true,
            viewerCount: streamData['viewer_count'] as int?,
            gameName: streamData['game_name'] as String?,
            streamTitle: streamData['title'] as String?,
          );
        } else {
          updatedChannel = channel.copyWith(
            isLive: false,
            viewerCount: null,
            gameName: null,
            streamTitle: null,
          );
        }

        _ref.read(chatTabsManagerProvider.notifier).updateChannelInfo(updatedChannel);
      }
    } catch (e) {
      print('LiveStatusService: error polling Twitch channels: $e');
    }
  }

  /// Force an immediate poll of all channels
  Future<void> refresh() async {
    await _pollAllChannels();
  }

  /// Check live status for a single channel immediately (used when a new channel is added)
  Future<void> checkChannelStatus(Channel channel) async {
    try {
      switch (channel.platform) {
        case PlatformType.twitch:
          await _pollTwitchChannels([channel]);
        case PlatformType.kick:
        case PlatformType.youtube:
          // TODO: Implement for other platforms
          break;
      }
    } catch (e) {
      print('LiveStatusService: error checking channel status: $e');
    }
  }

  void dispose() {
    _pollTimer?.cancel();
  }
}
