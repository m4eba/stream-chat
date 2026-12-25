#include "hy_mt_engine.h"
#include <QJsonArray>
#include <QRegularExpression>
#include <llama.h>
#include <algorithm>
#include <cmath>

namespace {

QStringList wordsOf(const QString& text)
{
    static const QRegularExpression separator(R"([^\p{L}\p{N}'’]+)");
    return text.toLower().split(separator, Qt::SkipEmptyParts);
}

// Share of the text's words that are also in its translation
double sharedWords(const QString& text, const QString& translation)
{
    const QStringList words = wordsOf(text);
    const QStringList translated = wordsOf(translation);
    const auto shared = std::count_if(words.begin(), words.end(),
                                      [&](const QString& word) { return translated.contains(word); });
    return double(shared) / std::max<qsizetype>(words.size(), 1);
}

QString numbered(QStringList lines)
{
    for (int i = 0; i < lines.size(); ++i) lines[i].prepend(QString("%1. ").arg(i + 1));
    return lines.join('\n');
}

}  // namespace

void HyMtEngine::ModelDeleter::operator()(llama_model* model) const { llama_model_free(model); }
void HyMtEngine::ContextDeleter::operator()(llama_context* context) const { llama_free(context); }
void HyMtEngine::BatchDeleter::operator()(llama_batch_ext* batch) const { llama_batch_ext_free(batch); }
void HyMtEngine::SamplerDeleter::operator()(llama_sampler* sampler) const { llama_sampler_free(sampler); }

HyMtEngine::HyMtEngine(const Options& options, EventHandler onEvent)
    : m_options(options)
    , m_onEvent(std::move(onEvent))
    , m_slots(SLOTS)
{
    llama_log_set(&ModelEngine::logProblems, nullptr);
    m_thread = std::thread(&HyMtEngine::run, this);
}

HyMtEngine::~HyMtEngine()
{
    {
        std::lock_guard lock(m_mutex);
        m_stopping = true;
    }
    m_requestArrived.notify_all();
    m_thread.join();
}

void HyMtEngine::handle(const Frames::Frame& frame)
{
    const QJsonObject message = frame.json();
    const qint64 id = message["id"].toInteger();
    std::lock_guard lock(m_mutex);

    if (message["command"] == "cancel") {
        m_requests.removeIf([id](const std::shared_ptr<Request>& request) {
            if (request->id != id) return false;
            request->cancelled = true;
            return true;
        });
    } else if (message["command"] == "translate") {
        auto request = std::make_shared<Request>();
        request->id = id;
        request->language = message["language"].toString();
        const QJsonArray texts = message["texts"].toArray();
        for (const QJsonValue& text : texts) request->texts.append(text.toString().simplified().left(MAX_TEXT));
        const QJsonArray context = message["context"].toArray();
        const QJsonArray contextTranslations = message["contextTranslations"].toArray();
        int size = 0;
        for (int i = int(context.size()) - 1; i >= 0; --i) {
            const QString text = context[i].toString().simplified();
            const QString translation = contextTranslations.at(i).toString().simplified();
            if (text.isEmpty() || translation.isEmpty()) continue;
            size += int(text.size() + translation.size());
            if (size > MAX_CONTEXT) break;
            request->context.prepend(text);
            request->contextTranslations.prepend(translation);
        }
        request->translations.resize(request->texts.size());
        if (request->texts.isEmpty()) {
            m_onEvent({{"event", "translated"}, {"id", id}, {"translations", QJsonArray()}});
            return;
        }
        m_requests.append(request);
        m_requestArrived.notify_all();
    }
}

ModelEngine::Work HyMtEngine::work()
{
    std::lock_guard lock(m_mutex);
    qint64 waiting = 0;
    for (const auto& request : m_requests) waiting += request->texts.size() - request->finished;
    return {m_workTime.milliseconds(), m_tokens, waiting};
}

bool HyMtEngine::load()
{
    const ggml_backend_dev_t device = m_options.gpu ? gpu() : nullptr;
    // With too little memory on the GPU, a part on the CPU is still faster than everything
    int gpuLayers = -1;
    for (const int layers : {ALL_LAYERS, 28, 24, 16, 8, 0})
        if (gpuLayers < 0 && (device || layers == 0) && load(layers > 0 ? device : nullptr, layers)) gpuLayers = layers;
    if (gpuLayers < 0) {
        m_onEvent({{"event", "error"}, {"message", "Can't load the translation model " + m_options.model}});
        return false;
    }
    m_onEvent({{"event", "ready"},
               {"device", gpuLayers > 0 ? QString::fromUtf8(ggml_backend_dev_description(device)) : QString("CPU")},
               {"gpuShare", std::min(1.0, double(gpuLayers) / llama_model_n_layer(m_model.get()))}});
    return true;
}

bool HyMtEngine::load(ggml_backend_dev_t device, int gpuLayers)
{
    m_batch.reset();
    m_context.reset();
    m_model.reset();
    llama_model_params modelParams = llama_model_default_params();
    ggml_backend_dev_t devices[] = {device, nullptr};
    modelParams.devices = devices;
    modelParams.n_gpu_layers = gpuLayers;
    m_model.reset(llama_model_load_from_file(m_options.model.toUtf8().constData(), modelParams));
    if (!m_model) return false;
    m_vocab = llama_model_get_vocab(m_model.get());

    llama_context_params params = llama_context_default_params();
    params.n_ctx = SLOTS * SLOT_TOKENS;
    params.n_batch = SLOTS * SLOT_TOKENS;
    // Saves 270 MB, on a small GPU the speech model needs them
    params.n_ubatch = 128;
    params.type_k = GGML_TYPE_Q8_0;
    params.type_v = GGML_TYPE_Q8_0;
    params.flash_attn_type = LLAMA_FLASH_ATTN_TYPE_ENABLED;
    params.n_seq_max = SLOTS;
    params.n_threads = m_options.threads;
    params.n_threads_batch = m_options.threads;
    m_context.reset(llama_init_from_model(m_model.get(), params));
    if (!m_context) return false;
    m_batch.reset(llama_batch_ext_init(m_context.get()));

    // The first use takes seconds on a GPU, which is better done before there is a text
    start(0, "Hi", 1);
    const bool works = m_batch && process();
    m_slots[0] = {};
    return works;
}

void HyMtEngine::run()
{
    if (!load()) return;

    while (!m_stopping) {
        if (!fillSlots()) {
            std::unique_lock lock(m_mutex);
            m_requestArrived.wait(lock, [this] { return m_stopping || !m_requests.isEmpty(); });
            continue;
        }
        m_workTime.begin();
        const bool works = process();
        for (int i = 0; works && i < SLOTS; ++i)
            if (m_slots[i].request) sample(i);
        m_workTime.end();
        if (!works) {
            m_onEvent({{"event", "error"}, {"message", "The translation model failed"}});
            return;
        }
    }
}

// False if there is nothing to do
bool HyMtEngine::fillSlots()
{
    bool working = false;
    for (int i = 0; i < SLOTS; ++i) {
        Slot& slot = m_slots[i];
        if (slot.request && slot.request->cancelled) slot = {};
        if (!slot.request) {
            slot.request = nextRequest();
            if (!slot.request) continue;
            slot.text = slot.request->started++;
            const QString text = textOf(slot);
            if (wordsOf(text).isEmpty()) {
                finish(i--, {});
                continue;
            }
            // The model's own prompt. It has another one for context, but then often translates that
            // too. With the translations that it has already written, it only adds the missing line.
            // Without the numbers, it sometimes translates the line before
            const auto prompt = [&slot](const QString& lines) {
                return QString("Translate the following text into %1. Note that you should only output the translated "
                               "result without any additional explanation:\n\n%2")
                    .arg(slot.request->language, lines);
            };
            slot.translation.clear();
            const int length = int(tokenize(text, false).size());
            const bool hasContext = !slot.request->context.isEmpty() && length <= MAX_TOKENS_WITH_CONTEXT;
            if (hasContext)
                start(i, prompt(numbered(slot.request->context + QStringList(text))), 32 + 3 * length,
                      numbered(slot.request->contextTranslations)
                          + QString("\n%1.").arg(slot.request->context.size() + 1));
            else
                start(i, prompt(text), 32 + 3 * length);
        }
        working = true;
    }
    return working;
}

// The one with the fewest texts: a caption shouldn't wait for a whole chat, nor be slowed down by it
std::shared_ptr<HyMtEngine::Request> HyMtEngine::nextRequest()
{
    std::lock_guard lock(m_mutex);
    std::shared_ptr<Request> next;
    for (const auto& request : m_requests)
        if (request->started < request->texts.size() && (!next || request->texts.size() < next->texts.size()))
            next = request;
    if (!next) return nullptr;
    for (const Slot& slot : m_slots)
        if (slot.request && slot.request->texts.size() < next->texts.size()) return nullptr;
    return next;
}

void HyMtEngine::start(int index, const QString& prompt, int maxTokens, const QString& answer)
{
    Slot& slot = m_slots[index];
    slot.tokens = tokenize("<｜hy_begin▁of▁sentence｜><｜hy_User｜>", true);
    std::vector<int> content = tokenize(prompt, false);
    if (content.size() > MAX_PROMPT) content.resize(MAX_PROMPT);  // Some scripts need several tokens for a character
    slot.tokens.insert(slot.tokens.end(), content.begin(), content.end());
    const std::vector<int> end = tokenize("<｜hy_Assistant｜>", true);
    slot.tokens.insert(slot.tokens.end(), end.begin(), end.end());
    const std::vector<int> begun = tokenize(answer, false);
    slot.tokens.insert(slot.tokens.end(), begun.begin(), begun.end());

    slot.position = 0;
    slot.tokensLeft = std::min(maxTokens, SLOT_TOKENS - int(slot.tokens.size()));
    slot.output.clear();
    llama_memory_seq_rm(llama_get_memory(m_context.get()), index, -1, -1);

    // As its authors recommend
    slot.sampler.reset(llama_sampler_chain_init(llama_sampler_chain_default_params()));
    llama_sampler* chain = slot.sampler.get();
    llama_sampler_chain_add(chain, llama_sampler_init_top_k(20));
    llama_sampler_chain_add(chain, llama_sampler_init_penalties(llama_vocab_n_tokens(m_vocab), 64, 1.05f, 0, 0));
    llama_sampler_chain_add(chain, llama_sampler_init_top_p(0.6f, 1));
    llama_sampler_chain_add(chain, llama_sampler_init_temp(0.7f));
    llama_sampler_chain_add(chain, llama_sampler_init_dist(1));
}

bool HyMtEngine::process()
{
    llama_batch_ext_clear(m_batch.get());
    for (int i = 0; i < SLOTS; ++i) {
        Slot& slot = m_slots[i];
        for (const int token : slot.tokens) {
            slot.batchIndex = llama_batch_ext_add_token(m_batch.get(), i, token);
            llama_batch_ext_set_pos(m_batch.get(), slot.batchIndex, &slot.position);
            ++slot.position;
        }
        if (!slot.tokens.empty()) llama_batch_ext_set_output_logits(m_batch.get(), slot.batchIndex, true);
        slot.tokens.clear();
    }
    return llama_process(m_context.get(), LLAMA_PROCESS_TYPE_DECODE, m_batch.get()) == 0;
}

void HyMtEngine::sample(int index)
{
    Slot& slot = m_slots[index];
    if (!slot.translation.isEmpty()) {
        finish(index, isProbably(slot.request->language, slot.batchIndex) ? QString() : slot.translation);
        return;
    }
    const llama_token token = llama_sampler_sample(slot.sampler.get(), m_context.get(), slot.batchIndex);
    if (llama_vocab_is_eog(m_vocab, token)) {
        checkTranslation(index);
    } else if (--slot.tokensLeft <= 0) {
        finish(index, {});  // It repeats itself
    } else {
        ++m_tokens;
        slot.output += piece(token);
        if (slot.output.trimmed().isEmpty()) slot.output.clear();
        // Texts are single lines, more would be about something else
        if (slot.output.contains('\n')) checkTranslation(index);
        else slot.tokens = {token};
    }
}

// Texts that already are in the language come back unchanged, but sometimes also in other words
void HyMtEngine::checkTranslation(int index)
{
    Slot& slot = m_slots[index];
    const QString translation = QString::fromUtf8(slot.output).simplified();
    const double shared = sharedWords(textOf(slot), translation);
    if (translation.isEmpty() || shared >= 0.6) return finish(index, {});
    if (shared == 0) return finish(index, translation);
    slot.translation = translation;
    start(index, "What language is the following text written in? Answer with the English name of the language "
                 "only.\n\n" + textOf(slot), 1);
}

void HyMtEngine::finish(int index, const QString& translation)
{
    const auto request = std::exchange(m_slots[index].request, nullptr);
    request->translations[m_slots[index].text] = translation;
    if (++request->finished < request->texts.size() || request->cancelled) return;
    {
        std::lock_guard lock(m_mutex);
        m_requests.removeOne(request);
    }
    m_onEvent({{"event", "translated"}, {"id", request->id},
               {"translations", QJsonArray::fromStringList(request->translations)}});
}

// Whether the model is about to answer with this language
bool HyMtEngine::isProbably(const QString& language, int batchIndex) const
{
    const float* logits = llama_get_logits_ith(m_context.get(), batchIndex);
    const int count = llama_vocab_n_tokens(m_vocab);
    const float highest = *std::max_element(logits, logits + count);
    double sum = 0;
    for (int i = 0; i < count; ++i) sum += std::exp(double(logits[i] - highest));

    double matching = 0;
    for (int length = 1; length <= language.size(); ++length) {
        const std::vector<int> tokens = tokenize(language.left(length), false);
        if (tokens.size() == 1) matching += std::exp(double(logits[tokens[0]] - highest));
    }
    return matching / sum >= 0.5;
}

// Special: understands control tokens, which must never happen with texts of others
std::vector<int> HyMtEngine::tokenize(const QString& text, bool special) const
{
    const QByteArray utf8 = text.toUtf8();
    std::vector<int> tokens(utf8.size() + 1);
    const int count = llama_tokenize(m_vocab, utf8.constData(), int(utf8.size()), tokens.data(), int(tokens.size()),
                                     false, special);
    tokens.resize(std::max(count, 0));
    return tokens;
}

QByteArray HyMtEngine::piece(int token) const
{
    char buffer[256];
    const int length = llama_token_to_piece(m_vocab, token, buffer, sizeof(buffer), 0, false);
    return QByteArray(buffer, std::max(length, 0));
}
