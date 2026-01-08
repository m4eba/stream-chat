import 'dart:math';

import 'package:flutter/material.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:integration_test/integration_test.dart';
import 'package:stream_chat_app/app.dart';
import 'package:stream_chat_app/providers/chat_providers.dart';
import 'package:stream_chat_core/stream_chat_core.dart';

import 'test_utils/test_config.dart';
import 'test_utils/api_test_client.dart';

void main() {
  IntegrationTestWidgetsFlutterBinding.ensureInitialized();

  final config = TestConfig();

  group('Twitch Chat Integration Tests', () {
    late TwitchTestClient testClient;
    late ProviderContainer container;

    setUpAll(() {
      config.validateTwitchCredentials();
      testClient = TwitchTestClient(
        clientId: config.twitchClientId!,
        accessToken: config.twitchTestToken!,
      );
    });

    setUp(() {
      container = ProviderContainer();
    });

    tearDown(() {
      container.dispose();
    });

    testWidgets('can join a Twitch channel', (tester) async {
      await tester.pumpWidget(
        UncontrolledProviderScope(
          container: container,
          child: const StreamChatApp(),
        ),
      );

      await tester.pumpAndSettle();

      // Tap the FAB to open join channel dialog
      await tester.tap(find.byType(FloatingActionButton));
      await tester.pumpAndSettle();

      // Verify dialog is shown
      expect(find.text('Join Channel'), findsOneWidget);

      // Enter channel name
      await tester.enterText(
        find.byType(TextField),
        config.twitchTestChannel!,
      );
      await tester.pumpAndSettle();

      // Tap join button
      await tester.tap(find.text('Join'));
      await tester.pumpAndSettle();

      // Verify channel tab is created
      final tabs = container.read(chatTabsManagerProvider);
      expect(tabs.length, 1);
      expect(tabs.first.channel.name, config.twitchTestChannel);
    });

    testWidgets('shows anonymous mode banner when not logged in', (tester) async {
      await tester.pumpWidget(
        UncontrolledProviderScope(
          container: container,
          child: const StreamChatApp(),
        ),
      );

      await tester.pumpAndSettle();

      // Open a channel
      final channel = Channel(
        id: config.twitchTestChannel!,
        name: config.twitchTestChannel!,
        displayName: config.twitchTestChannel!,
        platform: PlatformType.twitch,
      );

      container.read(chatTabsManagerProvider.notifier).openTab(channel);
      await tester.pumpAndSettle();

      // Verify anonymous banner is shown
      expect(find.text('You are viewing as anonymous'), findsOneWidget);
      expect(find.text('Log in'), findsOneWidget);
    });

    testWidgets('chat input is disabled when anonymous', (tester) async {
      await tester.pumpWidget(
        UncontrolledProviderScope(
          container: container,
          child: const StreamChatApp(),
        ),
      );

      await tester.pumpAndSettle();

      // Open a channel
      final channel = Channel(
        id: config.twitchTestChannel!,
        name: config.twitchTestChannel!,
        displayName: config.twitchTestChannel!,
        platform: PlatformType.twitch,
      );

      container.read(chatTabsManagerProvider.notifier).openTab(channel);
      await tester.pumpAndSettle();

      // Find the text field and verify it's disabled
      final textField = tester.widget<TextField>(find.byType(TextField));
      expect(textField.enabled, false);
    });

    testWidgets('message sent via API appears in chat', (tester) async {
      // Skip if we can't send messages (token might not have chat:edit scope)
      final tokenInfo = await testClient.validateToken();
      final scopes = (tokenInfo['scopes'] as List).cast<String>();
      if (!scopes.contains('chat:edit')) {
        print('Skipping test - token does not have chat:edit scope');
        return;
      }

      await tester.pumpWidget(
        UncontrolledProviderScope(
          container: container,
          child: const StreamChatApp(),
        ),
      );

      await tester.pumpAndSettle();

      // Open a channel
      final channel = Channel(
        id: config.twitchTestChannel!,
        name: config.twitchTestChannel!,
        displayName: config.twitchTestChannel!,
        platform: PlatformType.twitch,
      );

      await container.read(chatTabsManagerProvider.notifier).openTab(channel);
      await tester.pumpAndSettle();

      // Generate a unique test message
      final testMessage = 'Test message ${Random().nextInt(99999)}';

      // Send message via API
      await testClient.sendMessage(config.twitchTestChannel!, testMessage);

      // Wait for message to appear (with timeout)
      var found = false;
      for (var i = 0; i < 30 && !found; i++) {
        await tester.pump(const Duration(seconds: 1));

        final tabs = container.read(chatTabsManagerProvider);
        if (tabs.isNotEmpty) {
          found = tabs.first.messages.any((m) => m.rawContent.contains(testMessage));
        }
      }

      expect(found, true, reason: 'Test message should appear in chat within 30 seconds');
    });

    testWidgets('multiple tabs can be opened', (tester) async {
      await tester.pumpWidget(
        UncontrolledProviderScope(
          container: container,
          child: const StreamChatApp(),
        ),
      );

      await tester.pumpAndSettle();

      // Open first channel
      final channel1 = Channel(
        id: 'channel1',
        name: 'channel1',
        displayName: 'Channel 1',
        platform: PlatformType.twitch,
      );

      final channel2 = Channel(
        id: 'channel2',
        name: 'channel2',
        displayName: 'Channel 2',
        platform: PlatformType.kick,
      );

      await container.read(chatTabsManagerProvider.notifier).openTab(channel1);
      await container.read(chatTabsManagerProvider.notifier).openTab(channel2);

      await tester.pumpAndSettle();

      // Verify both tabs exist
      final tabs = container.read(chatTabsManagerProvider);
      expect(tabs.length, 2);
      expect(tabs[0].platform, PlatformType.twitch);
      expect(tabs[1].platform, PlatformType.kick);
    });

    testWidgets('tab can be closed', (tester) async {
      await tester.pumpWidget(
        UncontrolledProviderScope(
          container: container,
          child: const StreamChatApp(),
        ),
      );

      await tester.pumpAndSettle();

      // Open a channel
      final channel = Channel(
        id: config.twitchTestChannel!,
        name: config.twitchTestChannel!,
        displayName: config.twitchTestChannel!,
        platform: PlatformType.twitch,
      );

      await container.read(chatTabsManagerProvider.notifier).openTab(channel);
      await tester.pumpAndSettle();

      // Get the tab ID
      final tabs = container.read(chatTabsManagerProvider);
      expect(tabs.length, 1);
      final tabId = tabs.first.id;

      // Close the tab
      await container.read(chatTabsManagerProvider.notifier).closeTab(tabId);
      await tester.pumpAndSettle();

      // Verify tab is removed
      final updatedTabs = container.read(chatTabsManagerProvider);
      expect(updatedTabs.length, 0);
    });
  });

  group('Emote Integration Tests', () {
    testWidgets('emotes load for channel', (tester) async {
      if (!config.hasTwitchCredentials) {
        print('Skipping emote tests - no Twitch credentials');
        return;
      }

      final container = ProviderContainer();

      await tester.pumpWidget(
        UncontrolledProviderScope(
          container: container,
          child: const StreamChatApp(),
        ),
      );

      await tester.pumpAndSettle();

      // Open a popular channel that likely has emotes
      final channel = Channel(
        id: config.twitchTestChannel!,
        name: config.twitchTestChannel!,
        displayName: config.twitchTestChannel!,
        platform: PlatformType.twitch,
      );

      await container.read(chatTabsManagerProvider.notifier).openTab(channel);

      // Wait for emotes to load
      await tester.pump(const Duration(seconds: 5));

      // This test mainly verifies no crashes during emote loading
      // Actual emote verification would require checking the emote service

      container.dispose();
    });
  });

  group('Settings Integration Tests', () {
    testWidgets('settings screen can be opened', (tester) async {
      await tester.pumpWidget(
        const ProviderScope(
          child: StreamChatApp(),
        ),
      );

      await tester.pumpAndSettle();

      // Find and tap settings button in sidebar
      await tester.tap(find.byIcon(Icons.settings));
      await tester.pumpAndSettle();

      // Verify settings screen is shown
      expect(find.text('Settings'), findsOneWidget);
      expect(find.text('Chat'), findsOneWidget);
      expect(find.text('Emotes'), findsOneWidget);
    });

    testWidgets('settings can be changed', (tester) async {
      await tester.pumpWidget(
        const ProviderScope(
          child: StreamChatApp(),
        ),
      );

      await tester.pumpAndSettle();

      // Navigate to settings
      await tester.tap(find.byIcon(Icons.settings));
      await tester.pumpAndSettle();

      // Toggle show timestamps
      final timestampSwitch = find.widgetWithText(SwitchListTile, 'Show Timestamps');
      expect(timestampSwitch, findsOneWidget);

      await tester.tap(timestampSwitch);
      await tester.pumpAndSettle();

      // Setting should be toggled (this test mainly verifies UI interaction)
    });
  });
}
