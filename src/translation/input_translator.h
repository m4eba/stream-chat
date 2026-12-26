#ifndef INPUT_TRANSLATOR_H
#define INPUT_TRANSLATOR_H

#include <QTimer>
#include <functional>
#include "translation_client.h"

/**
 * Translates the message that is being written, again after each change.
 */
class InputTranslator : public QObject {
    Q_OBJECT

public:
    using TranslatorFactory = std::function<Translator*(QObject* parent)>;
    using KeptWord = std::function<bool(const QString& word)>;
    enum class State { Empty, Waiting, Ready, Failed };

    // Only the text is translated. What is around it stays: emotes, names, links and commands
    struct Parts {
        QString before;
        QString text;
        QString after;
    };

    explicit InputTranslator(QObject* parent = nullptr, TranslatorFactory factory = &ServerTranslator::create);

    static Parts split(const QString& message, const KeptWord& isKept);

    // Translates it after a pause, in which nothing else was written
    void setMessage(const QString& message, const QString& language, const KeptWord& isKept);
    void translateNow();
    void clear();

    State state() const { return m_state; }
    QString message() const { return m_message; }
    QString translation() const { return m_translation; }  // While waiting: the one before
    QString error() const { return m_error; }

signals:
    void changed();

private:
    void finish(const TranslationResult& result);
    void cancel();
    void setState(State state);

    static constexpr int TYPING_PAUSE = 600;

    const TranslatorFactory m_factory;
    QTimer m_timer;
    Translator* m_translator = nullptr;  // While a request is running
    State m_state = State::Empty;
    QString m_message;
    QString m_language;
    Parts m_parts;
    QString m_translation;
    QString m_error;
};

#endif // INPUT_TRANSLATOR_H
