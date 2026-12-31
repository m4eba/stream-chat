#ifndef TRANSLATION_QUEUE_H
#define TRANSLATION_QUEUE_H

#include <QList>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include "translation_client.h"

/**
 * Collects texts and translates them together. While a request is running, others
 * start only for full batches, so that a slow backend first makes the requests larger.
 */
class TranslationQueue : public QObject {
    Q_OBJECT

public:
    using TranslatorFactory = std::function<Translator*(QObject* parent)>;

    struct Limits {
        int delay = 0;         // Milliseconds to wait for more texts
        int batch = 20;        // Texts in one request
        int waiting = 60;      // The oldest of more texts fail
        int context = 0;       // Earlier texts sent along
        int parallel = 1;      // Requests at the same time. With more, the context can be out of order
    };

    explicit TranslationQueue(const Limits& limits, QObject* parent = nullptr,
                              TranslatorFactory factory = &ServerTranslator::create);

    void add(const QString& id, const QString& text);
    void clear();

signals:
    // An empty translation means that the text already is in the language
    void translated(const QString& id, const QString& translation, const QString& language);
    void failed(const QStringList& ids, const QString& error);

private:
    struct Item {
        QString id;
        QString text;
    };

    void schedule();
    void sendNext();
    void finish(Translator* translator, const QList<Item>& batch, const QString& language, int failures,
                const TranslationResult& result);

    static constexpr int FIRST_RETRY_DELAY = 5 * 1000;
    static constexpr int MAX_RETRY_DELAY = 60 * 1000;

    const Limits m_limits;
    const TranslatorFactory m_factory;
    QList<Item> m_waiting;
    QStringList m_context;
    QStringList m_contextTranslations;
    QString m_contextLanguage;
    QTimer m_timer;
    QList<Translator*> m_translators;  // One for each running request
    int m_retryDelay = 0;              // Grows while requests fail
    int m_failures = 0;                // Tells which requests were sent before the last failure
};

#endif // TRANSLATION_QUEUE_H
