#include "tab_dao.h"
#include "database.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QJsonDocument>

TabDao::TabDao(QObject* parent)
    : QObject(parent)
{
}

QList<TabRecord> TabDao::getAllTabs()
{
    QList<TabRecord> tabs;
    QSqlQuery query(Database::instance()->db());

    query.prepare("SELECT id, tab_order, split_tree, is_hidden, custom_name FROM tabs ORDER BY tab_order");

    if (!query.exec()) {
        qWarning() << "Failed to get all tabs:" << query.lastError().text();
        return tabs;
    }

    while (query.next()) {
        TabRecord tab;
        tab.id = query.value(0).toInt();
        tab.tabOrder = query.value(1).toInt();

        QString jsonStr = query.value(2).toString();
        QJsonDocument doc = QJsonDocument::fromJson(jsonStr.toUtf8());
        tab.splitTree = doc.object();
        tab.isHidden = query.value(3).toBool();
        tab.customName = query.value(4).toString();

        tabs.append(tab);
    }

    return tabs;
}

TabRecord TabDao::getTabById(int id)
{
    TabRecord tab;
    QSqlQuery query(Database::instance()->db());

    query.prepare("SELECT id, tab_order, split_tree, is_hidden, custom_name FROM tabs WHERE id = ?");
    query.addBindValue(id);

    if (!query.exec()) {
        qWarning() << "Failed to get tab by id:" << query.lastError().text();
        return tab;
    }

    if (query.next()) {
        tab.id = query.value(0).toInt();
        tab.tabOrder = query.value(1).toInt();

        QString jsonStr = query.value(2).toString();
        QJsonDocument doc = QJsonDocument::fromJson(jsonStr.toUtf8());
        tab.splitTree = doc.object();
        tab.isHidden = query.value(3).toBool();
        tab.customName = query.value(4).toString();
    }

    return tab;
}

int TabDao::insertTab(const TabRecord& tab)
{
    QSqlQuery query(Database::instance()->db());

    QJsonDocument doc(tab.splitTree);
    QString jsonStr = QString::fromUtf8(doc.toJson(QJsonDocument::Compact));

    query.prepare("INSERT INTO tabs (tab_order, split_tree, is_hidden, custom_name) VALUES (?, ?, ?, ?)");
    query.addBindValue(tab.tabOrder);
    query.addBindValue(jsonStr);
    query.addBindValue(tab.isHidden ? 1 : 0);
    query.addBindValue(tab.customName);

    if (!query.exec()) {
        qWarning() << "Failed to insert tab:" << query.lastError().text();
        return 0;
    }

    int newId = query.lastInsertId().toInt();
    emit tabsChanged();
    return newId;
}

bool TabDao::updateTab(const TabRecord& tab)
{
    QSqlQuery query(Database::instance()->db());

    QJsonDocument doc(tab.splitTree);
    QString jsonStr = QString::fromUtf8(doc.toJson(QJsonDocument::Compact));

    query.prepare("UPDATE tabs SET tab_order = ?, split_tree = ?, is_hidden = ?, custom_name = ? WHERE id = ?");
    query.addBindValue(tab.tabOrder);
    query.addBindValue(jsonStr);
    query.addBindValue(tab.isHidden ? 1 : 0);
    query.addBindValue(tab.customName);
    query.addBindValue(tab.id);

    if (!query.exec()) {
        qWarning() << "Failed to update tab:" << query.lastError().text();
        return false;
    }

    emit tabsChanged();
    return true;
}

bool TabDao::deleteTab(int id)
{
    QSqlQuery query(Database::instance()->db());

    query.prepare("DELETE FROM tabs WHERE id = ?");
    query.addBindValue(id);

    if (!query.exec()) {
        qWarning() << "Failed to delete tab:" << query.lastError().text();
        return false;
    }

    emit tabsChanged();
    return true;
}

bool TabDao::updateTabOrder(int id, int order)
{
    QSqlQuery query(Database::instance()->db());

    query.prepare("UPDATE tabs SET tab_order = ? WHERE id = ?");
    query.addBindValue(order);
    query.addBindValue(id);

    if (!query.exec()) {
        qWarning() << "Failed to update tab order:" << query.lastError().text();
        return false;
    }

    return true;
}

bool TabDao::updateSplitTree(int id, const QJsonObject& splitTree)
{
    QSqlQuery query(Database::instance()->db());

    QJsonDocument doc(splitTree);
    QString jsonStr = QString::fromUtf8(doc.toJson(QJsonDocument::Compact));

    query.prepare("UPDATE tabs SET split_tree = ? WHERE id = ?");
    query.addBindValue(jsonStr);
    query.addBindValue(id);

    if (!query.exec()) {
        qWarning() << "Failed to update split tree:" << query.lastError().text();
        return false;
    }

    return true;
}

bool TabDao::updateHidden(int id, bool hidden)
{
    QSqlQuery query(Database::instance()->db());

    query.prepare("UPDATE tabs SET is_hidden = ? WHERE id = ?");
    query.addBindValue(hidden ? 1 : 0);
    query.addBindValue(id);

    if (!query.exec()) {
        qWarning() << "Failed to update tab hidden state:" << query.lastError().text();
        return false;
    }

    return true;
}

bool TabDao::updateCustomName(int id, const QString& name)
{
    QSqlQuery query(Database::instance()->db());

    query.prepare("UPDATE tabs SET custom_name = ? WHERE id = ?");
    query.addBindValue(name);
    query.addBindValue(id);

    if (!query.exec()) {
        qWarning() << "Failed to update tab custom name:" << query.lastError().text();
        return false;
    }

    return true;
}

bool TabDao::deleteAllTabs()
{
    QSqlQuery query(Database::instance()->db());

    if (!query.exec("DELETE FROM tabs")) {
        qWarning() << "Failed to delete all tabs:" << query.lastError().text();
        return false;
    }

    emit tabsChanged();
    return true;
}

bool TabDao::updateTabOrders(const QList<QPair<int, int>>& idOrderPairs)
{
    QSqlQuery query(Database::instance()->db());

    for (const auto& pair : idOrderPairs) {
        query.prepare("UPDATE tabs SET tab_order = ? WHERE id = ?");
        query.addBindValue(pair.second);
        query.addBindValue(pair.first);

        if (!query.exec()) {
            qWarning() << "Failed to update tab order for id" << pair.first << ":" << query.lastError().text();
            return false;
        }
    }

    emit tabsChanged();
    return true;
}
