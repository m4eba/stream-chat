#ifndef DATABASE_H
#define DATABASE_H

#include <QObject>
#include <QSqlDatabase>
#include <QString>

class Database : public QObject {
    Q_OBJECT

public:
    static Database* instance();

    bool initialize(const QString& path = QString());
    void close();

    QSqlDatabase& db() { return m_db; }
    bool isOpen() const { return m_db.isOpen(); }

private:
    explicit Database(QObject* parent = nullptr);
    ~Database();

    bool createTables();
    bool migrate();
    bool migrateSchema();
    int schemaVersion();
    void setSchemaVersion(int version);

    QSqlDatabase m_db;
    static Database* s_instance;
    static const int CURRENT_SCHEMA_VERSION = 10;
};

#endif // DATABASE_H
