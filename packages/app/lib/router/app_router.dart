import 'package:flutter/material.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:go_router/go_router.dart';

import '../services/window_service.dart';
import '../ui/screens/home_screen.dart';
import '../ui/screens/chat_screen.dart';
import '../ui/screens/settings_screen.dart';
import '../ui/screens/login_screen.dart';
import '../ui/screens/platform_select_screen.dart';

final appRouterProvider = Provider.family<GoRouter, ({bool isSecondaryWindow, WindowArgs? windowArgs})>((ref, params) {
  return GoRouter(
    initialLocation: params.isSecondaryWindow && params.windowArgs?.channelId != null
        ? '/chat/${params.windowArgs!.platform}/${params.windowArgs!.channelId}'
        : '/',
    routes: [
      GoRoute(
        path: '/',
        builder: (context, state) => const HomeScreen(),
      ),
      GoRoute(
        path: '/chat/:platform/:channelId',
        builder: (context, state) {
          final platform = state.pathParameters['platform']!;
          final channelId = state.pathParameters['channelId']!;
          return ChatScreen(
            platform: platform,
            channelId: channelId,
          );
        },
      ),
      GoRoute(
        path: '/settings',
        builder: (context, state) => const SettingsScreen(),
      ),
      GoRoute(
        path: '/add-account',
        builder: (context, state) => const PlatformSelectScreen(),
      ),
      GoRoute(
        path: '/login/:platform',
        builder: (context, state) {
          final platform = state.pathParameters['platform']!;
          return LoginScreen(platform: platform);
        },
      ),
    ],
    errorBuilder: (context, state) => Scaffold(
      body: Center(
        child: Text('Page not found: ${state.uri}'),
      ),
    ),
  );
});
