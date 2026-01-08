import 'package:freezed_annotation/freezed_annotation.dart';
import 'platform_type.dart';

part 'auth_state.freezed.dart';
part 'auth_state.g.dart';

@freezed
sealed class AuthState with _$AuthState {
  const AuthState._();

  const factory AuthState.anonymous({
    required PlatformType platform,
  }) = AnonymousAuthState;

  const factory AuthState.authenticated({
    required PlatformType platform,
    required String id,
    required String userId,
    required String username,
    required String displayName,
    required String accessToken,
    String? refreshToken,
    required DateTime expiresAt,
    String? profileImageUrl,
  }) = AuthenticatedAuthState;

  factory AuthState.fromJson(Map<String, dynamic> json) =>
      _$AuthStateFromJson(json);

  bool get isAuthenticated => this is AuthenticatedAuthState;
  bool get isAnonymous => this is AnonymousAuthState;

  bool get canSendMessages => isAuthenticated;

  String? get userDisplayName => mapOrNull(
        authenticated: (state) => state.displayName,
      );
}
