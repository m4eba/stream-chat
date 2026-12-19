#include "local_models/model_server_main.h"
#include "recognizer.h"

int main(int argc, char* argv[])
{
    return runModelServer(argc, argv, "Speech recognition server for StreamChat", &Recognizer::create);
}
