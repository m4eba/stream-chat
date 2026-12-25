#ifndef TRANSLATOR_H
#define TRANSLATOR_H

#include <QObject>
#include <QStringList>
#include <functional>

struct TranslationRequest {
    QStringList texts;
    QStringList context;  // What was said before, to understand the texts
    QString language;     // English name of the language to translate into
    QStringList contextTranslations = {};  // One for each context, empty if there is none
};

struct TranslationResult {
    // One for each text; empty if it already is in that language. Empty list on errors
    QStringList translations;
    QString error;
    qint64 tokens = 0;  // That the model wrote, 0 if it isn't known
};

// Translates with a language model. Deleting a translator cancels its request
class Translator : public QObject {
public:
    using Callback = std::function<void(const TranslationResult&)>;

    using QObject::QObject;

    virtual void translate(const TranslationRequest& request, Callback callback) = 0;
};

#endif // TRANSLATOR_H
