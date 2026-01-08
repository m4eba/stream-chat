import 'package:flutter/material.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

import 'providers/chat_providers.dart';
import 'providers/live_status_provider.dart';
import 'router/app_router.dart';
import 'services/window_service.dart';

class StreamChatApp extends ConsumerWidget {
  final bool isSecondaryWindow;
  final WindowArgs? windowArgs;

  const StreamChatApp({
    super.key,
    this.isSecondaryWindow = false,
    this.windowArgs,
  });

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    // Initialize live status polling service
    ref.watch(liveStatusServiceProvider);

    // Initialize detached window if needed
    if (isSecondaryWindow && windowArgs?.isDetached == true) {
      ref.watch(detachedWindowInitProvider(windowArgs));
    }

    final router = ref.watch(appRouterProvider((
      isSecondaryWindow: isSecondaryWindow,
      windowArgs: windowArgs,
    )));

    return MaterialApp.router(
      title: 'Stream Chat',
      debugShowCheckedModeBanner: false,
      theme: _buildLightTheme(),
      darkTheme: _buildDarkTheme(),
      themeMode: ThemeMode.dark,
      routerConfig: router,
    );
  }

  ThemeData _buildLightTheme() {
    return ThemeData(
      useMaterial3: true,
      colorScheme: ColorScheme.fromSeed(
        seedColor: const Color(0xFF9146FF),
        brightness: Brightness.light,
      ),
      fontFamily: 'Roboto',
    );
  }

  ThemeData _buildDarkTheme() {
    return ThemeData(
      useMaterial3: true,
      colorScheme: ColorScheme.fromSeed(
        seedColor: const Color(0xFF9146FF),
        brightness: Brightness.dark,
        surface: const Color(0xFF18181B),
        onSurface: Colors.white,
      ),
      scaffoldBackgroundColor: const Color(0xFF0E0E10),
      cardColor: const Color(0xFF18181B),
      dividerColor: const Color(0xFF2F2F35),
      fontFamily: 'Roboto',
    );
  }
}
