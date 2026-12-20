#ifndef HY_MT_ENGINE_H
#define HY_MT_ENGINE_H

#include <QList>
#include <QStringList>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>
#include "local_models/model_server_main.h"

struct llama_batch_ext;
struct llama_context;
struct llama_model;
struct llama_sampler;
struct llama_vocab;

/**
 * Translates with Tencent's Hy-MT3, in its own thread. The model was trained on
 * single texts, so every text is a prompt of its own; some are done at once.
 */
class HyMtEngine final : public ModelEngine {
public:
    HyMtEngine(const Options& options, EventHandler onEvent);
    ~HyMtEngine() override;

    void handle(const Frames::Frame& frame) override;
    Work work() override;

private:
    struct Request {
        qint64 id = 0;
        QString language;
        QStringList texts;
        QStringList context;  // Without those that have no translation
        QStringList contextTranslations;
        QStringList translations;
        int started = 0;
        std::atomic<int> finished{0};
        std::atomic<bool> cancelled{false};
    };
    struct ModelDeleter { void operator()(llama_model* model) const; };
    struct ContextDeleter { void operator()(llama_context* context) const; };
    struct BatchDeleter { void operator()(llama_batch_ext* batch) const; };
    struct SamplerDeleter { void operator()(llama_sampler* sampler) const; };
    // Works on one text
    struct Slot {
        std::shared_ptr<Request> request;  // Null if it is free
        int text = 0;
        QString translation;         // Set while it asks for the language of the text
        std::vector<int> tokens;     // To process next
        int position = 0;
        int tokensLeft = 0;
        QByteArray output;
        int batchIndex = 0;
        std::unique_ptr<llama_sampler, SamplerDeleter> sampler;
    };

    void run();
    bool load();
    bool load(ggml_backend_dev_t device, int gpuLayers);
    bool fillSlots();
    std::shared_ptr<Request> nextRequest();
    bool process();
    // Answer: how it begins, the model continues it
    void start(int slot, const QString& prompt, int maxTokens, const QString& answer = {});
    void sample(int slot);
    void checkTranslation(int slot);
    void finish(int slot, const QString& translation);
    bool isProbably(const QString& language, int batchIndex) const;

    QString textOf(const Slot& slot) const { return slot.request->texts[slot.text]; }
    std::vector<int> tokenize(const QString& text, bool special) const;
    QByteArray piece(int token) const;

    static constexpr int ALL_LAYERS = 999;
    static constexpr int SLOTS = 4;
    static constexpr int SLOT_TOKENS = 768;
    static constexpr size_t MAX_PROMPT = 550;
    static constexpr int MAX_TEXT = 500;     // Characters
    static constexpr int MAX_TOKENS_WITH_CONTEXT = 120;  // Of a text, so that everything fits
    static constexpr int MAX_CONTEXT = 400;  // With its translations

    const Options m_options;
    const EventHandler m_onEvent;

    std::unique_ptr<llama_model, ModelDeleter> m_model;
    std::unique_ptr<llama_context, ContextDeleter> m_context;
    std::unique_ptr<llama_batch_ext, BatchDeleter> m_batch;
    const llama_vocab* m_vocab = nullptr;
    std::vector<Slot> m_slots;

    std::mutex m_mutex;  // For m_requests
    std::condition_variable m_requestArrived;
    QList<std::shared_ptr<Request>> m_requests;
    std::atomic<bool> m_stopping{false};
    std::thread m_thread;
    WorkTime m_workTime;
    std::atomic<qint64> m_tokens{0};  // That it wrote
};

#endif // HY_MT_ENGINE_H
