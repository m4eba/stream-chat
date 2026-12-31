#include "translation_queue.h"
#include "services/settings_manager.h"

TranslationQueue::TranslationQueue(const Limits& limits, QObject* parent, TranslatorFactory factory)
    : QObject(parent)
    , m_limits(limits)
    , m_factory(std::move(factory))
{
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &TranslationQueue::sendNext);

    // New settings may fix what failed before
    connect(SettingsManager::instance(), &SettingsManager::settingsChanged, this, [this] {
        if (m_retryDelay == 0) return;
        m_retryDelay = 0;
        m_timer.stop();
        schedule();
    });
}

void TranslationQueue::add(const QString& id, const QString& text)
{
    m_waiting.append({id, text});
    schedule();

    QStringList skipped;
    while (m_waiting.size() > m_limits.waiting) skipped.append(m_waiting.takeFirst().id);
    if (!skipped.isEmpty()) emit failed(skipped, "The translation can't keep up, skipping some texts");
}

void TranslationQueue::clear()
{
    m_timer.stop();
    m_waiting.clear();
    m_context.clear();
    m_contextTranslations.clear();
    qDeleteAll(std::exchange(m_translators, {}));
}

void TranslationQueue::schedule()
{
    const bool isFull = m_waiting.size() >= m_limits.batch;
    if (m_waiting.isEmpty() || m_translators.size() >= m_limits.parallel) return;
    if (!m_translators.isEmpty() && (!isFull || m_retryDelay > 0)) return;

    if (isFull && m_retryDelay == 0) m_timer.start(0);
    else if (!m_timer.isActive()) m_timer.start(m_limits.delay);
}

void TranslationQueue::sendNext()
{
    if (m_waiting.isEmpty() || m_translators.size() >= m_limits.parallel) return;

    const QList<Item> batch = m_waiting.mid(0, m_limits.batch);
    m_waiting.remove(0, batch.size());

    TranslationRequest request;
    request.language = SettingsManager::instance()->translationLanguage();
    if (std::exchange(m_contextLanguage, request.language) != request.language) m_contextTranslations.fill({});
    request.context = m_context;
    request.contextTranslations = m_contextTranslations;
    for (const Item& item : batch) request.texts.append(item.text);

    Translator* translator = m_factory(this);
    m_translators.append(translator);
    translator->translate(request, [this, translator, batch, language = request.language](const TranslationResult& result) {
        finish(translator, batch, language, result);
    });
    schedule();
}

void TranslationQueue::finish(Translator* translator, const QList<Item>& batch, const QString& language,
                              const TranslationResult& result)
{
    translator->deleteLater();  // It is calling this
    m_translators.removeOne(translator);

    for (int i = 0; i < batch.size(); ++i) {
        m_context.append(batch[i].text);
        m_contextTranslations.append(result.translations.value(i));
    }
    const qsizetype tooMany = qMax(0, m_context.size() - m_limits.context);
    m_context.remove(0, tooMany);
    m_contextTranslations.remove(0, tooMany);

    if (result.error.isEmpty()) {
        m_retryDelay = 0;
        m_timer.stop();
        schedule();
    } else {
        // Requests that fail together count once
        if (m_retryDelay == 0 || !m_timer.isActive()) {
            m_retryDelay = qBound(FIRST_RETRY_DELAY, 2 * m_retryDelay, MAX_RETRY_DELAY);
            m_timer.start(m_retryDelay);
        }
        QStringList ids;
        for (const Item& item : batch) ids.append(item.id);
        emit failed(ids, result.error);
        return;
    }
    for (int i = 0; i < batch.size(); ++i) emit translated(batch[i].id, result.translations[i], language);
}
