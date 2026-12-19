#ifndef SERVICE_TRANSLATOR_H
#define SERVICE_TRANSLATOR_H

#include <QJsonObject>
#include "translation/translator.h"

/**
 * Translates by asking the model of a service. They all get the same prompt and
 * answer with the same JSON.
 */
class ServiceTranslator : public Translator {
public:
    // Service: openai, claude, codex or claude-code. Null for others
    static ServiceTranslator* create(const QString& service, const QString& model, const QString& apiKey);

protected:
    using Translator::Translator;

    static QString instructions(const TranslationRequest& request);
    static QString input(const TranslationRequest& request);
    static QJsonObject answerSchema();
    static TranslationResult parseAnswer(const QJsonObject& answer, const TranslationRequest& request);
};

#endif // SERVICE_TRANSLATOR_H
