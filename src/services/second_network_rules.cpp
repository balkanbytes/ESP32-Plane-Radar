#include "services/second_network_rules.h"

#include <cstring>

namespace services::second_network {

namespace {

/** Copies text without leading/trailing ASCII spaces. False if it won't fit. */
bool copyTrimmed(const char* in, char* out, size_t out_size) {
  if (in == nullptr) {
    in = "";
  }
  while (*in == ' ' || *in == '\t') {
    ++in;
  }
  size_t len = strlen(in);
  while (len > 0 && (in[len - 1] == ' ' || in[len - 1] == '\t' || in[len - 1] == '\r' ||
                     in[len - 1] == '\n')) {
    --len;
  }
  if (len + 1 > out_size) {
    return false;
  }
  memcpy(out, in, len);
  out[len] = '\0';
  return true;
}

int rank(Seen s) {
  switch (s) {
    case Seen::kYes:
      return 0;
    case Seen::kUnknown:
      return 1;
    default:
      return 2;
  }
}

}  // namespace

ApplyResult applyFields(const Profile& old, const char* ssid_in, const char* pass_in,
                        const char* loc_in, LatLonParser parse, Profile* out) {
  ApplyResult r = {false, false, false, false};
  *out = old;

  Profile next = {};
  if (!copyTrimmed(ssid_in, next.ssid, sizeof(next.ssid))) {
    r.rejected = true;  // name longer than 32 bytes
    return r;
  }

  if (next.ssid[0] == '\0') {
    r.cleared = true;
    r.changed = old.ssid[0] != '\0' || old.pass[0] != '\0' || old.has_location;
    *out = next;
    return r;
  }

  const char* pass = pass_in != nullptr ? pass_in : "";
  if (pass[0] == '\0' && strcmp(next.ssid, old.ssid) == 0) {
    memcpy(next.pass, old.pass, sizeof(next.pass));
  } else {
    const size_t len = strlen(pass);
    if (len > kMaxPassLen || (len > 0 && len < kMinPassLen)) {
      r.rejected = true;
      return r;
    }
    memcpy(next.pass, pass, len + 1);
  }

  char loc[64];
  if (!copyTrimmed(loc_in, loc, sizeof(loc))) {
    loc[0] = 'x';  // too long to be coordinates: treat as unparseable
    loc[1] = '\0';
  }
  if (loc[0] == '\0') {
    next.has_location = false;
  } else {
    double lat = 0.0;
    double lon = 0.0;
    if (parse != nullptr && parse(loc, &lat, &lon)) {
      next.has_location = true;
      next.lat = lat;
      next.lon = lon;
    } else {
      r.location_rejected = true;
      next.has_location = old.has_location;
      next.lat = old.lat;
      next.lon = old.lon;
    }
  }
  if (!next.has_location) {
    next.lat = 0.0;
    next.lon = 0.0;
  }

  r.changed = strcmp(next.ssid, old.ssid) != 0 || strcmp(next.pass, old.pass) != 0 ||
              next.has_location != old.has_location ||
              (next.has_location && (next.lat != old.lat || next.lon != old.lon));
  *out = next;
  return r;
}

size_t planAttempts(bool has_home, bool has_second, Seen home_seen, Seen second_seen,
                    uint8_t full_tries, Attempt out[2]) {
  size_t n = 0;
  if (has_home) {
    out[n++] = {Network::kHome, home_seen == Seen::kNo ? uint8_t{1} : full_tries};
  }
  if (has_second) {
    out[n++] = {Network::kSecond, second_seen == Seen::kNo ? uint8_t{1} : full_tries};
  }
  if (n == 2 && rank(second_seen) < rank(home_seen)) {
    const Attempt first = out[0];
    out[0] = out[1];
    out[1] = first;
  }
  return n;
}

bool htmlEscape(const char* in, char* out, size_t out_size) {
  if (out_size == 0) {
    return false;
  }
  size_t used = 0;
  for (const char* p = in != nullptr ? in : ""; *p != '\0'; ++p) {
    const char* rep = nullptr;
    switch (*p) {
      case '&':
        rep = "&amp;";
        break;
      case '<':
        rep = "&lt;";
        break;
      case '>':
        rep = "&gt;";
        break;
      case '\'':
        rep = "&#39;";
        break;
      case '"':
        rep = "&quot;";
        break;
      default:
        break;
    }
    const size_t add = rep != nullptr ? strlen(rep) : 1;
    if (used + add + 1 > out_size) {
      out[0] = '\0';
      return false;
    }
    if (rep != nullptr) {
      memcpy(out + used, rep, add);
    } else {
      out[used] = *p;
    }
    used += add;
  }
  out[used] = '\0';
  return true;
}

}  // namespace services::second_network
