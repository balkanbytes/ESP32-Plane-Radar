#pragma once

#include <ArduinoJson.h>

namespace services::http {

/** Hook run while waiting on the network (e.g. to service a web portal). */
using PollFn = void (*)();
void setPollFn(PollFn fn);

/** getJson() result when the HTTP status was fine but the body didn't parse. */
constexpr int kJsonParseError = -1000;

/** A response body, chunked framing already removed. Shaped like the custom
 *  inputs ArduinoJson reads from. */
class BodyStream {
 public:
  virtual ~BodyStream() = default;
  /** Next byte, or -1 when the body has ended. */
  virtual int read() = 0;
  virtual size_t readBytes(char* buf, size_t length) = 0;
};

/** Consumes a body; returns false if it couldn't make sense of it. */
using BodyParser = bool (*)(BodyStream& body, void* ctx);

/**
 * HTTPS GET `url` and hand the body to `parser` while the connection is open.
 * Returns the HTTP status (> 0), a negative HTTPClient error, or
 * kJsonParseError if the parser returned false. The parser only runs on 200.
 */
int getStream(const char* url, BodyParser parser, void* ctx);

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
