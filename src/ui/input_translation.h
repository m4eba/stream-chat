#ifndef INPUT_TRANSLATION_H
#define INPUT_TRANSLATION_H

#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QVBoxLayout>
#include "core/models/channel_key.h"
#include "translation/input_translator.h"

class ChatInput;
class EmoteTextEdit;
class LanguageChip;

/**
 * Translates what is written in a ChatInput before it is sent: the first Enter replaces the
 * text with its translation, the second one sends it. Without text to translate the first one sends it.
 */
class InputTranslation : public QObject {
    Q_OBJECT

public:
    InputTranslation(ChatInput* input, EmoteTextEdit* edit, QVBoxLayout* layout);

    QPushButton* button() const { return m_button; }  // Turns it on
    void setChannel(const ChannelKey& channel, const QString& channelName);
    bool isOn() const;

    // Translates the text, or sends it if that was done
    void submit();
    // Undoes the last step. False if there is none
    bool cancel();
    void updateButton();

signals:
    void send(const QString& message);
    void sendLabelChanged(const QString& label);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void rebuild();
    void onTextChange(int position, int removed, int added);
    void onTextEdited();
    void onTranslatorChanged();
    void updateView();
    void replaceText(const QString& text);
    QString language() const;
    bool isUnchanged() const;  // The translation is the same as the text

    ChatInput* const m_input;
    EmoteTextEdit* const m_edit;
    QVBoxLayout* const m_layout;
    QPushButton* const m_button;
    ChannelKey m_channel;
    QString m_channelName;
    QString m_shownLanguage;
    InputTranslator m_translator;
    bool m_isReplacing = false;
    bool m_isNewMessage = false;  // The last edit left nothing of the text before it
    QString m_original;  // What the translation in the input was before. Empty if there is none

    QPointer<QWidget> m_view;  // The row above the input, while this is on. The rest is in it
    QPointer<LanguageChip> m_chip;
    QPointer<QLabel> m_status;
    QPointer<QPushButton> m_undo;
};

#endif // INPUT_TRANSLATION_H
