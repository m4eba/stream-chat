import 'package:flutter_test/flutter_test.dart';
import 'package:integration_test/integration_test.dart';
import 'package:stream_chat_core/stream_chat_core.dart';
import 'package:stream_chat_emotes/stream_chat_emotes.dart';

import 'test_utils/test_config.dart';

void main() {
  IntegrationTestWidgetsFlutterBinding.ensureInitialized();

  final config = TestConfig();

  group('Third-Party Emote Provider Tests', () {
    test('BetterTTV global emotes can be fetched', () async {
      final provider = BttvEmoteProvider();

      final emotes = await provider.getGlobalEmotes();

      expect(emotes, isNotEmpty);
      expect(emotes.first.provider, EmoteProvider.betterttv);
      expect(emotes.first.scope, EmoteScope.global);
      expect(emotes.first.urls.url1x, isNotEmpty);

      provider.dispose();
    });

    test('BetterTTV channel emotes can be fetched', () async {
      if (!config.hasTwitchCredentials) {
        print('Skipping BTTV channel test - no credentials');
        return;
      }

      final provider = BttvEmoteProvider();

      // Use a known channel with BTTV emotes (e.g., xqc has 91394722)
      final emotes = await provider.getChannelEmotes(
        channelId: '91394722', // Example channel ID
        platform: PlatformType.twitch,
      );

      // Channel may or may not have emotes
      expect(emotes, isA<List<Emote>>());

      provider.dispose();
    });

    test('7TV global emotes can be fetched', () async {
      final provider = SevenTvEmoteProvider();

      final emotes = await provider.getGlobalEmotes();

      expect(emotes, isNotEmpty);
      expect(emotes.first.provider, EmoteProvider.seventv);
      expect(emotes.first.scope, EmoteScope.global);

      provider.dispose();
    });

    test('7TV channel emotes can be fetched', () async {
      if (!config.hasTwitchCredentials) {
        print('Skipping 7TV channel test - no credentials');
        return;
      }

      final provider = SevenTvEmoteProvider();

      // Use a known channel with 7TV emotes
      final emotes = await provider.getChannelEmotes(
        channelId: '91394722', // Example channel ID
        platform: PlatformType.twitch,
      );

      expect(emotes, isA<List<Emote>>());

      provider.dispose();
    });

    test('FrankerFaceZ global emotes can be fetched', () async {
      final provider = FfzEmoteProvider();

      final emotes = await provider.getGlobalEmotes();

      expect(emotes, isNotEmpty);
      expect(emotes.first.provider, EmoteProvider.frankerfacez);

      provider.dispose();
    });

    test('Aggregated emote service combines all providers', () async {
      final service = AggregatedEmoteService();

      // Load global emotes
      final emotes = await service.getEmotesForChannel(
        channelId: 'test',
        platform: PlatformType.twitch,
      );

      // Should have emotes from multiple providers
      expect(emotes, isNotEmpty);

      final providers = emotes.values.map((e) => e.provider).toSet();
      expect(providers.length, greaterThan(1));

      service.dispose();
    });
  });

  group('7TV EventAPI Tests', () {
    test('can connect to EventAPI', () async {
      final eventApi = SevenTvEventApi();

      await eventApi.connect();
      expect(eventApi.isConnected, true);

      await eventApi.disconnect();
      expect(eventApi.isConnected, false);

      eventApi.dispose();
    });

    test('can subscribe to emote set updates', () async {
      final eventApi = SevenTvEventApi();

      await eventApi.connect();

      // Subscribe to a known emote set (7TV global set)
      // This mainly tests that the subscription doesn't throw
      await eventApi.subscribeToEmoteSet(
        '62cdd34e72a832540de95857', // 7TV global emote set
        'global',
      );

      // Wait a moment for subscription to process
      await Future.delayed(const Duration(seconds: 2));

      await eventApi.disconnect();
      eventApi.dispose();
    });
  });
}
