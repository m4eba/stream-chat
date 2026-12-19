#ifndef TRANSLATOR_H
#define TRANSLATOR_H

#include <QJsonObject>
#include <QObject>
#include <QStringList>
#include <functional>
#include "services/settings_manager.h"

struct TranslationRequest {
    QStringList texts;
    QStringList context;  // What was said before, to understand the texts
    QString language;     // English name of the language to translate into
};

struct TranslationResult {
    // One for each text; empty if it already is in that language. Empty list on errors
    QStringList translations;
    QString error;
};

/**
 * Translates by asking a language model. All backends get the same prompt and
 * answer with the same JSON. Deleting a translator cancels its request.
 */
class Translator : public QObject {
    Q_OBJECT

public:
    using Callback = std::function<void(const TranslationResult&)>;

    explicit Translator(QObject* parent = nullptr) : QObject(parent) {}

    virtual void translate(const TranslationRequest& request, Callback callback) = 0;

    // For the backend chosen in the settings
    static Translator* create(QObject* parent);

protected:
    static QString instructions(const TranslationRequest& request);
    static QString input(const TranslationRequest& request);
    static QJsonObject answerSchema();
    static TranslationResult parseAnswer(const QJsonObject& answer, const TranslationRequest& request);
};

#endif // TRANSLATOR_H
