#ifndef TRANSLATION_PROTOCOL_H
#define TRANSLATION_PROTOCOL_H

#include "local_models/frames.h"

/**
 * Messages between StreamChat and its translation server, all of them Json frames.
 * The server was told when it was started which model or service to use, and the
 * API key. Requests don't depend on it.
 *
 * To the server:
 *   {"command": "translate", "id": 1, "language": "English", "texts": ["...", "..."],
 *    "context": ["..."],                        What was said before, isn't translated again
 *    "contextTranslations": ["..."]}            One for each of them, empty if there is none
 *   {"command": "cancel", "id": 1}
 * From the server, besides those in frames.h:
 *   {"event": "translated", "id": 1,
 *    "translations": ["...", ""],               One for each text, empty if it already is in the language
 *    "error": "..."}                            Only if it failed, for example without an API key
 */

#endif // TRANSLATION_PROTOCOL_H
