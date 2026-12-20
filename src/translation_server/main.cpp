#include "local_models/model_server_main.h"
#include "service_engine.h"
#ifdef HAVE_LOCAL_MODELS
#include "hy_mt_engine.h"
#endif

int main(int argc, char* argv[])
{
    return runModelServer(argc, argv, "Translation server for StreamChat",
                          [](const ModelEngine::Options& options,
                             ModelEngine::EventHandler onEvent) -> std::unique_ptr<ModelEngine> {
        if (!options.service.isEmpty()) return std::make_unique<ServiceEngine>(options, std::move(onEvent));
#ifdef HAVE_LOCAL_MODELS
        return std::make_unique<HyMtEngine>(options, std::move(onEvent));
#else
        onEvent({{"event", "error"}, {"message", "This StreamChat was built without Hy-MT3"}});
        return nullptr;
#endif
    });
}
