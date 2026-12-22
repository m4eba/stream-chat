#ifndef TRANSLATION_MODELS_H
#define TRANSLATION_MODELS_H

#include <QUrl>
#include "services/settings_manager.h"

class QNetworkRequest;

/**
 * Asks the translation services which models they have, so that new ones can be chosen
 * without a new version of this app. The settings remember the answer.
 */
class TranslationModels : public QObject {
    Q_OBJECT

public:
    explicit TranslationModels(QObject* parent = nullptr,
                               const QUrl& openAiUrl = QUrl("https://api.openai.com/v1/models"),
                               const QUrl& claudeUrl = QUrl("https://api.anthropic.com/v1/models?limit=1000"));

    // Does nothing for services without a list or key. An empty key means that of the environment
    void update(TranslationBackend backend, const QString& apiKey);

signals:
    void updated(TranslationBackend backend);

private:
    void request(TranslationBackend backend, QNetworkRequest request);
    void askCodex();
    void read(TranslationBackend backend, const QByteArray& answer);

    const QUrl m_openAiUrl;
    const QUrl m_claudeUrl;
};

#endif // TRANSLATION_MODELS_H
