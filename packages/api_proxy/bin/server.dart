import 'dart:io';

import 'package:dotenv/dotenv.dart';
import 'package:shelf/shelf.dart';
import 'package:shelf/shelf_io.dart' as shelf_io;

import '../lib/src/badge_cache.dart';
import '../lib/src/router.dart';
import '../lib/src/twitch_client.dart';

void main(List<String> args) async {
  // Load environment variables
  final env = DotEnv(includePlatformEnvironment: true)..load();

  final clientId = env['TWITCH_CLIENT_ID'];
  final clientSecret = env['TWITCH_CLIENT_SECRET'];

  if (clientId == null || clientSecret == null) {
    print('Error: TWITCH_CLIENT_ID and TWITCH_CLIENT_SECRET must be set');
    print('Create a .env file or set environment variables');
    exit(1);
  }

  // Create Twitch client
  final twitch = TwitchClient(
    clientId: clientId,
    clientSecret: clientSecret,
  );

  // Create badge cache with 1 hour TTL
  final cache = BadgeCache(ttl: const Duration(hours: 1));

  // Create router
  final apiRouter = ApiRouter(twitch: twitch, cache: cache);

  // Build the pipeline with CORS and logging
  final handler = const Pipeline()
      .addMiddleware(logRequests())
      .addMiddleware(_corsMiddleware())
      .addHandler(apiRouter.router.call);

  // Start server
  final port = int.tryParse(env['PORT'] ?? '8688') ?? 8688;
  final server = await shelf_io.serve(handler, InternetAddress.anyIPv4, port);

  print('API proxy server running on http://${server.address.host}:${server.port}');
  print('Endpoints:');
  print('  GET /health');
  print('  Twitch:');
  print('    GET /twitch/badges/global');
  print('    GET /twitch/badges/channel/<channelName>');
  print('    GET /twitch/badges/channel/id/<broadcasterId>');
  print('    GET /twitch/users/<username>');
  print('    GET /twitch/streams?logins=<login1,login2,...>');
  print('    GET /twitch/thumbnail/<channelName>?width=440&height=248');
}

Middleware _corsMiddleware() {
  return (Handler innerHandler) {
    return (Request request) async {
      if (request.method == 'OPTIONS') {
        return Response.ok('', headers: _corsHeaders);
      }

      final response = await innerHandler(request);
      return response.change(headers: _corsHeaders);
    };
  };
}

const _corsHeaders = {
  'Access-Control-Allow-Origin': '*',
  'Access-Control-Allow-Methods': 'GET, OPTIONS',
  'Access-Control-Allow-Headers': 'Origin, Content-Type',
};
