#ifndef INPUT_TRANSLATION_H
#define INPUT_TRANSLATION_H

#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>
#include <QVBoxLayout>
#include "core/models/channel_key.h"
#include "translation/input_translator.h"

class ChatInput;
class EmoteTextEdit;
class LanguageChip;

// PROTOTYPE: the layouts to compare. The switcher selects one for all chats
class InputTranslationLayout : public QObject {
    Q_OBJECT

public:
    enum Kind { InTheBox, CardAbove, ReplaceText, TwoFields };
    static constexpr int COUNT = 4;

    static InputTranslationLayout* instance();
    static QString name(Kind kind);
    static QString description(Kind kind);

    Kind kind() const { return m_kind; }
    void setKind(Kind kind);

signals:
    void changed();

private:
    InputTranslationLayout();
    Kind m_kind = InTheBox;
};

/**
 * Translates what is written in a ChatInput before it is sent, and shows the translation there.
 */
class InputTranslation : public QObject {
    Q_OBJECT

public:
    InputTranslation(ChatInput* input, EmoteTextEdit* edit, QVBoxLayout* layout);
    ~InputTranslation() override;

    QPushButton* button() const { return m_button; }  // Turns it on
    void setChannel(const ChannelKey& channel, const QString& channelName);
    bool isOn() const;

    // Sends the translation, as soon as it is there
    void submit();
    // Undoes the last step. False if there is none
    bool cancel();
    // After something was sent
    void clear();
    void updateButton();

signals:
    void send(const QString& message);
    void sendLabelChanged(const QString& label);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    using Layout = InputTranslationLayout;

    void rebuild();
    void buildInTheBox();
    void buildCardAbove();
    void buildReplaceText();
    void buildTwoFields();
    void onTextEdited();
    void onTranslatorChanged();
    void updateView();
    void placeCard();
    QLabel* createLabel(QWidget* parent, int fontSize);
    // Of the message, to show it to the user
    QString statusText(QString* color) const;
    QString language() const;

    ChatInput* const m_input;
    EmoteTextEdit* const m_edit;
    QVBoxLayout* const m_layout;
    QPushButton* const m_button;
    ChannelKey m_channel;
    QString m_channelName;
    QString m_shownLanguage;
    InputTranslator m_translator;
    bool m_sendsWhenReady = false;
    bool m_isReplacing = false;
    QString m_original;  // ReplaceText: what the translation in the input was before

    QPointer<QWidget> m_view;  // What the layout adds. The rest is in it, or null
    QPointer<LanguageChip> m_chip;
    QPointer<QLabel> m_text;
    QPointer<QLabel> m_hint;
    QPointer<QPushButton> m_undo;
    QPointer<QLineEdit> m_second;
};

#endif // INPUT_TRANSLATION_H
