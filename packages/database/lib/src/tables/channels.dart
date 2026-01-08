import 'package:drift/drift.dart';

class Channels extends Table {
  TextColumn get id => text()();
  TextColumn get platform => text()();
  TextColumn get name => text()();
  TextColumn get displayName => text()();
  TextColumn get profileImageUrl => text().nullable()();
  BoolColumn get isFavorite => boolean().withDefault(const Constant(false))();
  BoolColumn get isOpen => boolean().withDefault(const Constant(false))();
  IntColumn get sortOrder => integer().withDefault(const Constant(0))();
  IntColumn get tabOrder => integer().withDefault(const Constant(0))();
  TextColumn get accountId => text().nullable()(); // null = anonymous
  DateTimeColumn get lastVisited => dateTime().nullable()();
  DateTimeColumn get createdAt => dateTime().withDefault(currentDateAndTime)();
  DateTimeColumn get updatedAt => dateTime().withDefault(currentDateAndTime)();

  @override
  Set<Column> get primaryKey => {id, platform};
}
