#include "services/https_json.h"

#include <HTTPClient.h>
#include <WiFi.h>  // WiFiClient (no longer pulled in by HTTPClient on core 3.x)
#include <WiFiClientSecure.h>

#include "services/http_body_framing.h"

namespace services::http {

namespace {

constexpr int kConnectTimeoutMs = 5000;  // TLS handshake needs room
constexpr unsigned long kRequestTimeoutMs = 6000;
/** The core's default TLS handshake timeout is 120 s: one stalled server
 *  would hold up the fetch task (and so the radar) for two minutes. */
constexpr unsigned long kHandshakeTimeoutS = 8;

PollFn s_poll_fn = nullptr;

void pollNetwork() {
  if (s_poll_fn != nullptr) {
    s_poll_fn();
  }
}

int performGetWithPoll(HTTPClient& http) {
  http.setConnectTimeout(kConnectTimeoutMs);
  const unsigned long deadline = millis() + kRequestTimeoutMs;
  while (millis() < deadline) {
    pollNetwork();
    const int code = http.GET();
    if (code > 0) {
      return code;
    }
    if (code != HTTPC_ERROR_CONNECTION_REFUSED &&
        code != HTTPC_ERROR_NOT_CONNECTED) {
      return code;
    }
    delay(5);
  }
  return HTTPC_ERROR_READ_TIMEOUT;
}

/**
 * Pumps the socket one byte at a time, in blocks, without buffering the whole
 * response.
 *
 * Each refill runs the network poll callback, which is why HTTPClient's own
 * body readers (getString/writeToStream) can't be used here -- they block
 * without giving the fetch task a chance to poll. That also means they can't
 * de-chunk for us, so the wire image comes out raw and BodyFramer unwraps it.
 *
 * Where the body ends is BodyFramer's business, not this class's: it stops
 * pulling at the right byte. Reading a little past that point into buffer_ is
 * harmless while the connection is torn down after every fetch.
 */
class PollingSocketSource {
 public:
  PollingSocketSource(HTTPClient& http, WiFiClient& stream,
                      unsigned long deadline)
      : http_(&http), stream_(&stream), deadline_(deadline) {}

  /** Next raw byte, or -1 once the socket closes or the deadline passes. */
  int read() {
    if (pos_ >= len_ && !refill()) {
      return -1;
    }
    return static_cast<unsigned char>(buffer_[pos_++]);
  }

 private:
  bool refill() {
    pos_ = 0;
    len_ = 0;
    while (millis() < deadline_) {
      pollNetwork();
      const int available = stream_->available();
      if (available > 0) {
        const int to_read = available > static_cast<int>(sizeof(buffer_))
                                ? static_cast<int>(sizeof(buffer_))
                                : available;
        const int read_bytes = stream_->readBytes(buffer_, to_read);
        if (read_bytes > 0) {
          len_ = static_cast<size_t>(read_bytes);
          return true;
        }
      }
      if (!http_->connected() && stream_->available() <= 0) {
        break;  // server closed and the socket is drained
      }
      delay(1);
    }
    return false;
  }

  HTTPClient* http_;
  WiFiClient* stream_;
  unsigned long deadline_;
  char buffer_[512];
  size_t pos_ = 0;
  size_t len_ = 0;
};

using BodyReader = BodyFramer<PollingSocketSource>;

}  // namespace

void setPollFn(PollFn fn) { s_poll_fn = fn; }

namespace {

/** BodyStream over the framer, so parsers don't see the template. */
class FramedBody : public BodyStream {
 public:
  explicit FramedBody(BodyReader& r) : r_(r) {}
  int read() override { return r_.read(); }
  size_t readBytes(char* buf, size_t length) override {
    return r_.readBytes(buf, length);
  }

 private:
  BodyReader& r_;
};

}  // namespace

int getStream(const char* url, BodyParser parser, void* ctx) {
  WiFiClientSecure client;
  client.setInsecure();
  client.setHandshakeTimeout(kHandshakeTimeoutS);

  HTTPClient http;
  if (!http.begin(client, url)) {
    Serial.println("https: http.begin failed");
    return HTTPC_ERROR_CONNECTION_REFUSED;
  }

  // HTTPClient only records Transfer-Encoding in the collected headers when
  // it is asked for up front; _transferEncoding itself is private.
  static const char* kWantedHeaders[] = {"Transfer-Encoding"};
  http.collectHeaders(kWantedHeaders, 1);

  http.setTimeout(kRequestTimeoutMs);
  const int code = performGetWithPoll(http);
  if (code != HTTP_CODE_OK) {
    http.end();
    return code;
  }

  WiFiClient* stream = http.getStreamPtr();
  if (stream == nullptr) {
    Serial.println("https: no response stream");
    http.end();
    return HTTPC_ERROR_NO_STREAM;
  }

  // On HTTP/1.1 the CDN answers with Transfer-Encoding: chunked, and
  // getStreamPtr() hands back the raw socket -- chunk sizes and all. BodyFramer
  // strips that framing back off.
  const BodyFraming framing =
      http.header("Transfer-Encoding").equalsIgnoreCase("chunked")
          ? BodyFraming::kChunked
          : BodyFraming::kIdentity;

  PollingSocketSource source(http, *stream, millis() + kRequestTimeoutMs);
  BodyReader body(source, framing, http.getSize());
  FramedBody framed(body);
  const bool ok = parser(framed, ctx);
  // Read off whatever the parser stopped short of, so the socket sits at the
  // end of the message.
  body.drain();
  http.end();
  if (!ok) {
    if (body.framingError()) {
      Serial.println("https: malformed chunked body");
    } else if (body.bytesRead() == 0) {
      Serial.println("https: empty response");
    }
    return kJsonParseError;
  }
  return HTTP_CODE_OK;
}

namespace {

struct JsonParseCtx {
  const JsonDocument* filter;
  JsonDocument* doc;
};

bool parseWholeJson(BodyStream& body, void* p) {
  auto* c = static_cast<JsonParseCtx*>(p);
  const DeserializationError err =
      deserializeJson(*c->doc, body, DeserializationOption::Filter(*c->filter));
  if (err) {
    Serial.printf("https: JSON parse error: %s\n", err.c_str());
    return false;
  }
  return true;
}

}  // namespace

int getJson(const char* url, const JsonDocument& filter, JsonDocument& doc) {
  doc.clear();
  JsonParseCtx ctx{&filter, &doc};
  return getStream(url, parseWholeJson, &ctx);
}

}  // namespace services::http
