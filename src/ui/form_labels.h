#ifndef FORM_LABELS_H
#define FORM_LABELS_H

#include <QFormLayout>
#include <QWidget>

// Aligns the labels with the fields next to them. QFormLayout only gives a label 7/4 of its
// height, which is less than our fields have, so the text is too high
inline void alignFormLabels(const QWidget* window)
{
    constexpr int HEIGHT = 24;
    for (const auto* form : window->findChildren<QFormLayout*>()) {
        for (int row = 0; row < form->rowCount(); ++row) {
            const auto* label = form->itemAt(row, QFormLayout::LabelRole);
            if (label && label->widget()) label->widget()->setMinimumHeight(HEIGHT);
        }
    }
}

#endif // FORM_LABELS_H
