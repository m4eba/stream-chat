#ifndef SERVICE_ENGINE_H
#define SERVICE_ENGINE_H

#include <QHash>
#include "local_models/model_server_main.h"
#include "service_translator.h"

// Translates with a service on the internet, or a program that uses one
class ServiceEngine final : public ModelEngine {
public:
    ServiceEngine(const Options& options, EventHandler onEvent);
    ~ServiceEngine() override;

    void handle(const Frames::Frame& frame) override;
    Work work() override;

private:
    struct Request {
        ServiceTranslator* translator = nullptr;
        qint64 texts = 0;
    };

    void translate(qint64 id, const QJsonObject& message);
    Request take(qint64 id);

    const Options m_options;
    const EventHandler m_onEvent;
    QHash<qint64, Request> m_requests;
    WorkTime m_workTime;  // While there are requests
    qint64 m_tokens = 0;
};

#endif // SERVICE_ENGINE_H
