import '../models/auth_state.dart';
import '../models/platform_type.dart';

abstract class AuthProvider {
  PlatformType get platform;

  Future<AuthenticatedAuthState> authenticate();

  Future<AuthenticatedAuthState> refreshToken(AuthenticatedAuthState state);

  Future<void> logout(AuthenticatedAuthState state);

  Future<bool> validateToken(String accessToken);

  AuthState createAnonymousState() => AuthState.anonymous(platform: platform);
}

class AuthResult {
  final AuthState state;
  final String? error;

  const AuthResult.success(this.state) : error = null;
  const AuthResult.failure(this.error) : state = const AuthState.anonymous(platform: PlatformType.twitch);

  bool get isSuccess => error == null;
  bool get isFailure => error != null;
}
