#ifndef TRANSLATION_CLIENT_H
#define TRANSLATION_CLIENT_H

#include <QHash>
#include <QPointer>
#include <QSet>
#include "local_models/model_server.h"
#include "translator.h"

/**
 * Talks to the translation server (src/translation_server), which runs while there
 * is something to translate, or may be soon, and uses the model or service chosen in the settings.
 * The protocol is in translation_server/translation_protocol.h.
 */
class TranslationClient : public QObject {
    Q_OBJECT

public:
    static TranslationClient* instance();
    // Stops the server. Must run before QApplication is destroyed
    static void shutdown();
    // Why the service chosen in the settings can't translate texts, empty if nothing is missing
    static QString problem();

    // Returns the request's id. The callback isn't called before this returns
    qint64 translate(const TranslationRequest& request, Translator::Callback callback);
    void cancel(qint64 id);
    // Doesn't stop the server while somebody wants this, because loading a model takes seconds
    void keepLoaded(const QObject* user, bool keep);

    ModelServer& server() { return m_server; }

private:
    struct Pending {
        TranslationRequest request;
        Translator::Callback callback;
        qint64 sent = 0;  // ModelStats::now()
    };

    TranslationClient();
    void send(qint64 id);
    void onEvent(const QJsonObject& event);
    void onFailed(const QString& error);
    void updateNeeded();

    static TranslationClient* s_instance;

    ModelServer m_server;
    QHash<qint64, Pending> m_requests;
    QSet<const QObject*> m_users;  // That want it to stay loaded
    qint64 m_lastId = 0;
};

class ServerTranslator : public Translator {
    Q_OBJECT

public:
    ServerTranslator(TranslationClient* server, QObject* parent);
    ~ServerTranslator() override;
    static Translator* create(QObject* parent);

    void translate(const TranslationRequest& request, Callback callback) override;

private:
    QPointer<TranslationClient> m_server;
    qint64 m_request = 0;
};

#endif // TRANSLATION_CLIENT_H
