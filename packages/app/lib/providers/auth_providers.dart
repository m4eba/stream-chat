import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:stream_chat_core/stream_chat_core.dart';
import 'package:stream_chat_database/stream_chat_database.dart';

import 'database_provider.dart';

final allAccountsProvider = StreamProvider<List<Account>>((ref) {
  final accountDao = ref.watch(accountDaoProvider);
  return accountDao.watchAllAccounts();
});

final accountsByPlatformProvider = StreamProvider.family<List<Account>, PlatformType>((ref, platform) {
  final accountDao = ref.watch(accountDaoProvider);
  return accountDao.watchAccountsByPlatform(platform);
});

final activeAccountProvider = StreamProvider.family<Account?, PlatformType>((ref, platform) {
  final accountDao = ref.watch(accountDaoProvider);
  return accountDao.watchActiveAccount(platform);
});

/// Get account by uniqueId (for fetching account data like color)
final accountByUniqueIdProvider = FutureProvider.family<Account?, String>((ref, uniqueId) async {
  final accountDao = ref.watch(accountDaoProvider);
  return accountDao.getAccountByUniqueId(uniqueId);
});

final accountManagerProvider = StateNotifierProvider<AccountManager, AsyncValue<void>>((ref) {
  return AccountManager(ref);
});

class AccountManager extends StateNotifier<AsyncValue<void>> {
  final Ref _ref;

  AccountManager(this._ref) : super(const AsyncValue.data(null));

  Future<void> setActiveAccount(PlatformType platform, int accountId) async {
    final accountDao = _ref.read(accountDaoProvider);
    await accountDao.setActiveAccount(platform, accountId);
  }

  Future<void> clearActiveAccount(PlatformType platform) async {
    final accountDao = _ref.read(accountDaoProvider);
    await accountDao.clearActiveAccount(platform);
  }

  Future<Account> saveAccount(AuthenticatedAuthState authState) async {
    final accountDao = _ref.read(accountDaoProvider);
    return await accountDao.upsertAccount(authState.toAccountCompanion());
  }

  Future<void> deleteAccount(int accountId) async {
    final accountDao = _ref.read(accountDaoProvider);
    await accountDao.deleteAccount(accountId);
  }

  Future<void> updateAccountColor(int accountId, int? color) async {
    final accountDao = _ref.read(accountDaoProvider);
    await accountDao.updateAccountColor(accountId, color);
  }

  AuthState getAuthStateForPlatform(PlatformType platform) {
    final activeAccountAsync = _ref.read(activeAccountProvider(platform));

    print('getAuthStateForPlatform($platform): asyncValue = $activeAccountAsync');

    final result = activeAccountAsync.whenOrNull(
          data: (account) {
            print('getAuthStateForPlatform($platform): account = $account');
            return account?.toAuthState();
          },
        ) ??
        AuthState.anonymous(platform: platform);

    print('getAuthStateForPlatform($platform): returning ${result.runtimeType}');
    return result;
  }

  /// Async version that waits for the account to load
  Future<AuthState> getAuthStateForPlatformAsync(PlatformType platform) async {
    try {
      final account = await _ref.read(activeAccountProvider(platform).future);
      print('getAuthStateForPlatformAsync($platform): account = $account');
      if (account != null) {
        return account.toAuthState();
      }
    } catch (e) {
      print('getAuthStateForPlatformAsync($platform): error = $e');
    }
    return AuthState.anonymous(platform: platform);
  }
}
