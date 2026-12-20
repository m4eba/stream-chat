#ifndef API_TRANSLATORS_H
#define API_TRANSLATORS_H

#include <QNetworkRequest>
#include <QPointer>
#include <QUrl>
#include "service_translator.h"

class QNetworkReply;

// Sends the request over HTTP; the providers differ only in its format
class ApiTranslator : public ServiceTranslator {
    Q_OBJECT

public:
    ~ApiTranslator() override;
    void translate(const TranslationRequest& request, Callback callback) override;

protected:
    ApiTranslator(const QString& name, const QString& apiKey, const QString& model, const QUrl& url, QObject* parent);

    virtual void prepare(QNetworkRequest& request) const = 0;
    virtual QJsonObject body(const TranslationRequest& request) const = 0;
    // The model's answer as text, or an error
    virtual QString answer(const QJsonObject& response, QString& error) const = 0;

    const QString m_name;
    const QString m_apiKey;
    const QString m_model;
    const QUrl m_url;

private:
    TranslationResult read(QNetworkReply* reply, const TranslationRequest& request) const;

    QPointer<QNetworkReply> m_reply;
};

class OpenAiTranslator : public ApiTranslator {
    Q_OBJECT

public:
    OpenAiTranslator(const QString& apiKey, const QString& model, QObject* parent = nullptr,
                     const QUrl& url = QUrl("https://api.openai.com/v1/responses"));

protected:
    void prepare(QNetworkRequest& request) const override;
    QJsonObject body(const TranslationRequest& request) const override;
    QString answer(const QJsonObject& response, QString& error) const override;
};

class ClaudeTranslator : public ApiTranslator {
    Q_OBJECT

public:
    ClaudeTranslator(const QString& apiKey, const QString& model, QObject* parent = nullptr,
                     const QUrl& url = QUrl("https://api.anthropic.com/v1/messages"));

protected:
    void prepare(QNetworkRequest& request) const override;
    QJsonObject body(const TranslationRequest& request) const override;
    QString answer(const QJsonObject& response, QString& error) const override;

private:
    bool hasRefusalFallback() const;
};

#endif // API_TRANSLATORS_H
