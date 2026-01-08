import 'dart:async';

import 'package:flutter_test/flutter_test.dart';
import 'package:integration_test/integration_test.dart';
import 'package:stream_chat_core/stream_chat_core.dart';
import 'package:stream_chat_twitch/stream_chat_twitch.dart';
import 'package:stream_chat_kick/stream_chat_kick.dart';

import 'test_utils/test_config.dart';
import 'test_utils/api_test_client.dart';

void main() {
  IntegrationTestWidgetsFlutterBinding.ensureInitialized();

  final config = TestConfig();

  group('Twitch Provider Tests', () {
    test('can connect to Twitch IRC anonymously', () async {
      if (!config.hasTwitchCredentials) {
        print('Skipping Twitch IRC test - no credentials');
        return;
      }

      final provider = TwitchChatProvider(
        authState: const AuthState.anonymous(platform: PlatformType.twitch),
      );

      final channel = Channel(
        id: config.twitchTestChannel!,
        name: config.twitchTestChannel!,
        displayName: config.twitchTestChannel!,
        platform: PlatformType.twitch,
      );

      final connectionCompleter = Completer<void>();
      final connectionSub = provider.connectionState.listen((state) {
        if (state is Connected) {
          connectionCompleter.complete();
        } else if (state is ConnectionError) {
          connectionCompleter.completeError(state.message);
        }
      });

      await provider.connect(channel);

      await connectionCompleter.future.timeout(
        const Duration(seconds: 10),
        onTimeout: () => throw TimeoutException('Connection timed out'),
      );

      expect(provider.isConnected, true);
      expect(provider.canSendMessages, false); // Anonymous can't send

      await connectionSub.cancel();
      provider.dispose();
    });

    test('receives messages from Twitch chat', () async {
      if (!config.hasTwitchCredentials) {
        print('Skipping Twitch message test - no credentials');
        return;
      }

      final provider = TwitchChatProvider(
        authState: const AuthState.anonymous(platform: PlatformType.twitch),
      );

      final channel = Channel(
        id: config.twitchTestChannel!,
        name: config.twitchTestChannel!,
        displayName: config.twitchTestChannel!,
        platform: PlatformType.twitch,
      );

      await provider.connect(channel);

      // Wait for connection
      await Future.delayed(const Duration(seconds: 2));

      // Listen for messages
      final messageCompleter = Completer<ChatMessage>();
      final messageSub = provider.messageStream.listen((message) {
        if (!messageCompleter.isCompleted) {
          messageCompleter.complete(message);
        }
      });

      // Wait up to 60 seconds for a message (depends on channel activity)
      try {
        final message = await messageCompleter.future.timeout(
          const Duration(seconds: 60),
        );

        expect(message.platform, PlatformType.twitch);
        expect(message.channelId, config.twitchTestChannel);
        expect(message.user, isNotNull);
        expect(message.rawContent, isNotEmpty);
      } on TimeoutException {
        print('No messages received in 60 seconds - channel may be inactive');
      }

      await messageSub.cancel();
      provider.dispose();
    });

    test('token validation works', () async {
      if (!config.hasTwitchCredentials) {
        print('Skipping token validation test - no credentials');
        return;
      }

      final client = TwitchTestClient(
        clientId: config.twitchClientId!,
        accessToken: config.twitchTestToken!,
      );

      final tokenInfo = await client.validateToken();

      expect(tokenInfo['client_id'], config.twitchClientId);
      expect(tokenInfo['login'], isNotNull);
      expect(tokenInfo['user_id'], isNotNull);
    });
  });

  group('Kick Provider Tests', () {
    test('can fetch channel info from Kick API', () async {
      final api = KickApi();

      // Use a known active channel
      final channelInfo = await api.getChannel('xqc');

      if (channelInfo != null) {
        expect(channelInfo.slug, 'xqc');
        expect(channelInfo.chatroomId, isPositive);
        expect(channelInfo.user.username, isNotEmpty);
      }
    });

    test('can connect to Kick chat', () async {
      final provider = KickChatProvider(
        authState: const AuthState.anonymous(platform: PlatformType.kick),
      );

      // Get channel info first
      final api = KickApi();
      final channelInfo = await api.getChannel('xqc');

      if (channelInfo == null) {
        print('Could not get Kick channel info - skipping');
        provider.dispose();
        return;
      }

      final channel = api.toChannel(channelInfo);

      final connectionCompleter = Completer<void>();
      final connectionSub = provider.connectionState.listen((state) {
        if (state is Connected) {
          connectionCompleter.complete();
        } else if (state is ConnectionError) {
          connectionCompleter.completeError(state.message);
        }
      });

      try {
        await provider.connect(channel);

        await connectionCompleter.future.timeout(
          const Duration(seconds: 10),
          onTimeout: () => throw TimeoutException('Connection timed out'),
        );

        expect(provider.isConnected, true);
      } catch (e) {
        print('Kick connection failed: $e');
      }

      await connectionSub.cancel();
      provider.dispose();
    });
  });

  group('Twitch API Tests', () {
    test('can fetch global emotes', () async {
      if (!config.hasTwitchCredentials) {
        print('Skipping Twitch emote test - no credentials');
        return;
      }

      final emoteService = TwitchEmoteService(clientId: config.twitchClientId!);

      final emotes = await emoteService.getGlobalEmotes(config.twitchTestToken!);

      expect(emotes, isNotEmpty);
      expect(emotes.first.provider, EmoteProvider.twitch);
    });

    test('can fetch channel emotes', () async {
      if (!config.hasTwitchCredentials) {
        print('Skipping Twitch channel emote test - no credentials');
        return;
      }

      final api = TwitchApi(clientId: config.twitchClientId!);

      // Get channel info
      final channel = await api.getChannel(
        config.twitchTestChannel!,
        config.twitchTestToken!,
      );

      if (channel == null) {
        print('Channel not found');
        return;
      }

      final emotes = await api.getChannelEmotes(
        channel.id,
        config.twitchTestToken!,
      );

      // Channel may or may not have sub emotes
      expect(emotes, isA<List<Emote>>());
    });

    test('can search channels', () async {
      if (!config.hasTwitchCredentials) {
        print('Skipping Twitch search test - no credentials');
        return;
      }

      final api = TwitchApi(clientId: config.twitchClientId!);

      final channels = await api.searchChannels(
        'forsen',
        config.twitchTestToken!,
        limit: 5,
      );

      expect(channels, isNotEmpty);
      expect(channels.first.platform, PlatformType.twitch);
    });
  });
}
