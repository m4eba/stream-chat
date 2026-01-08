import 'dart:async';

import 'package:dio/dio.dart';
import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:stream_chat_core/stream_chat_core.dart';
import 'package:url_launcher/url_launcher.dart';

import '../../providers/auth_providers.dart';

class LoginScreen extends ConsumerStatefulWidget {
  final String platform;

  const LoginScreen({super.key, required this.platform});

  @override
  ConsumerState<LoginScreen> createState() => _LoginScreenState();
}

class _LoginScreenState extends ConsumerState<LoginScreen> {
  static const _proxyUrl = 'http://localhost:8688';
  final _dio = Dio();

  bool _isLoading = false;
  String? _error;
  Timer? _pollTimer;
  String? _pendingState;

  PlatformType get _platform => PlatformType.fromId(widget.platform);

  @override
  void dispose() {
    _pollTimer?.cancel();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);

    return Scaffold(
      appBar: AppBar(
        title: Text('Login to ${_platform.displayName}'),
      ),
      body: Center(
        child: ConstrainedBox(
          constraints: const BoxConstraints(maxWidth: 400),
          child: Padding(
            padding: const EdgeInsets.all(24),
            child: Column(
              mainAxisAlignment: MainAxisAlignment.center,
              crossAxisAlignment: CrossAxisAlignment.stretch,
              children: [
                _PlatformLogo(platform: _platform),
                const SizedBox(height: 32),
                Text(
                  'Connect your ${_platform.displayName} account',
                  style: theme.textTheme.headlineSmall,
                  textAlign: TextAlign.center,
                ),
                const SizedBox(height: 16),
                Text(
                  _getPermissionsText(),
                  style: theme.textTheme.bodyMedium?.copyWith(
                    color: theme.colorScheme.outline,
                  ),
                  textAlign: TextAlign.center,
                ),
                const SizedBox(height: 32),
                if (_error != null) ...[
                  Container(
                    padding: const EdgeInsets.all(12),
                    decoration: BoxDecoration(
                      color: theme.colorScheme.errorContainer,
                      borderRadius: BorderRadius.circular(8),
                    ),
                    child: Text(
                      _error!,
                      style: TextStyle(color: theme.colorScheme.onErrorContainer),
                    ),
                  ),
                  const SizedBox(height: 16),
                ],
                FilledButton.icon(
                  onPressed: _isLoading ? null : _startOAuth,
                  icon: _isLoading
                      ? const SizedBox(
                          width: 20,
                          height: 20,
                          child: CircularProgressIndicator(strokeWidth: 2),
                        )
                      : const Icon(Icons.login),
                  label: Text(_isLoading ? 'Connecting...' : 'Connect Account'),
                ),
                const SizedBox(height: 12),
                FilledButton.icon(
                  onPressed: _isLoading ? null : _copyAuthLink,
                  icon: const Icon(Icons.copy),
                  label: const Text('Copy Authentication URL'),
                ),
              ],
            ),
          ),
        ),
      ),
    );
  }

  String _getPermissionsText() {
    switch (_platform) {
      case PlatformType.twitch:
        return 'Stream Chat will request permission to read and send chat messages on your behalf.';
      case PlatformType.kick:
        return 'Stream Chat will request permission to access your Kick account for chat.';
      case PlatformType.youtube:
        return 'Stream Chat will request permission to read and post live chat messages.';
    }
  }

  Future<void> _copyAuthLink() async {
    setState(() {
      _error = null;
    });

    try {
      final authUrl = await _getAuthUrl();
      if (authUrl != null) {
        await Clipboard.setData(ClipboardData(text: authUrl));
        if (mounted) {
          ScaffoldMessenger.of(context).showSnackBar(
            const SnackBar(
              content: Text('Auth link copied to clipboard'),
              duration: Duration(seconds: 2),
            ),
          );
        }
      }
    } catch (e) {
      setState(() {
        _error = e.toString();
      });
    }
  }

  Future<String?> _getAuthUrl() async {
    switch (_platform) {
      case PlatformType.twitch:
        final response = await _dio.get('$_proxyUrl/twitch/auth/url');
        final data = response.data as Map<String, dynamic>;
        final authUrl = data['url'] as String;
        final state = data['state'] as String;
        _pendingState = state;
        // Start polling for completion
        _pollTimer?.cancel();
        _pollTimer = Timer.periodic(const Duration(seconds: 2), (_) => _checkOAuthStatus());
        return authUrl;
      case PlatformType.kick:
      case PlatformType.youtube:
        throw UnimplementedError(
          'OAuth for ${_platform.displayName} not yet implemented',
        );
    }
  }

  Future<void> _startOAuth() async {
    setState(() {
      _isLoading = true;
      _error = null;
    });

    try {
      switch (_platform) {
        case PlatformType.twitch:
          await _startTwitchOAuth();
        case PlatformType.kick:
        case PlatformType.youtube:
          throw UnimplementedError(
            'OAuth for ${_platform.displayName} not yet implemented',
          );
      }
    } catch (e) {
      setState(() {
        _error = e.toString();
        _isLoading = false;
      });
    }
  }

  Future<void> _startTwitchOAuth() async {
    // Get authorization URL from proxy
    final response = await _dio.get('$_proxyUrl/twitch/auth/url');
    final data = response.data as Map<String, dynamic>;
    final authUrl = data['url'] as String;
    final state = data['state'] as String;

    _pendingState = state;

    // Open browser
    final uri = Uri.parse(authUrl);
    if (!await launchUrl(uri, mode: LaunchMode.externalApplication)) {
      throw Exception('Could not open browser');
    }

    // Start polling for completion
    _pollTimer?.cancel();
    _pollTimer = Timer.periodic(const Duration(seconds: 2), (_) => _checkOAuthStatus());
  }

  Future<void> _checkOAuthStatus() async {
    if (_pendingState == null) return;

    try {
      final response = await _dio.get('$_proxyUrl/twitch/auth/status/$_pendingState');
      final data = response.data as Map<String, dynamic>;

      if (data['status'] == 'complete') {
        _pollTimer?.cancel();
        _pollTimer = null;

        final authData = data['data'] as Map<String, dynamic>;
        await _saveAccount(authData);

        if (mounted) {
          setState(() => _isLoading = false);
          Navigator.of(context).pop(true);
        }
      }
    } on DioException catch (e) {
      if (e.response?.statusCode == 404) {
        // State expired or invalid
        _pollTimer?.cancel();
        _pollTimer = null;
        setState(() {
          _error = 'Authentication session expired. Please try again.';
          _isLoading = false;
        });
      }
    } catch (e) {
      print('Error checking OAuth status: $e');
    }
  }

  Future<void> _saveAccount(Map<String, dynamic> authData) async {
    final expiresIn = authData['expires_in'] as int? ?? 3600;
    final expiresAt = DateTime.now().add(Duration(seconds: expiresIn));

    final authState = AuthenticatedAuthState(
      platform: _platform,
      id: '${_platform.id}_${authData['user_id']}',
      userId: authData['user_id'] as String,
      username: authData['login'] as String,
      displayName: authData['display_name'] as String,
      accessToken: authData['access_token'] as String,
      refreshToken: authData['refresh_token'] as String?,
      expiresAt: expiresAt,
      profileImageUrl: authData['profile_image_url'] as String?,
    );

    await ref.read(accountManagerProvider.notifier).saveAccount(authState);
  }
}

class _PlatformLogo extends StatelessWidget {
  final PlatformType platform;

  const _PlatformLogo({required this.platform});

  @override
  Widget build(BuildContext context) {
    IconData icon;
    Color color;
    double size = 80;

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

    return Container(
      width: size,
      height: size,
      decoration: BoxDecoration(
        color: color.withOpacity(0.1),
        shape: BoxShape.circle,
      ),
      child: Icon(icon, color: color, size: size * 0.5),
    );
  }
}
