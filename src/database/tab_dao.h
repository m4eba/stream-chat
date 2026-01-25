#ifndef TAB_DAO_H
#define TAB_DAO_H

#include <QObject>
#include <QList>
#include <QJsonObject>

struct TabRecord {
    int id = 0;
    int tabOrder = 0;
    QJsonObject splitTree;  // JSON serialized SplitTree
    bool isHidden = false;
    QString customName;     // User-set custom tab name (empty = use channel name)
};

class TabDao : public QObject {
    Q_OBJECT

public:
    explicit TabDao(QObject* parent = nullptr);

    QList<TabRecord> getAllTabs();
    TabRecord getTabById(int id);

    int insertTab(const TabRecord& tab);
    bool updateTab(const TabRecord& tab);
    bool deleteTab(int id);

    bool updateTabOrder(int id, int order);
    bool updateSplitTree(int id, const QJsonObject& splitTree);
    bool updateHidden(int id, bool hidden);
    bool updateCustomName(int id, const QString& name);

    // Bulk operations
    bool deleteAllTabs();
    bool updateTabOrders(const QList<QPair<int, int>>& idOrderPairs);

signals:
    void tabsChanged();
};

#endif // TAB_DAO_H
