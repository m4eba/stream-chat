import 'package:dio/dio.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:stream_chat_core/stream_chat_core.dart';

class TwitchUserInfo {
  final String id;
  final String login;
  final String displayName;
  final String? profileImageUrl;
  final DateTime createdAt;
  final String? description;
  final String? broadcasterType;

  const TwitchUserInfo({
    required this.id,
    required this.login,
    required this.displayName,
    this.profileImageUrl,
    required this.createdAt,
    this.description,
    this.broadcasterType,
  });

  factory TwitchUserInfo.fromJson(Map<String, dynamic> json) {
    return TwitchUserInfo(
      id: json['id'] as String,
      login: json['login'] as String,
      displayName: json['display_name'] as String,
      profileImageUrl: json['profile_image_url'] as String?,
      createdAt: DateTime.parse(json['created_at'] as String),
      description: json['description'] as String?,
      broadcasterType: json['broadcaster_type'] as String?,
    );
  }

  String get accountAge {
    final now = DateTime.now();
    final difference = now.difference(createdAt);

    if (difference.inDays >= 365) {
      final years = difference.inDays ~/ 365;
      final remainingDays = difference.inDays % 365;
      final months = remainingDays ~/ 30;
      if (months > 0) {
        return '$years year${years > 1 ? 's' : ''}, $months month${months > 1 ? 's' : ''}';
      }
      return '$years year${years > 1 ? 's' : ''}';
    } else if (difference.inDays >= 30) {
      final months = difference.inDays ~/ 30;
      return '$months month${months > 1 ? 's' : ''}';
    } else if (difference.inDays > 0) {
      return '${difference.inDays} day${difference.inDays > 1 ? 's' : ''}';
    } else {
      return 'Today';
    }
  }
}

class UserInfoService {
  static const String _proxyBaseUrl = 'http://localhost:8688';
  final Dio _dio = Dio();

  Future<TwitchUserInfo?> getTwitchUserById(String userId) async {
    try {
      final response = await _dio.get('$_proxyBaseUrl/twitch/users/id/$userId');

      if (response.statusCode == 200) {
        return TwitchUserInfo.fromJson(response.data as Map<String, dynamic>);
      } else if (response.statusCode == 404) {
        return null;
      } else {
        throw Exception('Failed to fetch user info: ${response.statusCode}');
      }
    } on DioException catch (e) {
      if (e.response?.statusCode == 404) {
        return null;
      }
      throw Exception('Failed to fetch user info: $e');
    }
  }
}

final userInfoServiceProvider = Provider<UserInfoService>((ref) {
  return UserInfoService();
});

/// Provider for fetching user info by ID and platform
final userInfoProvider = FutureProvider.family<TwitchUserInfo?, ({String userId, PlatformType platform})>(
  (ref, params) async {
    final service = ref.read(userInfoServiceProvider);

    switch (params.platform) {
      case PlatformType.twitch:
        return service.getTwitchUserById(params.userId);
      case PlatformType.kick:
      case PlatformType.youtube:
        // Not implemented for other platforms yet
        return null;
    }
  },
);
