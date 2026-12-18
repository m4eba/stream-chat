#ifndef TAB_UNDERLINE_H
#define TAB_UNDERLINE_H

#include <QColor>
#include <QList>
#include <QWidget>

// Line under a tab's name: one piece per chat, in the color of the account it uses
class TabUnderline : public QWidget {
public:
    struct Segment {
        int x;
        int width;
        QColor color;
        bool operator==(const Segment& other) const {
            return x == other.x && width == other.width && color == other.color;
        }
    };

    explicit TabUnderline(QWidget* parent = nullptr);

    void setSegments(const QList<Segment>& segments);
    QList<Segment> segments() const { return m_segments; }

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QList<Segment> m_segments;
};

#endif // TAB_UNDERLINE_H
