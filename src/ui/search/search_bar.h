#ifndef SEARCH_BAR_H
#define SEARCH_BAR_H

#include <QLineEdit>
#include "core/models/message_query.h"

class QListWidget;
class QListWidgetItem;

// Input for a MessageQuery. Offers the modifiers, and values for the one being typed.
class SearchBar : public QLineEdit {
    Q_OBJECT

public:
    // The suggestions are shown on top of the parent
    SearchBar(const MessageQuery& query, QWidget* parent);

    bool isTypingModifier() const;  // The value may still be incomplete

signals:
    void searchRequested();

protected:
    bool event(QEvent* event) override;
    void focusInEvent(QFocusEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void moveEvent(QMoveEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    struct Suggestion {
        QString text;  // Empty for a note that can't be picked
        QString hint;
    };

    MessageQuery::Token currentToken() const;  // Empty at the cursor if there is none
    QList<Suggestion> suggestions(const MessageQuery::Token& token) const;
    QList<Suggestion> channelSuggestions(const QString& typed) const;
    QList<Suggestion> userSuggestions(const MessageQuery::Token& token) const;
    void showSuggestions();
    void placeList();
    void moveSelection(int step);
    void pick(const QListWidgetItem* item);

    bool isFilter() const { return m_kind == MessageQuery::Kind::Filter; }

    MessageQuery::Kind m_kind;
    QWidget* m_pane;
    QListWidget* m_list;
    QList<NamedChannel> m_channels;
};

#endif // SEARCH_BAR_H
