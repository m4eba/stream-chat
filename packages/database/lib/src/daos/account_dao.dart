import 'package:drift/drift.dart';
import 'package:stream_chat_core/stream_chat_core.dart' as core;

import '../database.dart';
import '../tables/accounts.dart';

part 'account_dao.g.dart';

@DriftAccessor(tables: [Accounts])
class AccountDao extends DatabaseAccessor<AppDatabase> with _$AccountDaoMixin {
  AccountDao(super.db);

  Future<List<Account>> getAllAccounts() => select(accounts).get();

  Future<List<Account>> getAccountsByPlatform(core.PlatformType platform) {
    return (select(accounts)..where((a) => a.platform.equals(platform.id))).get();
  }

  Future<Account?> getActiveAccount(core.PlatformType platform) {
    return (select(accounts)
          ..where((a) => a.platform.equals(platform.id) & a.isActive.equals(true)))
        .getSingleOrNull();
  }

  Future<Account?> getAccountById(int id) {
    return (select(accounts)..where((a) => a.id.equals(id))).getSingleOrNull();
  }

  Future<Account?> getAccountByUniqueId(String uniqueId) {
    return (select(accounts)..where((a) => a.uniqueId.equals(uniqueId))).getSingleOrNull();
  }

  Stream<List<Account>> watchAllAccounts() => select(accounts).watch();

  Stream<List<Account>> watchAccountsByPlatform(core.PlatformType platform) {
    return (select(accounts)..where((a) => a.platform.equals(platform.id))).watch();
  }

  Stream<Account?> watchActiveAccount(core.PlatformType platform) {
    return (select(accounts)
          ..where((a) => a.platform.equals(platform.id) & a.isActive.equals(true)))
        .watchSingleOrNull();
  }

  Future<int> insertAccount(AccountsCompanion account) {
    return into(accounts).insert(account);
  }

  Future<bool> updateAccount(Account account) {
    return update(accounts).replace(account);
  }

  Future<int> deleteAccount(int id) {
    return (delete(accounts)..where((a) => a.id.equals(id))).go();
  }

  Future<void> setActiveAccount(core.PlatformType platform, int accountId) async {
    await transaction(() async {
      await (update(accounts)..where((a) => a.platform.equals(platform.id)))
          .write(const AccountsCompanion(isActive: Value(false)));

      await (update(accounts)..where((a) => a.id.equals(accountId)))
          .write(const AccountsCompanion(isActive: Value(true)));
    });
  }

  Future<void> clearActiveAccount(core.PlatformType platform) async {
    await (update(accounts)..where((a) => a.platform.equals(platform.id)))
        .write(const AccountsCompanion(isActive: Value(false)));
  }

  Future<void> updateAccountColor(int accountId, int? color) async {
    await (update(accounts)..where((a) => a.id.equals(accountId)))
        .write(AccountsCompanion(color: Value(color)));
  }

  Future<Account> upsertAccount(AccountsCompanion account) async {
    final uniqueId = account.uniqueId.value;
    final existing = await getAccountByUniqueId(uniqueId);

    if (existing != null) {
      final updated = existing.copyWith(
        accessToken: account.accessToken.value,
        refreshToken: Value(account.refreshToken.value),
        expiresAt: account.expiresAt.value,
        profileImageUrl: Value(account.profileImageUrl.value),
        displayName: account.displayName.value,
        updatedAt: DateTime.now(),
      );
      await updateAccount(updated);
      return updated;
    } else {
      final id = await insertAccount(account);
      return (await getAccountById(id))!;
    }
  }
}

extension AccountToAuthState on Account {
  core.AuthenticatedAuthState toAuthState() {
    return core.AuthenticatedAuthState(
      platform: core.PlatformType.fromId(platform),
      id: uniqueId,
      userId: userId,
      username: username,
      displayName: displayName,
      accessToken: accessToken,
      refreshToken: refreshToken,
      expiresAt: expiresAt,
      profileImageUrl: profileImageUrl,
    );
  }
}

extension AuthStateToAccountCompanion on core.AuthenticatedAuthState {
  AccountsCompanion toAccountCompanion() {
    return AccountsCompanion(
      platform: Value(platform.id),
      uniqueId: Value(id),
      userId: Value(userId),
      username: Value(username),
      displayName: Value(displayName),
      accessToken: Value(accessToken),
      refreshToken: Value(refreshToken),
      expiresAt: Value(expiresAt),
      profileImageUrl: Value(profileImageUrl),
    );
  }
}
