#include "input_translator.h"
#include <algorithm>

InputTranslator::InputTranslator(QObject* parent, TranslatorFactory factory)
    : QObject(parent)
    , m_factory(std::move(factory))
{
    m_timer.setSingleShot(true);
    m_timer.setInterval(TYPING_PAUSE);
    connect(&m_timer, &QTimer::timeout, this, &InputTranslator::translateNow);
}

InputTranslator::Parts InputTranslator::split(const QString& message, const KeptWord& isKept)
{
    if (message.startsWith('/') || message.startsWith('!')) return {message, {}, {}};  // Commands
    const auto isText = [&isKept](const QString& word) {
        const bool hasLetter = std::any_of(word.cbegin(), word.cend(), [](QChar c) { return c.isLetter(); });
        return hasLetter && !word.startsWith('@') && !word.startsWith("http://") && !word.startsWith("https://")
            && !isKept(word);
    };
    const QStringList words = message.split(' ');
    const auto first = std::find_if(words.begin(), words.end(), isText);
    if (first == words.end()) return {message, {}, {}};
    const auto last = std::find_if(words.rbegin(), words.rend(), isText).base();

    const auto join = [&words](auto from, auto to) {
        return words.mid(from - words.begin(), to - from).join(' ');
    };
    return {first == words.begin() ? QString() : join(words.begin(), first) + ' ', join(first, last),
            last == words.end() ? QString() : ' ' + join(last, words.end())};
}

void InputTranslator::setMessage(const QString& message, const QString& language, const KeptWord& isKept)
{
    if (message == m_message && language == m_language && m_state != State::Empty) return;
    if (message.isEmpty() || language.isEmpty()) return clear();
    cancel();
    m_message = message;
    m_language = language;
    m_parts = split(message, isKept);
    if (m_parts.text.isEmpty()) {
        m_translation = message;
        return setState(State::Ready);
    }
    m_timer.start();
    setState(State::Waiting);
}

void InputTranslator::translateNow()
{
    if (m_state == State::Failed) setState(State::Waiting);
    if (m_state != State::Waiting || m_translator) return;
    m_timer.stop();
    m_translator = m_factory(this);
    m_translator->translate({{m_parts.text}, {}, m_language},
                            [this](const TranslationResult& result) { finish(result); });
}

void InputTranslator::finish(const TranslationResult& result)
{
    m_translator->deleteLater();  // It is calling this
    m_translator = nullptr;
    m_error = result.error;
    if (!m_error.isEmpty()) return setState(State::Failed);
    const QString translation = result.translations.value(0);
    // Empty: it already is in that language
    m_translation = m_parts.before + (translation.isEmpty() ? m_parts.text : translation) + m_parts.after;
    setState(State::Ready);
}

void InputTranslator::clear()
{
    cancel();
    m_message.clear();
    m_translation.clear();
    if (m_state != State::Empty) setState(State::Empty);
}

void InputTranslator::cancel()
{
    m_timer.stop();
    delete std::exchange(m_translator, nullptr);
    m_error.clear();
}

void InputTranslator::setState(State state)
{
    m_state = state;
    emit changed();
}
