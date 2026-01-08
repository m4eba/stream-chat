import 'package:freezed_annotation/freezed_annotation.dart';

part 'connection_state.freezed.dart';

@freezed
sealed class ConnectionState with _$ConnectionState {
  const factory ConnectionState.disconnected() = Disconnected;
  const factory ConnectionState.connecting() = Connecting;
  const factory ConnectionState.connected() = Connected;
  const factory ConnectionState.reconnecting({
    required int attempt,
    required Duration nextRetryIn,
  }) = Reconnecting;
  const factory ConnectionState.error({
    required String message,
    Object? error,
  }) = ConnectionError;
}
