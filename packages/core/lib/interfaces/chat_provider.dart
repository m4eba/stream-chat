import '../models/auth_state.dart';
import '../models/channel.dart';
import '../models/chat_event.dart';
import '../models/chat_message.dart';
import '../models/connection_state.dart';
import '../models/platform_type.dart';

abstract class ChatProvider {
  PlatformType get platform;
  String get platformDisplayName;

  Stream<ChatMessage> get messageStream;
  Stream<ChatEvent> get eventStream;
  Stream<ConnectionState> get connectionState;

  AuthState get authState;
  bool get canSendMessages;
  bool get isConnected;

  Future<void> connect(Channel channel);
  Future<void> disconnect();

  Future<void> sendMessage(String message);

  Future<void> updateAuthState(AuthState authState);

  void dispose();
}

abstract class ChatProviderFactory {
  PlatformType get platform;

  ChatProvider create({
    required AuthState authState,
  });
}
