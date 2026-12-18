#pragma once

#include <ArduinoJson.h>

namespace services::http {

/** Hook run while waiting on the network (e.g. to service a web portal). */
using PollFn = void (*)();
void setPollFn(PollFn fn);

/** getJson() result when the HTTP status was fine but the body didn't parse. */
constexpr int kJsonParseError = -1000;

/**
 * HTTPS GET `url` and parse the JSON body through `filter` into `doc`, without
 * buffering the whole response (chunked bodies are decoded on the fly).
 *
 * Returns the HTTP status code (> 0) or a negative HTTPClient error. On 200
 * the body has been parsed into `doc`; kJsonParseError if it didn't parse.
 * For other statuses `doc` is left empty and the body is skipped.
 * The certificate is not verified (same as the ADS-B fetch).
 */
int getJson(const char* url, const JsonDocument& filter, JsonDocument& doc);

}  // namespace services::http
