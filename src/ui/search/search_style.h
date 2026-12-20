#ifndef SEARCH_STYLE_H
#define SEARCH_STYLE_H

inline constexpr const char* SEARCH_ICON = ":/icons/search.svg";
inline constexpr const char* FILTER_ICON = ":/icons/filter.svg";

// Compact form controls of the search and filter views
inline constexpr const char* COMPACT_CONTROLS_STYLE = R"(
    QLineEdit, QPushButton[compact="true"] {
        background-color: #27272a; border: 1px solid #3f3f46; border-radius: 6px;
        padding: 5px 9px; min-height: 16px; color: #efeff1; font-size: 12px;
    }
    QLineEdit:focus { border-color: #9147ff; }
    QPushButton[compact="true"]:hover { background-color: #3f3f46; }
    QPushButton[compact="true"]:checked {
        background-color: rgba(145, 71, 255, 0.2); color: #a78bfa; border-color: #9147ff;
    }
    QListWidget {
        background-color: #1f1f23; border: 1px solid #3f3f46; color: #efeff1;
        selection-background-color: #9147ff; font-size: 12px; outline: none;
    }
    QListWidget::item { padding: 5px 6px; margin: 0; }
    QListWidget::item:selected { background-color: rgba(145, 71, 255, 0.35); color: #efeff1; }
    QPushButton[link="true"] {
        background: transparent; border: none; color: #a78bfa; font-size: 12px; padding: 2px 4px;
    }
    QPushButton[link="true"]:hover { color: #efeff1; }
    QPushButton[tool="true"] {
        background: transparent; border: none; border-radius: 4px; color: #adadb8; padding: 0; font-size: 12px;
    }
    QPushButton[tool="true"]:hover { background-color: rgba(255, 255, 255, 0.1); color: #efeff1; }
    QPushButton[tool="true"]:checked { background-color: #9147ff; color: white; }
    QSizeGrip { background: transparent; width: 14px; height: 14px; }
    QLabel { background: transparent; color: #adadb8; font-size: 12px; }
)";

#endif // SEARCH_STYLE_H
