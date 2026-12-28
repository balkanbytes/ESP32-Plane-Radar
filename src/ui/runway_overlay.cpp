#include "ui/runway_overlay.h"

#include <lgfx/v1/lgfx_fonts.hpp>

#include <algorithm>
#include <bitset>
#include <cmath>
#include <cstdlib>

#include "data/large_airports.h"
#include "hardware/display_font.h"
#include "services/radar_location.h"
#include "ui/radar_range.h"
#include "ui/radar_theme.h"

namespace ui::runway {
namespace {

constexpr float kKmPerDeg = 111.0f;
constexpr float kDegToRad = 3.14159265f / 180.0f;
/** Labeled airports per frame (Boston at the widest range has a handful). */
constexpr size_t kMaxAirportLabels = 16;

/** Airport label boxes drawn this frame (aircraft tags steer around them). */
LabelBox s_label_boxes[kMaxAirportLabels];
size_t s_label_box_count = 0;

// One bit per airport (bool arrays were 2.3 KB of RAM).
std::bitset<data::large_airports::kAirportCount> s_in_range;

/** Runways whose airport is within range of the center. Checking all 1,156
 *  airports costs a cosf and sqrtf each, which is slow on the C3 (no FPU) at
 *  several frames a second, so it's redone only when the center or range
 *  changes. Same order as the table, so labels come out the same. */
constexpr size_t kMaxNearRunways = 96;
struct NearRunways {
  bool valid = false;
  double lat = 0.0;
  double lon = 0.0;
  float radius_km = 0.0f;
  uint16_t count = 0;
  uint16_t idx[kMaxNearRunways];
};
NearRunways s_near;
std::bitset<data::large_airports::kAirportCount> s_label_pending;

bool s_runway_label_ready = false;
bool s_runway_label_use_vlw = false;
float s_runway_label_vlw_size = 0.38f;
const lgfx::GFXfont* s_runway_label_gfx = &fonts::FreeSansBold12pt7b;

int measureVlwHeight(lgfx::LGFXBase& gfx, float size) {
  gfx.setTextSize(size);
  return gfx.fontHeight();
}

float findVlwSizeForHeight(lgfx::LGFXBase& gfx, int target_px) {
  float lo = 0.2f;
  float hi = 1.2f;
  for (int i = 0; i < 14; ++i) {
    const float mid = (lo + hi) * 0.5f;
    if (measureVlwHeight(gfx, mid) < target_px) {
      lo = mid;
    } else {
      hi = mid;
    }
  }
  return hi;
}

void initRunwayLabelStyle(lgfx::LGFXBase& gfx) {
  if (s_runway_label_ready) {
    return;
  }

  const int target = radar::kRunwayLabelHeightPx;
  if (displayFontIsSmooth()) {
    s_runway_label_use_vlw = true;
    s_runway_label_vlw_size = findVlwSizeForHeight(gfx, target);
  } else {
    s_runway_label_gfx = &fonts::FreeSansBold12pt7b;
    s_runway_label_use_vlw = false;
  }
  s_runway_label_ready = true;
}

void applyRunwayLabelStyle(lgfx::LGFXBase& gfx) {
  if (s_runway_label_use_vlw) {
    displayFontSetSmoothSize(gfx, s_runway_label_vlw_size);
  } else {
    displayFontSetBitmap(gfx, s_runway_label_gfx);
  }
}

float e7ToDeg(int32_t e7) { return static_cast<float>(e7) * 1e-7f; }

void offsetKmFromCenter(float lat, float lon, float* dx_km, float* dy_km,
                        float* dist_km) {
  // Longitude degrees shrink toward the poles; scale by cos(latitude) so
  // east-west distance isn't overstated away from the equator.
  const float center_lat_rad =
      static_cast<float>(services::location::lat()) * kDegToRad;
  *dx_km = static_cast<float>(lon - services::location::lon()) * kKmPerDeg *
           cosf(center_lat_rad);
  *dy_km =
      static_cast<float>(lat - services::location::lat()) * kKmPerDeg;
  *dist_km = sqrtf((*dx_km) * (*dx_km) + (*dy_km) * (*dy_km));
}

void latLonToScreen(float lat, float lon, int* out_x, int* out_y) {
  const float outer_km = radar::rangeCurrent().outer_km;
  const float px_per_km =
      static_cast<float>(radar::kGridOuterRadius) / outer_km;

  float dx_km = 0.0f;
  float dy_km = 0.0f;
  float dist_km = 0.0f;
  offsetKmFromCenter(lat, lon, &dx_km, &dy_km, &dist_km);

  *out_x = radar::kCenterX + static_cast<int>(lroundf(dx_km * px_per_km));
  *out_y = radar::kCenterY - static_cast<int>(lroundf(dy_km * px_per_km));
}

int distSqFromCenter(int x, int y) {
  const int dx = x - radar::kCenterX;
  const int dy = y - radar::kCenterY;
  return dx * dx + dy * dy;
}

void clipPointToOuterRing(int x0, int y0, int* x1, int* y1) {
  const int max_r = radar::kGridOuterRadius;
  const int max_r_sq = max_r * max_r;
  if (distSqFromCenter(*x1, *y1) <= max_r_sq) {
    return;
  }

  const int dx = *x1 - x0;
  const int dy = *y1 - y0;
  float t = 1.0f;
  for (int step = 0; step < 20; ++step) {
    const int px = x0 + static_cast<int>(lroundf(dx * t));
    const int py = y0 + static_cast<int>(lroundf(dy * t));
    if (distSqFromCenter(px, py) <= max_r_sq) {
      *x1 = px;
      *y1 = py;
      return;
    }
    t -= 0.05f;
    if (t <= 0.0f) {
      *x1 = x0;
      *y1 = y0;
      return;
    }
  }
}

bool segmentIntersectsDisc(int x0, int y0, int x1, int y1) {
  const int cx = radar::kCenterX;
  const int cy = radar::kCenterY;
  const int r = radar::kGridOuterRadius;
  const int r_sq = r * r;

  if (distSqFromCenter(x0, y0) <= r_sq || distSqFromCenter(x1, y1) <= r_sq) {
    return true;
  }

  const int dx = x1 - x0;
  const int dy = y1 - y0;
  const int fx = x0 - cx;
  const int fy = y0 - cy;
  const int a = dx * dx + dy * dy;
  if (a == 0) {
    return false;
  }
  const int b = 2 * (fx * dx + fy * dy);
  const int c = fx * fx + fy * fy - r_sq;
  int disc = b * b - 4 * a * c;
  if (disc < 0) {
    return false;
  }
  disc = static_cast<int>(sqrtf(static_cast<float>(disc)));
  const float inv2a = 1.0f / (2.0f * static_cast<float>(a));
  const float t0 = (-static_cast<float>(b) - disc) * inv2a;
  const float t1 = (-static_cast<float>(b) + disc) * inv2a;
  return (t0 >= 0.0f && t0 <= 1.0f) || (t1 >= 0.0f && t1 <= 1.0f);
}

/** One runway centerline on screen, before clipping to the ring. */
struct RunwaySeg {
  int16_t x0;
  int16_t y0;
  int16_t x1;
  int16_t y1;
};

constexpr int kMaxRunwaysPerAirport = 8;

/** The runways drawn for one labeled airport this frame. */
struct AirportRunways {
  uint16_t airport;
  uint8_t count;
  RunwaySeg seg[kMaxRunwaysPerAirport];
};

/** Length of final approach kept clear of the airport's label, past each
 *  runway end (km). About 4 NM: where arrivals are lined up and descending. */
constexpr float kApproachKm = 8.0f;
/** Label directions tried around the airport (every 15 degrees). */
constexpr int kLabelDirections = 24;

/** Label placement depends only on range and location, so it is worked out
 *  once per change instead of every frame (the C3 has no FPU). */
struct PlacementCache {
  bool valid = false;
  uint8_t range = 0;
  double lat = 0.0;
  double lon = 0.0;
  size_t count = 0;
  uint16_t airport[kMaxAirportLabels];
  LabelBox box[kMaxAirportLabels];
};
PlacementCache s_cache;

bool labelBoxInsideDisc(const LabelBox& b) {
  const int r = radar::kSize / 2 - 1;
  for (int x : {b.left, b.right}) {
    for (int y : {b.top, b.bottom}) {
      const int dx = x - radar::kCenterX;
      const int dy = y - radar::kCenterY;
      if (dx * dx + dy * dy > r * r) {
        return false;
      }
    }
  }
  return true;
}

bool boxesOverlap(const LabelBox& a, const LabelBox& b) {
  return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom;
}

bool overlapsPlacedLabel(const LabelBox& b) {
  for (size_t i = 0; i < s_label_box_count; ++i) {
    if (boxesOverlap(b, s_label_boxes[i])) {
      return true;
    }
  }
  return false;
}

float pointSegDistSq(float px, float py, float ax, float ay, float bx, float by) {
  const float dx = bx - ax;
  const float dy = by - ay;
  const float len_sq = dx * dx + dy * dy;
  float t = len_sq > 0.0f ? ((px - ax) * dx + (py - ay) * dy) / len_sq : 0.0f;
  t = std::max(0.0f, std::min(1.0f, t));
  const float qx = ax + t * dx - px;
  const float qy = ay + t * dy - py;
  return qx * qx + qy * qy;
}

/** Liang-Barsky: does segment a-b touch the box? */
bool segmentHitsBox(float ax, float ay, float bx, float by, const LabelBox& r) {
  const float dx = bx - ax;
  const float dy = by - ay;
  const float p[4] = {-dx, dx, -dy, dy};
  const float q[4] = {ax - r.left, r.right - ax, ay - r.top, r.bottom - ay};
  float t0 = 0.0f;
  float t1 = 1.0f;
  for (int i = 0; i < 4; ++i) {
    if (p[i] == 0.0f) {
      if (q[i] < 0.0f) {
        return false;
      }
      continue;
    }
    const float t = q[i] / p[i];
    if (p[i] < 0.0f) {
      if (t > t1) return false;
      if (t > t0) t0 = t;
    } else {
      if (t < t0) return false;
      if (t < t1) t1 = t;
    }
  }
  return true;
}

/** Squared distance between a box and segment a-b (0 if they touch). */
float boxSegDistSq(const LabelBox& r, float ax, float ay, float bx, float by) {
  if (segmentHitsBox(ax, ay, bx, by, r)) {
    return 0.0f;
  }
  float best = 1e12f;
  for (int x : {r.left, r.right}) {
    for (int y : {r.top, r.bottom}) {
      best = std::min(best, pointSegDistSq(static_cast<float>(x), static_cast<float>(y),
                                           ax, ay, bx, by));
    }
  }
  auto pointToBoxSq = [&r](float px, float py) {
    const float ex = std::max({static_cast<float>(r.left) - px, 0.0f,
                               px - static_cast<float>(r.right)});
    const float ey = std::max({static_cast<float>(r.top) - py, 0.0f,
                               py - static_cast<float>(r.bottom)});
    return ex * ex + ey * ey;
  };
  best = std::min(best, pointToBoxSq(ax, ay));
  best = std::min(best, pointToBoxSq(bx, by));
  return best;
}

LabelBox boxCenteredAt(float x, float y, int w, int h) {
  LabelBox b;
  b.left = static_cast<int>(lroundf(x - w * 0.5f));
  b.top = static_cast<int>(lroundf(y - h * 0.5f));
  b.right = b.left + w;
  b.bottom = b.top + h;
  return b;
}

/**
 * Where an airport's label goes: tried in 24 directions around the airport,
 * each as close in as it can sit without touching a runway. The winner is on
 * screen and clear of other airport labels, then as far as possible (up to
 * kRunwayLabelApproachClearPx) from every runway's extended centerline -- the
 * approach and departure paths -- then closest to the airport, then facing
 * away from the radar center.
 */
LabelBox placeAirportLabel(const AirportRunways& ap, int w, int h) {
  int min_x = ap.seg[0].x0, max_x = min_x, min_y = ap.seg[0].y0, max_y = min_y;
  for (int i = 0; i < ap.count; ++i) {
    const RunwaySeg& s = ap.seg[i];
    min_x = std::min({min_x, static_cast<int>(s.x0), static_cast<int>(s.x1)});
    max_x = std::max({max_x, static_cast<int>(s.x0), static_cast<int>(s.x1)});
    min_y = std::min({min_y, static_cast<int>(s.y0), static_cast<int>(s.y1)});
    max_y = std::max({max_y, static_cast<int>(s.y0), static_cast<int>(s.y1)});
  }
  const float cx = (min_x + max_x) * 0.5f;
  const float cy = (min_y + max_y) * 0.5f;

  // Centerlines extended past both ends by the approach length.
  const float approach_px = kApproachKm * static_cast<float>(radar::kGridOuterRadius) /
                            radar::rangeCurrent().outer_km;
  float ext[kMaxRunwaysPerAirport][4];
  for (int i = 0; i < ap.count; ++i) {
    const RunwaySeg& s = ap.seg[i];
    const float dx = static_cast<float>(s.x1 - s.x0);
    const float dy = static_cast<float>(s.y1 - s.y0);
    const float len = sqrtf(dx * dx + dy * dy);
    const float ux = len > 0.0f ? dx / len : 0.0f;
    const float uy = len > 0.0f ? dy / len : 0.0f;
    ext[i][0] = s.x0 - ux * approach_px;
    ext[i][1] = s.y0 - uy * approach_px;
    ext[i][2] = s.x1 + ux * approach_px;
    ext[i][3] = s.y1 + uy * approach_px;
  }

  const float gap_sq = static_cast<float>(radar::kRunwayLabelGapPx * radar::kRunwayLabelGapPx);
  const float want = static_cast<float>(radar::kRunwayLabelApproachClearPx);
  const int max_d = radar::kSize / 4;

  // First pass: only spots on screen and clear of other airport labels. If
  // there are none (airport at the very edge), take the best spot anyway.
  for (bool require_ok : {true, false}) {
    bool have = false;
    LabelBox best{};
    float best_clear = -1.0f;
    int best_d = 0;
    float best_out = 0.0f;

    for (int k = 0; k < kLabelDirections; ++k) {
      const float a = static_cast<float>(k) * (360.0f / kLabelDirections) * kDegToRad;
      const float ux = sinf(a);
      const float uy = -cosf(a);
      // Slide out from the airport: the first spot a label height clear of
      // every approach path, else the clearest spot that misses the runways.
      LabelBox box{};
      int d = 0;
      float clear = -1.0f;
      for (int step = 0; step <= max_d; ++step) {
        const LabelBox cand = boxCenteredAt(cx + ux * step, cy + uy * step, w, h);
        if (require_ok && (!labelBoxInsideDisc(cand) || overlapsPlacedLabel(cand))) {
          continue;
        }
        bool off_runways = true;
        for (int i = 0; i < ap.count && off_runways; ++i) {
          const RunwaySeg& s = ap.seg[i];
          off_runways = boxSegDistSq(cand, s.x0, s.y0, s.x1, s.y1) >= gap_sq;
        }
        if (!off_runways) {
          continue;
        }
        float clear_sq = 1e12f;
        for (int i = 0; i < ap.count; ++i) {
          clear_sq = std::min(clear_sq,
                              boxSegDistSq(cand, ext[i][0], ext[i][1], ext[i][2], ext[i][3]));
        }
        const float c = std::min(sqrtf(clear_sq), want);
        if (c > clear) {
          clear = c;
          box = cand;
          d = step;
        }
        if (c >= want) {
          break;
        }
      }
      if (clear < 0.0f) {
        continue;  // no usable spot in this direction
      }
      const float out = (cx - radar::kCenterX) * ux + (cy - radar::kCenterY) * uy;

      bool better = !have;
      if (!better && clear != best_clear) {
        better = clear > best_clear;
      } else if (!better && d != best_d) {
        better = d < best_d;
      } else if (!better) {
        better = out > best_out;
      }
      if (better) {
        have = true;
        best = box;
        best_clear = clear;
        best_d = d;
        best_out = out;
      }
    }
    if (have) {
      return best;
    }
  }
  return boxCenteredAt(cx, min_y - h * 0.5f - radar::kRunwayLabelGapPx, w, h);
}

void drawAirportLabel(lgfx::LGFXBase& gfx, const char* ident, const LabelBox& box) {
  constexpr int kPadX = 2 * radar::kUiScale;
  constexpr int kPadY = 1 * radar::kUiScale;
  gfx.fillRect(box.left, box.top, box.right - box.left, box.bottom - box.top,
               radar::kColorBackground);
  if (s_label_box_count < kMaxAirportLabels) {
    s_label_boxes[s_label_box_count++] = box;
  }
  gfx.setTextColor(radar::kColorRunwayLabel, radar::kColorBackground);
  gfx.setTextDatum(textdatum_t::top_left);
  gfx.drawString(ident, box.left + kPadX, box.top + kPadY);
}

bool drawRunwayLine(lgfx::LGFXBase& gfx, const data::large_airports::Runway& rw,
                    RunwaySeg* centerline) {
  const float le_lat = e7ToDeg(rw.le_lat_e7);
  const float le_lon = e7ToDeg(rw.le_lon_e7);
  const float he_lat = e7ToDeg(rw.he_lat_e7);
  const float he_lon = e7ToDeg(rw.he_lon_e7);

  int x0 = 0;
  int y0 = 0;
  int x1 = 0;
  int y1 = 0;
  latLonToScreen(le_lat, le_lon, &x0, &y0);
  latLonToScreen(he_lat, he_lon, &x1, &y1);

  if (!segmentIntersectsDisc(x0, y0, x1, y1)) {
    return false;
  }
  centerline->x0 = static_cast<int16_t>(x0);
  centerline->y0 = static_cast<int16_t>(y0);
  centerline->x1 = static_cast<int16_t>(x1);
  centerline->y1 = static_cast<int16_t>(y1);

  clipPointToOuterRing(x0, y0, &x1, &y1);
  clipPointToOuterRing(x1, y1, &x0, &y0);

  gfx.drawWideLine(x0, y0, x1, y1, radar::kRunwayLineHalfWidth,
                   radar::kColorRunway);
  return true;
}

}  // namespace

size_t airportLabelCount() { return s_label_box_count; }

const LabelBox& airportLabel(size_t i) { return s_label_boxes[i]; }

void refreshNearRunways(float radius_km) {
  const double lat = services::location::lat();
  const double lon = services::location::lon();
  if (s_near.valid && s_near.lat == lat && s_near.lon == lon &&
      s_near.radius_km == radius_km) {
    return;
  }
  s_near.valid = true;
  s_near.lat = lat;
  s_near.lon = lon;
  s_near.radius_km = radius_km;
  s_near.count = 0;
  s_in_range.reset();
  for (size_t i = 0; i < data::large_airports::kAirportCount; ++i) {
    const auto& ap = data::large_airports::kAirports[i];
    float dx_km = 0.0f;
    float dy_km = 0.0f;
    float dist_km = 0.0f;
    offsetKmFromCenter(e7ToDeg(ap.lat_e7), e7ToDeg(ap.lon_e7), &dx_km, &dy_km, &dist_km);
    s_in_range[i] = (dist_km <= radius_km);
  }
  for (size_t i = 0; i < data::large_airports::kRunwayCount && s_near.count < kMaxNearRunways;
       ++i) {
    if (s_in_range[data::large_airports::kRunways[i].airport_idx]) {
      s_near.idx[s_near.count++] = static_cast<uint16_t>(i);
    }
  }
}

void drawLargeAirportRunways(lgfx::LGFXBase& gfx) {
  s_label_box_count = 0;
  if (!radar::showRunways()) {
    return;
  }
  displayFontEnsureLoaded(gfx);
  const float radius_km = radar::fetchRadiusKm();

  // Static: rendering runs on the loop task, and the C3 loop stack is 8 KB.
  static AirportRunways labels[kMaxAirportLabels];
  size_t label_count = 0;

  refreshNearRunways(radius_km);
  s_label_pending.reset();

  for (uint16_t n = 0; n < s_near.count; ++n) {
    const auto& rw = data::large_airports::kRunways[s_near.idx[n]];
    const uint16_t ap_idx = rw.airport_idx;
    RunwaySeg seg;
    if (!drawRunwayLine(gfx, rw, &seg)) {
      continue;
    }
    if (!s_label_pending[ap_idx]) {
      if (label_count >= kMaxAirportLabels) {
        continue;
      }
      s_label_pending[ap_idx] = true;
      labels[label_count].airport = ap_idx;
      labels[label_count].count = 0;
      ++label_count;
    }
    for (size_t k = 0; k < label_count; ++k) {
      AirportRunways& a = labels[k];
      if (a.airport == ap_idx) {
        if (a.count < kMaxRunwaysPerAirport) {
          a.seg[a.count++] = seg;
        }
        break;
      }
    }
  }

  if (label_count == 0) {
    return;
  }

  initRunwayLabelStyle(gfx);
  applyRunwayLabelStyle(gfx);

  bool cached = s_cache.valid && s_cache.range == radar::rangeIndex() &&
                s_cache.lat == services::location::lat() &&
                s_cache.lon == services::location::lon() &&
                s_cache.count == label_count;
  for (size_t i = 0; cached && i < label_count; ++i) {
    cached = s_cache.airport[i] == labels[i].airport;
  }
  if (!cached) {
    s_cache.valid = true;
    s_cache.range = radar::rangeIndex();
    s_cache.lat = services::location::lat();
    s_cache.lon = services::location::lon();
    s_cache.count = label_count;
  }

  constexpr int kPadX = 2 * radar::kUiScale;
  constexpr int kPadY = 1 * radar::kUiScale;
  for (size_t i = 0; i < label_count; ++i) {
    const char* ident = data::large_airports::kAirports[labels[i].airport].ident;
    if (!cached) {
      const int w = gfx.textWidth(ident) + kPadX * 2;
      const int h = gfx.fontHeight() + kPadY;
      s_cache.airport[i] = labels[i].airport;
      s_cache.box[i] = placeAirportLabel(labels[i], w, h);
    }
    drawAirportLabel(gfx, ident, s_cache.box[i]);
  }
}

}  // namespace ui::runway
