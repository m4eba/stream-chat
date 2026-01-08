import 'dart:convert';

import 'package:rhttp_plus/rhttp_plus.dart';
import 'package:stream_chat_core/stream_chat_core.dart';

class KickApi {
  static const String _baseUrl = 'https://kick.com/api/v2';

  RhttpCompatibleClient? _client;

  Future<RhttpCompatibleClient> _getClient() async {
    if (_client == null) {
      await Rhttp.init();
      _client = await RhttpCompatibleClient.create(
        settings: const ClientSettings(
          emulator: Emulation.chrome136,
        ),
      );
    }
    return _client!;
  }

  Future<KickChannelInfo?> getChannel(String channelSlug) async {
    try {
      final client = await _getClient();
      final response = await client.get(Uri.parse('$_baseUrl/channels/$channelSlug'));

      if (response.statusCode == 404) {
        return null;
      }

      final data = jsonDecode(response.body) as Map<String, dynamic>;

      return KickChannelInfo(
        id: data['id'] as int,
        slug: data['slug'] as String,
        chatroomId: data['chatroom']?['id'] as int? ?? data['id'] as int,
        user: KickUserInfo(
          id: data['user']?['id'] as int? ?? 0,
          username: data['user']?['username'] as String? ?? channelSlug,
          profilePic: data['user']?['profile_pic'] as String?,
        ),
        isLive: data['livestream'] != null,
        viewerCount: data['livestream']?['viewer_count'] as int?,
        streamTitle: data['livestream']?['session_title'] as String?,
        categoryName: data['livestream']?['categories']?[0]?['name'] as String?,
      );
    } catch (e) {
      print('KickApi.getChannel error: $e');
      return null;
    }
  }

  Future<List<KickChannelInfo>> searchChannels(String query) async {
    final client = await _getClient();
    final response = await client.get(
      Uri.parse('$_baseUrl/search').replace(queryParameters: {'query': query}),
    );

    final data = jsonDecode(response.body) as Map<String, dynamic>;
    final channels = data['channels'] as List? ?? [];

    return channels.map((c) {
      final channel = c as Map<String, dynamic>;
      return KickChannelInfo(
        id: channel['id'] as int,
        slug: channel['slug'] as String,
        chatroomId: channel['id'] as int,
        user: KickUserInfo(
          id: channel['user_id'] as int? ?? 0,
          username: channel['slug'] as String,
          profilePic: channel['profile_pic'] as String?,
        ),
        isLive: channel['is_live'] as bool? ?? false,
        viewerCount: channel['viewer_count'] as int?,
      );
    }).toList();
  }

  void dispose() {
    _client?.close();
    _client = null;
  }

  Channel toChannel(KickChannelInfo info) {
    return Channel(
      id: info.id.toString(),
      name: info.slug,
      displayName: info.user.username,
      platform: PlatformType.kick,
      profileImageUrl: info.user.profilePic,
      isLive: info.isLive,
      viewerCount: info.viewerCount,
      gameName: info.categoryName,
      streamTitle: info.streamTitle,
    );
  }
}

class KickChannelInfo {
  final int id;
  final String slug;
  final int chatroomId;
  final KickUserInfo user;
  final bool isLive;
  final int? viewerCount;
  final String? streamTitle;
  final String? categoryName;

  const KickChannelInfo({
    required this.id,
    required this.slug,
    required this.chatroomId,
    required this.user,
    required this.isLive,
    this.viewerCount,
    this.streamTitle,
    this.categoryName,
  });
}

class KickUserInfo {
  final int id;
  final String username;
  final String? profilePic;

  const KickUserInfo({
    required this.id,
    required this.username,
    this.profilePic,
  });
}
