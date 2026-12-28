#include "ui/radar_display.h"

#include <Arduino.h>
#include <lgfx/v1/lgfx_fonts.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "config.h"
#include "data/aircraft_types.h"
#include "data/airlines.h"
#include "hardware/display.h"
#include "hardware/display_font.h"
#include "services/adsb_client.h"
#include "services/flight_routes.h"
#include "services/radar_location.h"
#include "ui/radar_range.h"
#include "ui/radar_theme.h"
#include "ui/runway_overlay.h"

namespace ui {
namespace radar {

uint16_t kColorBackground = 0x0000;
uint16_t kColorGrid = 0x0320;
uint16_t kColorLabel = 0xFFFF;
uint16_t kColorCenter = 0xFFFF;
uint16_t kColorAircraft = 0x001F;
uint16_t kColorAircraftMid = 0x47E8;
uint16_t kColorAircraftHigh = 0xEF5D;
uint16_t kColorTrackVector = 0xFFFF;
uint16_t kColorTagType = 0x5DFF;
uint16_t kColorTagAltitude = 0xFFE0;
uint16_t kColorRunway = 0x4D5F;
uint16_t kColorRunwayLabel = 0x7DFF;
uint16_t kColorMilitary = 0xFC7F;
uint16_t kColorCardBorder = 0x94B2;

}  // namespace radar

namespace {

bool s_label_metrics_ready = false;
bool s_cardinal_use_vlw = false;
bool s_scale_use_vlw = false;
float s_cardinal_vlw_size = 0.56f;
float s_scale_vlw_size = 0.50f;
float s_tag_vlw_size = 0.56f;
const lgfx::GFXfont* s_cardinal_gfx = &fonts::FreeSansBold12pt7b;
const lgfx::GFXfont* s_scale_gfx = &fonts::FreeSansBold9pt7b;
const lgfx::GFXfont* s_tag_gfx = &fonts::FreeSansBold12pt7b;

bool s_tag_label_metrics_ready = false;
bool s_tag_use_vlw = false;

int s_scale_label_max_w = 0;
int s_scale_label_h = 0;

lgfx::LovyanGFX* s_draw = &tft;
LGFX_Sprite s_frame(&tft);
uint32_t s_last_push_us = 0;  // time spent sending the last frame to the panel
bool s_frame_ready = false;

class DrawScope {
 public:
  explicit DrawScope(lgfx::LovyanGFX& gfx) : prev_(s_draw) { s_draw = &gfx; }
  ~DrawScope() { s_draw = prev_; }

 private:
  lgfx::LovyanGFX* prev_;
};

int absDiff(int a, int b) { return std::abs(a - b); }

int measureGfxHeight(const lgfx::GFXfont& font) {
  tft.setFont(&font);
  tft.setTextSize(1);
  return tft.fontHeight();
}

int measureVlwHeight(float size) {
  tft.setTextSize(size);
  return tft.fontHeight();
}

float findVlwSizeForHeight(int target_px) {
  float lo = 0.25f;
  float hi = 1.2f;
  for (int i = 0; i < 16; ++i) {
    const float mid = (lo + hi) * 0.5f;
    if (measureVlwHeight(mid) < target_px) {
      lo = mid;
    } else {
      hi = mid;
    }
  }
  return hi;
}

void applyScaleStyle();

const lgfx::GFXfont* pickGfxFontClosest(
    int target_px, const lgfx::GFXfont* const* candidates, size_t count) {
  const lgfx::GFXfont* best = candidates[0];
  int best_diff = absDiff(measureGfxHeight(*best), target_px);

  for (size_t i = 1; i < count; ++i) {
    const int diff = absDiff(measureGfxHeight(*candidates[i]), target_px);
    if (diff < best_diff) {
      best_diff = diff;
      best = candidates[i];
    }
  }
  return best;
}

void initLabelMetrics() {
  if (s_label_metrics_ready) {
    return;
  }

  const int cardinal_target = radar::kCardinalLabelHeightPx;

  if (displayFontIsSmooth()) {
    s_cardinal_use_vlw = true;
    s_cardinal_vlw_size = findVlwSizeForHeight(cardinal_target);
    const int cardinal_h = measureVlwHeight(s_cardinal_vlw_size);
    const int scale_target = cardinal_h - radar::kScaleBelowCardinalPx;
    s_scale_use_vlw = true;
    s_scale_vlw_size = findVlwSizeForHeight(scale_target);
  } else {
    const lgfx::GFXfont* cardinal_candidates[] = {&fonts::FreeSansBold12pt7b,
                                                  &fonts::FreeSansBold9pt7b};
    s_cardinal_gfx =
        pickGfxFontClosest(cardinal_target, cardinal_candidates, 2);
    s_cardinal_use_vlw = false;

    const int cardinal_h = measureGfxHeight(*s_cardinal_gfx);
    const int scale_target = cardinal_h - radar::kScaleBelowCardinalPx;
    const lgfx::GFXfont* scale_candidates[] = {&fonts::FreeSansBold9pt7b,
                                               &fonts::FreeSansBold12pt7b};
    s_scale_gfx = pickGfxFontClosest(scale_target, scale_candidates, 2);
    s_scale_use_vlw = false;
  }

  applyScaleStyle();
  s_scale_label_h = tft.fontHeight();
  s_scale_label_max_w = 0;
  char label[12];
  for (size_t i = 0; i < radar::kRangePresetCount; ++i) {
    for (bool miles : {false, true}) {
      radar::formatRing3Label(label, sizeof(label), radar::kRangePresets[i].ring3_km,
                              miles);
      const int w = tft.textWidth(label);
      if (w > s_scale_label_max_w) {
        s_scale_label_max_w = w;
      }
    }
  }

  s_label_metrics_ready = true;
}

void initTagLabelMetrics() {
  if (s_tag_label_metrics_ready) {
    return;
  }

  const int target = radar::kAircraftTagLabelHeightPx;
  if (displayFontIsSmooth()) {
    s_tag_use_vlw = true;
    s_tag_vlw_size = findVlwSizeForHeight(target);
  } else {
    const lgfx::GFXfont* tag_candidates[] = {&fonts::FreeSansBold12pt7b,
                                               &fonts::FreeSansBold9pt7b};
    s_tag_gfx = pickGfxFontClosest(target, tag_candidates, 2);
    s_tag_use_vlw = false;
  }

  s_tag_label_metrics_ready = true;
}

void initPalette() {
  radar::kColorBackground = tft.color565(radar::kBgR, radar::kBgG, radar::kBgB);
  radar::kColorGrid = tft.color565(radar::kGridR, radar::kGridG, radar::kGridB);
  radar::kColorLabel = tft.color565(255, 255, 255);
  radar::kColorCenter = tft.color565(255, 255, 255);
  // GC9A01 BGR panel: swap R/B in color565 so logical red renders red on screen.
  if (config::kDisplayRgbOrder) {
    radar::kColorAircraft =
        tft.color565(radar::kAircraftB, radar::kAircraftG, radar::kAircraftR);
  } else {
    radar::kColorAircraft =
        tft.color565(radar::kAircraftR, radar::kAircraftG, radar::kAircraftB);
  }
  radar::kColorAircraftMid = tft.color565(
      radar::kAircraftMidR, radar::kAircraftMidG, radar::kAircraftMidB);
  radar::kColorAircraftHigh = tft.color565(
      radar::kAircraftHighR, radar::kAircraftHighG, radar::kAircraftHighB);
  radar::kColorTrackVector =
      tft.color565(radar::kTrackR, radar::kTrackG, radar::kTrackB);
  radar::kColorTagType =
      tft.color565(radar::kTagTypeR, radar::kTagTypeG, radar::kTagTypeB);
  radar::kColorTagAltitude =
      tft.color565(radar::kTagAltR, radar::kTagAltG, radar::kTagAltB);
  radar::kColorRunway =
      tft.color565(radar::kRunwayR, radar::kRunwayG, radar::kRunwayB);
  radar::kColorRunwayLabel = tft.color565(radar::kRunwayLabelR, radar::kRunwayLabelG,
                                          radar::kRunwayLabelB);
  radar::kColorMilitary =
      tft.color565(radar::kMilitaryR, radar::kMilitaryG, radar::kMilitaryB);
  radar::kColorCardBorder =
      tft.color565(radar::kCardBorderR, radar::kCardBorderG, radar::kCardBorderB);
}

constexpr float kKmPerDeg = 111.0f;
constexpr float kDegToRad = 3.14159265f / 180.0f;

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

/** Stop dead-reckoning this long after a fix: the aircraft could have turned. */
constexpr unsigned long kMaxExtrapolationMs = 30000;
/** With no successful fetch for this long, aircraft are no longer drawn. */
constexpr unsigned long kAircraftStaleMs = 60000;

/**
 * Dead-reckon an aircraft's position from its last-fetched fix along its ground
 * track, so it moves smoothly between ADS-B updates. Same flat projection as
 * offsetKmFromCenter(): 1 degree of latitude = 111 km, 1 degree of longitude =
 * 111 km x cos(latitude). Capped at kMaxExtrapolationMs past the fix.
 */
void extrapolatedLatLon(const services::adsb::Aircraft& plane,
                        unsigned long base_ms, float* lat, float* lon) {
  *lat = plane.lat;
  *lon = plane.lon;
  if (base_ms == 0 || plane.gs_knots <= 0.0f) {
    return;
  }
  // Elapsed since the fix was measured = time since fetch + the fix's own age.
  unsigned long elapsed_ms = (millis() - base_ms) + plane.pos_age_ms;
  if (elapsed_ms > kMaxExtrapolationMs) {
    elapsed_ms = kMaxExtrapolationMs;
  }
  const float elapsed_h = static_cast<float>(elapsed_ms) / 3600000.0f;
  const float dist_km = plane.gs_knots * 1.852f * elapsed_h;  // knots -> km
  if (dist_km <= 0.0f) {
    return;
  }
  constexpr float kDegToRad = 0.01745329252f;
  const float rad = plane.track_deg * kDegToRad;  // track: 0 = N, 90 = E
  const float cos_lat = cosf(plane.lat * kDegToRad);
  *lat = plane.lat + (dist_km * cosf(rad)) / kKmPerDeg;
  if (cos_lat > 0.01f) {
    *lon = plane.lon + (dist_km * sinf(rad)) / (kKmPerDeg * cos_lat);
  }
}

float innerRingMaxKm() {
  const float outer_km = radar::rangeCurrent().outer_km;
  return outer_km * (static_cast<float>(radar::kGridOuterRadius -
                                       radar::kAircraftInsideRingInsetPx) /
                     static_cast<float>(radar::kGridOuterRadius));
}

/** Flat lat/lon as x/y: 1° ≈ 111 km, north = screen up. */
void latLonToScreen(float lat, float lon, int* out_x, int* out_y) {
  const float outer_km = radar::rangeCurrent().outer_km;
  const float px_per_km = static_cast<float>(radar::kGridOuterRadius) / outer_km;

  float dx_km = 0.0f;
  float dy_km = 0.0f;
  float dist_km = 0.0f;
  offsetKmFromCenter(lat, lon, &dx_km, &dy_km, &dist_km);

  *out_x = radar::kCenterX + static_cast<int>(lroundf(dx_km * px_per_km));
  *out_y = radar::kCenterY - static_cast<int>(lroundf(dy_km * px_per_km));
}

bool isInsideOuterRingKm(float dist_km) { return dist_km <= innerRingMaxKm(); }

int distSqFromCenter(int x, int y) {
  const int dx = x - radar::kCenterX;
  const int dy = y - radar::kCenterY;
  return dx * dx + dy * dy;
}

bool isInsideOuterRing(int x, int y) {
  const int max_r = radar::kGridOuterRadius - radar::kAircraftInsideRingInsetPx;
  return distSqFromCenter(x, y) <= max_r * max_r;
}

/** Rim dot from true bearing; always on screen edge (even if target is 50+ km away). */
bool beyondRingEdgeDotFromLatLon(float lat, float lon, int* out_x, int* out_y) {
  float dx_km = 0.0f;
  float dy_km = 0.0f;
  float dist_km = 0.0f;
  offsetKmFromCenter(lat, lon, &dx_km, &dy_km, &dist_km);
  if (dist_km < 0.01f) {
    return false;
  }
  if (isInsideOuterRingKm(dist_km)) {
    return false;
  }

  const int cx = radar::kCenterX;
  const int cy = radar::kCenterY;
  const int rim_r = radar::kCenterX - radar::kBeyondRingScreenMarginPx;
  const float angle_rad = atan2f(dx_km, dy_km);

  *out_x = cx + static_cast<int>(lroundf(sinf(angle_rad) * rim_r));
  *out_y = cy - static_cast<int>(lroundf(cosf(angle_rad) * rim_r));
  return true;
}

/** Symbol color: altitude band when enabled and known, else the default red. */
uint16_t aircraftColor(const services::adsb::Aircraft& plane) {
  if (!radar::useAltitudeColors() || plane.alt_ft == services::adsb::kAltitudeUnknown) {
    return radar::kColorAircraft;
  }
  if (plane.alt_ft < radar::kAltBandLowMaxFt) {
    return radar::kColorAircraft;
  }
  if (plane.alt_ft < radar::kAltBandMidMaxFt) {
    return radar::kColorAircraftMid;
  }
  return radar::kColorAircraftHigh;
}

void drawBeyondRingDot(int x, int y, uint16_t color) {
  s_draw->fillSmoothCircle(x, y, radar::kBeyondRingDotRadiusPx, color);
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

int speedLineLengthPx(float gs_knots) {
  if (gs_knots <= 0.0f) {
    return 0;
  }

  // Fixed screen scale: 60 s horizon at gs, not tied to current range zoom.
  constexpr float kKmPerKnotPerHorizon =
      1.852f * radar::kAircraftTrackHorizonSec / 3600.0f;
  const float px =
      gs_knots * kKmPerKnotPerHorizon * radar::kGridOuterRadius /
      radar::kAircraftTrackRefOuterKm * radar::kAircraftTrackLengthScale;

  const int len = static_cast<int>(px + 0.5f);
  if (len < radar::kAircraftSpeedLineMinPx) {
    return radar::kAircraftSpeedLineMinPx;
  }
  return len;
}

// ---------------------------------------------------------------------------
// Aircraft symbols
// ---------------------------------------------------------------------------

/** Symbol geometry for one aircraft, scaled by its ADS-B emitter category. */
struct SymbolShape {
  int nose = radar::kAircraftNoseLenPx;       // center to nose tip
  int tail = radar::kAircraftTailLenPx;       // center to tail base
  int half_span = radar::kAircraftTailHalfPx; // half width at the tail
  bool rotor = false;  // helicopter: body dot + rotor X instead of a triangle
};

SymbolShape symbolShape(const services::adsb::Aircraft& plane) {
  float scale = 1.0f;
  switch (plane.category) {
    case services::adsb::kCategoryLight:
    case services::adsb::kCategoryGlider:
    case services::adsb::kCategoryLighterThanAir:
      scale = 0.7f;
      break;
    case services::adsb::kCategorySmall:
      scale = 0.85f;
      break;
    case services::adsb::kCategoryHeavy:
      scale = 1.25f;
      break;
    default:
      break;
  }
  SymbolShape shape;
  shape.nose = std::max(3, static_cast<int>(lroundf(radar::kAircraftNoseLenPx * scale)));
  shape.tail = std::max(1, static_cast<int>(lroundf(radar::kAircraftTailLenPx * scale)));
  shape.half_span =
      std::max(2, static_cast<int>(lroundf(radar::kAircraftTailHalfPx * scale)));
  shape.rotor = plane.category == services::adsb::kCategoryRotorcraft;
  return shape;
}

/** Half size of the box a symbol (plus margin) occupies, for tag placement. */
int symbolHalfPx(const SymbolShape& shape) {
  return shape.rotor ? shape.nose + 2 : shape.nose + shape.half_span;
}

int rotorBodyRadius(const SymbolShape& shape) {
  return std::max(2, shape.half_span * 3 / 4);
}

/** Where the speed vector starts: the nose tip, or the rotor body's edge. */
void noseTip(int cx, int cy, float heading_deg, const SymbolShape& shape,
             int* tip_x, int* tip_y) {
  constexpr float kDegToRad = 0.01745329252f;
  const float rad = heading_deg * kDegToRad;
  const int len = shape.rotor ? rotorBodyRadius(shape) : shape.nose;
  *tip_x = cx + static_cast<int>(lroundf(sinf(rad) * len));
  *tip_y = cy - static_cast<int>(lroundf(cosf(rad) * len));
}

void drawAircraftSymbol(int cx, int cy, float heading_deg,
                        const SymbolShape& shape, uint16_t color) {
  constexpr float kDegToRad = 0.01745329252f;
  if (shape.rotor) {
    s_draw->fillCircle(cx, cy, rotorBodyRadius(shape), color);
    for (float offset : {45.0f, -45.0f}) {
      const float rad = (heading_deg + offset) * kDegToRad;
      const int dx = static_cast<int>(lroundf(sinf(rad) * shape.nose));
      const int dy = static_cast<int>(lroundf(-cosf(rad) * shape.nose));
      s_draw->drawWideLine(cx - dx, cy - dy, cx + dx, cy + dy,
                           radar::kRotorLineHalfWidth, color);
    }
    return;
  }

  const float rad = heading_deg * kDegToRad;
  const float sin_h = sinf(rad);
  const float cos_h = cosf(rad);

  int tip_x = 0;
  int tip_y = 0;
  noseTip(cx, cy, heading_deg, shape, &tip_x, &tip_y);

  const int base_x = cx - static_cast<int>(lroundf(sin_h * static_cast<float>(shape.tail)));
  const int base_y = cy + static_cast<int>(lroundf(cos_h * static_cast<float>(shape.tail)));

  const int wing_x = static_cast<int>(lroundf(cos_h * shape.half_span));
  const int wing_y = static_cast<int>(lroundf(sin_h * shape.half_span));

  s_draw->fillTriangle(tip_x, tip_y, base_x + wing_x, base_y + wing_y,
                       base_x - wing_x, base_y - wing_y, color);
}

void drawSpeedVector(int cx, int cy, float heading_deg, float track_deg,
                     float gs_knots, const SymbolShape& shape, uint16_t color) {
  const int len = speedLineLengthPx(gs_knots);
  if (len <= 0) {
    return;
  }

  int tip_x = 0;
  int tip_y = 0;
  noseTip(cx, cy, heading_deg, shape, &tip_x, &tip_y);

  constexpr float kDegToRad = 0.01745329252f;
  const float rad = track_deg * kDegToRad;
  int ex = tip_x + static_cast<int>(lroundf(sinf(rad) * len));
  int ey = tip_y - static_cast<int>(lroundf(cosf(rad) * len));
  clipPointToOuterRing(tip_x, tip_y, &ex, &ey);
  if (ex == tip_x && ey == tip_y) {
    return;
  }
  s_draw->drawWideLine(tip_x, tip_y, ex, ey, radar::kAircraftTrackLineHalfWidth,
                       color);
}

void drawRing(int cx, int cy, int r, uint16_t color) {
  for (int i = 0; i < radar::kHighlightRingPx; ++i) {
    s_draw->drawCircle(cx, cy, r + i, color);
  }
}

bool isEmergency(const services::adsb::Aircraft& plane) {
  return (plane.flags & services::adsb::kFlagEmergency) != 0;
}

/** Emergencies alternate red and white about twice a second. */
uint16_t emergencyFlashColor(bool flash_on) {
  return flash_on ? radar::kColorAircraft : radar::kColorLabel;
}

// ---------------------------------------------------------------------------
// Trails: the last minute of fetched fixes per aircraft (keyed by ICAO
// address), drawn as a line that fades with age.
// ---------------------------------------------------------------------------

/** Trail points are stored as offsets from the radar center in 5 m steps
 *  (int16: +/-163 km), half the size of lat/lon floats. */
constexpr float kTrailUnitM = 5.0f;

struct Trail {
  uint32_t icao = 0;  // 0 = free slot
  unsigned long seen_ms = 0;
  uint8_t head = 0;   // next write index
  uint8_t count = 0;
  int16_t x[radar::kTrailPoints];  // east, kTrailUnitM steps
  int16_t y[radar::kTrailPoints];  // north
};

Trail s_trails[services::adsb::kMaxAircraft];
unsigned long s_trail_fetch_ms = 0;
double s_trail_center_lat = 0.0;
double s_trail_center_lon = 0.0;
/** A trail is dropped once its aircraft has been missing this long. */
constexpr unsigned long kTrailForgetMs = 30000;

Trail* findTrail(uint32_t icao) {
  for (Trail& t : s_trails) {
    if (t.icao == icao) {
      return &t;
    }
  }
  return nullptr;
}

int16_t toTrailUnits(float meters) {
  const float v = meters / kTrailUnitM;
  if (v > 32767.0f) return 32767;
  if (v < -32767.0f) return -32767;
  return static_cast<int16_t>(lroundf(v));
}

/** Append each aircraft's fix once per fetch (no-op between fetches). */
void recordTrails(const services::adsb::Aircraft* planes, size_t n,
                  unsigned long fetch_ms) {
  if (fetch_ms == 0 || fetch_ms == s_trail_fetch_ms) {
    return;
  }
  s_trail_fetch_ms = fetch_ms;

  // Offsets are relative to the center: a new location starts trails over.
  const double clat = services::location::lat();
  const double clon = services::location::lon();
  if (clat != s_trail_center_lat || clon != s_trail_center_lon) {
    for (Trail& t : s_trails) {
      t.icao = 0;
      t.count = 0;
    }
    s_trail_center_lat = clat;
    s_trail_center_lon = clon;
  }

  for (size_t i = 0; i < n; ++i) {
    const services::adsb::Aircraft& p = planes[i];
    if (p.icao == 0) {
      continue;
    }
    Trail* t = findTrail(p.icao);
    if (t == nullptr) {
      // A free slot, else the trail whose aircraft was seen longest ago.
      t = &s_trails[0];
      for (Trail& cand : s_trails) {
        if (cand.icao == 0) {
          t = &cand;
          break;
        }
        if (static_cast<long>(cand.seen_ms - t->seen_ms) < 0) {
          t = &cand;
        }
      }
      t->icao = p.icao;
      t->head = 0;
      t->count = 0;
    }
    t->seen_ms = fetch_ms;
    float dx_km = 0.0f;
    float dy_km = 0.0f;
    float dist_km = 0.0f;
    offsetKmFromCenter(p.lat, p.lon, &dx_km, &dy_km, &dist_km);
    const int16_t x = toTrailUnits(dx_km * 1000.0f);
    const int16_t y = toTrailUnits(dy_km * 1000.0f);
    if (t->count > 0) {
      const int last = (t->head + radar::kTrailPoints - 1) % radar::kTrailPoints;
      if (t->x[last] == x && t->y[last] == y) {
        continue;  // no new position since the last fetch
      }
    }
    t->x[t->head] = x;
    t->y[t->head] = y;
    t->head = static_cast<uint8_t>((t->head + 1) % radar::kTrailPoints);
    if (t->count < radar::kTrailPoints) {
      ++t->count;
    }
  }

  for (Trail& t : s_trails) {
    if (t.icao != 0 && static_cast<long>(fetch_ms - t.seen_ms) > static_cast<long>(kTrailForgetMs)) {
      t.icao = 0;
      t.count = 0;
    }
  }
}

/** fg over bg; alpha 0..256 is fg's weight. */
uint16_t blend565(uint16_t fg, uint16_t bg, int alpha) {
  const int inv = 256 - alpha;
  const int r = (((fg >> 11) & 31) * alpha + ((bg >> 11) & 31) * inv) >> 8;
  const int g = (((fg >> 5) & 63) * alpha + ((bg >> 5) & 63) * inv) >> 8;
  const int b = ((fg & 31) * alpha + (bg & 31) * inv) >> 8;
  return static_cast<uint16_t>((r << 11) | (g << 5) | b);
}

void drawTrailSegment(int x0, int y0, int x1, int y1, uint16_t color) {
  const bool in0 = isInsideOuterRing(x0, y0);
  const bool in1 = isInsideOuterRing(x1, y1);
  if (!in0 && !in1) {
    return;
  }
  if (!in1) {
    clipPointToOuterRing(x0, y0, &x1, &y1);
  } else if (!in0) {
    clipPointToOuterRing(x1, y1, &x0, &y0);
  }
  if (radar::kTrailLineHalfWidth > 0.0f) {
    s_draw->drawWideLine(x0, y0, x1, y1, radar::kTrailLineHalfWidth, color);
  } else {
    s_draw->drawLine(x0, y0, x1, y1, color);
  }
}

/** Oldest fix -> newest fix -> the aircraft's drawn (dead-reckoned) position. */
void drawTrail(const Trail& t, int x, int y, uint16_t color) {
  if (t.count == 0) {
    return;
  }
  int px[radar::kTrailPoints + 1];
  int py[radar::kTrailPoints + 1];
  int m = 0;
  const float px_per_unit =
      kTrailUnitM / 1000.0f * static_cast<float>(radar::kGridOuterRadius) /
      radar::rangeCurrent().outer_km;
  for (int k = 0; k < t.count; ++k) {
    const int idx = (t.head - t.count + k + 2 * radar::kTrailPoints) % radar::kTrailPoints;
    px[m] = radar::kCenterX + static_cast<int>(lroundf(t.x[idx] * px_per_unit));
    py[m] = radar::kCenterY - static_cast<int>(lroundf(t.y[idx] * px_per_unit));
    ++m;
  }
  px[m] = x;
  py[m] = y;
  ++m;
  for (int s = 0; s + 1 < m; ++s) {
    // Oldest segment ~35% of the symbol color, newest ~90%.
    const int alpha = 90 + (140 * (s + 1)) / (m - 1);
    drawTrailSegment(px[s], py[s], px[s + 1], py[s + 1],
                     blend565(color, radar::kColorBackground, alpha));
  }
}

// ---------------------------------------------------------------------------
// Text helpers shared by tags and the flight card
// ---------------------------------------------------------------------------

void applyTagStyle() {
  if (s_tag_use_vlw) {
    displayFontSetSmoothSize(*s_draw, s_tag_vlw_size);
  } else {
    displayFontSetBitmap(*s_draw, s_tag_gfx);
  }
}

/** Odd, so up/down arrows have a centered apex. */
int arrowSizePx(int line_h) { return std::max(5, (line_h * 9 / 20) | 1); }

int arrowSlotPx(int line_h) { return radar::kArrowGapPx + arrowSizePx(line_h); }

/** Filled arrow in [left, left + size) on a text line: dir 1 up, -1 down, 2 right. */
void drawArrow(int left, int line_top, int line_h, int dir, uint16_t color) {
  const int s = arrowSizePx(line_h);
  const int half = s / 2;
  const int cy = line_top + line_h / 2 - 1;
  if (dir == 1) {
    s_draw->fillTriangle(left, cy + half, left + s - 1, cy + half, left + half,
                         cy - half, color);
  } else if (dir == -1) {
    s_draw->fillTriangle(left, cy - half, left + s - 1, cy - half, left + half,
                         cy + half, color);
  } else if (dir == 2) {
    s_draw->fillTriangle(left, cy - half, left, cy + half, left + s - 1, cy, color);
  }
}

int8_t climbDirection(const services::adsb::Aircraft& plane) {
  if (plane.vert_rate_fpm == services::adsb::kVertRateUnknown) {
    return 0;
  }
  if (plane.vert_rate_fpm >= radar::kClimbArrowMinFpm) {
    return 1;
  }
  if (plane.vert_rate_fpm <= -radar::kClimbArrowMinFpm) {
    return -1;
  }
  return 0;
}

uint16_t callsignColor(const services::adsb::Aircraft& plane) {
  return (plane.flags & services::adsb::kFlagMilitary) != 0 ? radar::kColorMilitary
                                                            : radar::kColorLabel;
}

bool lookupRoute(const services::adsb::Aircraft& plane,
                 services::routes::Route* route) {
  return radar::option(radar::Option::kRoutes) &&
         services::routes::find(plane.callsign, route);
}

/** Tag type line: "737 MAX 9" for common types, else the ICAO designator. */
const char* typeTagName(const services::adsb::Aircraft& plane) {
  const auto* t = data::aircraft_types::find(plane.type);
  return (t != nullptr && t->short_name[0] != '\0') ? t->short_name : plane.type;
}

/** What the ADS-B emitter category says, for aircraft with no known type. */
const char* categoryDescription(uint8_t category) {
  switch (category) {
    case 0x11: return "Light aircraft";
    case 0x12: return "Small aircraft";
    case 0x13:
    case 0x14: return "Large aircraft";
    case 0x15: return "Heavy aircraft";
    case 0x16: return "Fast jet";
    case 0x17: return "Helicopter";
    case 0x21: return "Glider";
    case 0x22: return "Balloon";
    case 0x24: return "Ultralight";
    case 0x26: return "Drone";
    default: return nullptr;
  }
}

/** Flight card aircraft line: "Boeing 737 MAX 9", else the designator,
 *  else the category ("Light aircraft"). */
const char* typeCardName(const services::adsb::Aircraft& plane) {
  const auto* t = data::aircraft_types::find(plane.type);
  if (t != nullptr) {
    return t->name;
  }
  if (plane.type[0] != '\0') {
    return plane.type;
  }
  return categoryDescription(plane.category);
}

// ---------------------------------------------------------------------------
// Aircraft tags
// ---------------------------------------------------------------------------

constexpr int kTagMaxLines = 5;

/** The lines of one aircraft's tag, built once per frame. */
struct TagLines {
  char text[kTagMaxLines][12];
  uint16_t color[kTagMaxLines];
  uint8_t count = 0;
  int8_t arrow_line = -1;  // line followed by the climb/descent arrow
  int8_t arrow_dir = 0;
};

void addTagLine(TagLines* t, const char* text, uint16_t color) {
  if (text == nullptr || text[0] == '\0' || t->count >= kTagMaxLines) {
    return;
  }
  strncpy(t->text[t->count], text, sizeof(t->text[0]) - 1);
  t->text[t->count][sizeof(t->text[0]) - 1] = '\0';
  t->color[t->count] = color;
  ++t->count;
}

/** How much of a tag to show; crowded aircraft fall back to shorter tags. */
enum class TagDetail : uint8_t { kFull, kShort, kCallsign };

/**
 * kFull:     [SQ7700] / callsign / type / altitude [arrow] / [route]
 * kShort:    [SQ7700] / callsign / altitude [arrow]
 * kCallsign: [SQ7700] / callsign
 */
void buildTagLines(const services::adsb::Aircraft& plane, bool flash_on,
                   TagDetail detail, TagLines* t) {
  t->count = 0;
  t->arrow_line = -1;
  t->arrow_dir = 0;
  char buf[12];
  if (isEmergency(plane)) {
    if (services::adsb::isEmergencySquawk(plane.squawk)) {
      snprintf(buf, sizeof(buf), "SQ%04u", static_cast<unsigned>(plane.squawk));
    } else {
      snprintf(buf, sizeof(buf), "EMERG");
    }
    addTagLine(t, buf, emergencyFlashColor(flash_on));
  }
  addTagLine(t, plane.callsign, callsignColor(plane));
  if (detail == TagDetail::kCallsign) {
    return;
  }
  if (detail == TagDetail::kFull) {
    addTagLine(t, typeTagName(plane), radar::kColorTagType);
  }
  if (plane.alt[0] != '\0') {
    t->arrow_dir = climbDirection(plane);
    if (t->arrow_dir != 0) {
      t->arrow_line = static_cast<int8_t>(t->count);
    }
    addTagLine(t, plane.alt, radar::kColorTagAltitude);
  }
  services::routes::Route route;
  if (detail == TagDetail::kFull && lookupRoute(plane, &route)) {
    snprintf(buf, sizeof(buf), "%s-%s", route.from, route.to);
    addTagLine(t, buf, radar::kColorRunwayLabel);
  }
}

int measureTagWidth(const TagLines& t, int line_h) {
  applyTagStyle();
  int max_w = 0;
  for (int i = 0; i < t.count; ++i) {
    int w = s_draw->textWidth(t.text[i]);
    if (i == t.arrow_line) {
      w += arrowSlotPx(line_h);
    }
    max_w = std::max(max_w, w);
  }
  return max_w;
}

struct TagBox {
  int16_t left = 0;
  int16_t top = 0;
  int16_t right = 0;
  int16_t bottom = 0;
  bool on_right = true;
  /** Moved from the original spot; drawn with a leader line. */
  bool displaced = false;
};

bool boxesOverlap(const TagBox& a, const TagBox& b) {
  return a.left < b.right && b.left < a.right && a.top < b.bottom &&
         b.top < a.bottom;
}

/** All four corners inside the round panel's visible disc. */
bool boxInsideDisc(const TagBox& b) {
  const int r = radar::kSize / 2 - 1;
  const int r_sq = r * r;
  for (int x : {b.left, b.right}) {
    for (int y : {b.top, b.bottom}) {
      if (distSqFromCenter(x, y) > r_sq) {
        return false;
      }
    }
  }
  return true;
}

/** Tag block beside the symbol at (x, y), on the given side, shifted by dy.
 *  dy = 0 on the side facing the center is the original placement. */
TagBox tagBoxAt(int x, int y, int sym_half, bool on_right, int dy, int block_w,
                int block_h) {
  TagBox box;
  box.on_right = on_right;
  int left = 0;
  if (on_right) {
    left = std::min(x + sym_half + radar::kAircraftLabelGapPx,
                    radar::kSize - block_w - 1);
  } else {
    left = std::max(x - sym_half - radar::kAircraftLabelGapPx, block_w + 1) - block_w;
  }
  const int top =
      std::max(1, std::min(y - block_h / 2 + dy, radar::kSize - block_h - 1));
  box.left = static_cast<int16_t>(left);
  box.right = static_cast<int16_t>(left + block_w);
  box.top = static_cast<int16_t>(top);
  box.bottom = static_cast<int16_t>(top + block_h);
  return box;
}

void drawTag(const TagBox& box, const TagLines& t, int line_h) {
  applyTagStyle();
  for (int i = 0; i < t.count; ++i) {
    const int ly = box.top + i * line_h;
    const bool arrow = i == t.arrow_line;
    s_draw->setTextColor(t.color[i], radar::kColorBackground);
    if (box.on_right) {
      s_draw->setTextDatum(textdatum_t::top_left);
      s_draw->drawString(t.text[i], box.left, ly);
      if (arrow) {
        drawArrow(box.left + s_draw->textWidth(t.text[i]) + radar::kArrowGapPx, ly,
                  line_h, t.arrow_dir, t.color[i]);
      }
    } else {
      s_draw->setTextDatum(textdatum_t::top_right);
      const int text_right = box.right - (arrow ? arrowSlotPx(line_h) : 0);
      s_draw->drawString(t.text[i], text_right, ly);
      if (arrow) {
        drawArrow(box.right - arrowSizePx(line_h), ly, line_h, t.arrow_dir,
                  t.color[i]);
      }
    }
  }
}

struct AircraftDrawItem {
  uint8_t index;  // into the planes[] snapshot (kMaxAircraft <= 255)
  int16_t x;
  int16_t y;
  int32_t dist_sq;
  float dist_km;
};
static_assert(services::adsb::kMaxAircraft <= 255, "AircraftDrawItem::index is 8-bit");

struct BeyondDotDrawItem {
  int16_t x;
  int16_t y;
  int32_t dist_sq;
  uint16_t color;
};

void sortDrawItemsFarFirst(AircraftDrawItem* items, size_t count) {
  for (size_t i = 1; i < count; ++i) {
    const AircraftDrawItem key = items[i];
    size_t j = i;
    while (j > 0 && items[j - 1].dist_sq < key.dist_sq) {
      items[j] = items[j - 1];
      --j;
    }
    items[j] = key;
  }
}

/**
 * Tag placement with simple collision avoidance. Aircraft nearest the center
 * are placed first. Each tag starts at the original spot (beside the symbol,
 * toward the center); only if that box overlaps an already placed tag, another
 * aircraft symbol, an airport label, the range label or the flight card does
 * it try the other side and vertical shifts, keeping only boxes fully visible
 * on the round panel, and drawing a leader line to the aircraft. If nothing
 * fits, the tag is shortened (callsign + altitude, then callsign alone) and
 * tried again; if even that doesn't fit, the aircraft goes without a tag
 * rather than printing over another one. Emergencies always get a tag. The
 * flight card's aircraft has none: the card shows it.
 */
void placeAndDrawTags(const AircraftDrawItem* items, size_t count,
                      const services::adsb::Aircraft* planes, bool flash_on,
                      const TagBox* card, size_t card_plane_index) {
  initTagLabelMetrics();
  applyTagStyle();
  const int line_h = s_draw->fontHeight();

  // Static: rendering only runs on the loop task, and the C3 loop stack is 8 KB.
  // Only the chosen detail level is kept per tag; the text is rebuilt when
  // drawn (a full TagLines per aircraft was 4.7 KB of RAM).
  static TagBox symbols[services::adsb::kMaxAircraft];
  static TagBox placed[services::adsb::kMaxAircraft];
  static bool has_tag[services::adsb::kMaxAircraft];
  static TagDetail detail_of[services::adsb::kMaxAircraft];
  TagLines tag;
  for (size_t d = 0; d < count; ++d) {
    has_tag[d] = false;
    const int sym = symbolHalfPx(symbolShape(planes[items[d].index]));
    symbols[d].left = static_cast<int16_t>(items[d].x - sym);
    symbols[d].right = static_cast<int16_t>(items[d].x + sym);
    symbols[d].top = static_cast<int16_t>(items[d].y - sym);
    symbols[d].bottom = static_cast<int16_t>(items[d].y + sym);
  }

  TagBox scale_label;
  {
    const int pad_x = 3 * radar::kUiScale;
    const int pad_y = 2 * radar::kUiScale;
    const int anchor_x = radar::kCenterX + radar::kGridOuterRadius -
                         radar::kScaleGapFromOuterRing;
    scale_label.left = anchor_x - s_scale_label_max_w - pad_x;
    scale_label.right = anchor_x + pad_x;
    scale_label.top = radar::kCenterY - s_scale_label_h / 2 - pad_y;
    scale_label.bottom = radar::kCenterY + s_scale_label_h / 2 + pad_y;
  }

  // items[] is sorted far-first; walk it backwards so near aircraft win.
  for (size_t n = count; n-- > 0;) {
    const auto& plane = planes[items[n].index];
    if (items[n].index == card_plane_index) {
      continue;
    }
    const int sym = symbolHalfPx(symbolShape(plane));
    const bool toward_center = items[n].x < radar::kCenterX;

    auto collides = [&](const TagBox& box) {
      if (boxesOverlap(box, scale_label)) {
        return true;
      }
      if (card != nullptr && boxesOverlap(box, *card)) {
        return true;
      }
      for (size_t a = 0; a < runway::airportLabelCount(); ++a) {
        const runway::LabelBox& lb = runway::airportLabel(a);
        TagBox label;
        label.left = static_cast<int16_t>(lb.left);
        label.top = static_cast<int16_t>(lb.top);
        label.right = static_cast<int16_t>(lb.right);
        label.bottom = static_cast<int16_t>(lb.bottom);
        if (boxesOverlap(box, label)) {
          return true;
        }
      }
      for (size_t k = 0; k < count; ++k) {
        if (k != n && boxesOverlap(box, symbols[k])) {
          return true;
        }
        if (has_tag[k] && boxesOverlap(box, placed[k])) {
          return true;
        }
      }
      return false;
    };

    for (TagDetail detail :
         {TagDetail::kFull, TagDetail::kShort, TagDetail::kCallsign}) {
      buildTagLines(plane, flash_on, detail, &tag);
      detail_of[n] = detail;
      const int block_w = measureTagWidth(tag, line_h);
      const int block_h = line_h * tag.count;
      // Up to two lines up or down, so a tag can clear a neighbour's.
      const int shifts[] = {0, -line_h, line_h, -2 * line_h, 2 * line_h};

      const TagBox original =
          tagBoxAt(items[n].x, items[n].y, sym, toward_center, 0, block_w, block_h);
      if (!collides(original)) {
        placed[n] = original;
        has_tag[n] = true;
        break;
      }
      for (bool side : {toward_center, !toward_center}) {
        for (int dy : shifts) {
          const TagBox cand =
              tagBoxAt(items[n].x, items[n].y, sym, side, dy, block_w, block_h);
          if (boxInsideDisc(cand) && !collides(cand)) {
            placed[n] = cand;
            placed[n].displaced = dy != 0 || side != toward_center;
            has_tag[n] = true;
            break;
          }
        }
        if (has_tag[n]) {
          break;
        }
      }
      if (has_tag[n]) {
        break;
      }
    }
    if (!has_tag[n] && isEmergency(plane)) {
      buildTagLines(plane, flash_on, TagDetail::kShort, &tag);
      detail_of[n] = TagDetail::kShort;
      placed[n] = tagBoxAt(items[n].x, items[n].y, sym, toward_center, 0,
                           measureTagWidth(tag, line_h), line_h * tag.count);
      has_tag[n] = true;
    }
  }

  // Leader lines first so tag text is drawn over them.
  const uint16_t leader = s_draw->color565(150, 150, 150);
  for (size_t d = 0; d < count; ++d) {
    if (!has_tag[d] || !placed[d].displaced) {
      continue;
    }
    const TagBox& b = placed[d];
    const int ex = b.on_right ? b.left : b.right;
    const int ey = std::max(b.top, std::min(items[d].y, b.bottom));
    s_draw->drawLine(items[d].x, items[d].y, ex, ey, leader);
  }
  for (size_t d = 0; d < count; ++d) {
    if (has_tag[d]) {
      buildTagLines(planes[items[d].index], flash_on, detail_of[d], &tag);
      drawTag(placed[d], tag, line_h);
    }
  }
}

void sortBeyondDotsFarFirst(BeyondDotDrawItem* items, size_t count) {
  for (size_t i = 1; i < count; ++i) {
    const BeyondDotDrawItem key = items[i];
    size_t j = i;
    while (j > 0 && items[j - 1].dist_sq < key.dist_sq) {
      items[j] = items[j - 1];
      --j;
    }
    items[j] = key;
  }
}

// ---------------------------------------------------------------------------
// Flight card: details for the nearest aircraft inside the first ring, or for
// any aircraft squawking an emergency (anywhere in the fetch area).
// ---------------------------------------------------------------------------

/** One run of text or an arrow on a card line. */
struct CardSeg {
  const char* text = nullptr;  // nullptr: arrow
  int8_t arrow = 0;            // 1 up, -1 down, 2 right
  uint16_t color = 0;
  int gap_after = 0;
};

struct CardLine {
  CardSeg seg[4];
  uint8_t n = 0;
  /** Filled band behind the line (emergency header); 0 = none. */
  bool band = false;
  uint16_t band_color = 0;

  void text(const char* t, uint16_t c, int gap) {
    if (t != nullptr && t[0] != '\0' && n < 4) {
      seg[n].text = t;
      seg[n].arrow = 0;
      seg[n].color = c;
      seg[n].gap_after = gap;
      ++n;
    }
  }
  void arrow(int8_t dir, uint16_t c, int gap) {
    if (dir != 0 && n < 4) {
      seg[n].text = nullptr;
      seg[n].arrow = dir;
      seg[n].color = c;
      seg[n].gap_after = gap;
      ++n;
    }
  }
};

struct FlightCard {
  bool visible = false;
  TagBox box;
  int line_h = 0;
  CardLine lines[5];
  uint8_t count = 0;
  bool emergency = false;
  // Text the segments point at.
  char header[20];
  char route_from[5];
  char route_to[5];
  char distance[12];
  services::adsb::Aircraft plane;
};

FlightCard s_card;
uint32_t s_card_icao = 0;

int cardLineWidth(const CardLine& line, int line_h) {
  int w = 0;
  for (int i = 0; i < line.n; ++i) {
    const CardSeg& s = line.seg[i];
    w += s.text != nullptr ? s_draw->textWidth(s.text) : arrowSizePx(line_h);
    if (i + 1 < line.n) {
      w += s.gap_after;
    }
  }
  return w;
}

void formatDistance(float km, char* out, size_t len) {
  const bool miles = radar::useMiles();
  const float v = miles ? km / 1.609344f : km;
  const char* unit = miles ? "mi" : "km";
  if (v < 10.0f) {
    snprintf(out, len, "%.1f %s", v, unit);
  } else {
    snprintf(out, len, "%d %s", static_cast<int>(lroundf(v)), unit);
  }
}

const char* emergencyMeaning(uint16_t squawk) {
  switch (squawk) {
    case 7500:
      return "HIJACK";
    case 7600:
      return "NO RADIO";
    default:
      return "EMERGENCY";
  }
}

/**
 * Fill s_card for `plane` and size/position it. The card sits on the half of
 * the screen away from the aircraft (plane_y < 0: aircraft off screen).
 */
void layoutFlightCard(const services::adsb::Aircraft& plane, float dist_km,
                      int plane_y, bool flash_on) {
  FlightCard& c = s_card;
  c = FlightCard();
  c.plane = plane;  // segments point into this copy
  c.emergency = isEmergency(plane);
  initTagLabelMetrics();
  applyTagStyle();
  c.line_h = s_draw->fontHeight();
  const int space = s_draw->textWidth(" ");

  if (c.emergency) {
    if (services::adsb::isEmergencySquawk(plane.squawk)) {
      snprintf(c.header, sizeof(c.header), "%04u %s",
               static_cast<unsigned>(plane.squawk), emergencyMeaning(plane.squawk));
    } else {
      snprintf(c.header, sizeof(c.header), "EMERGENCY");
    }
    CardLine& h = c.lines[c.count++];
    h.band = true;
    h.band_color = emergencyFlashColor(flash_on);
    h.text(c.header, flash_on ? radar::kColorLabel : radar::kColorAircraft, 0);
  }

  CardLine& id = c.lines[c.count++];
  const data::airlines::Airline* airline =
      data::airlines::findByCallsign(c.plane.callsign);
  id.text(c.plane.callsign, callsignColor(plane), space * 2);
  if (airline != nullptr) {
    id.text(airline->name, radar::kColorCardBorder, 0);
  }

  const char* type_name = typeCardName(c.plane);
  if (type_name != nullptr && type_name[0] != '\0') {
    c.lines[c.count++].text(type_name, radar::kColorTagType, 0);
  }

  services::routes::Route route;
  if (lookupRoute(plane, &route)) {
    memcpy(c.route_from, route.from, sizeof(c.route_from));
    memcpy(c.route_to, route.to, sizeof(c.route_to));
    CardLine& r = c.lines[c.count++];
    r.text(c.route_from, radar::kColorRunwayLabel, radar::kArrowGapPx + space / 2);
    r.arrow(2, radar::kColorRunwayLabel, radar::kArrowGapPx + space / 2);
    r.text(c.route_to, radar::kColorRunwayLabel, 0);
  }

  formatDistance(dist_km, c.distance, sizeof(c.distance));
  CardLine& info = c.lines[c.count++];
  const int8_t climb = climbDirection(plane);
  info.text(c.plane.alt, radar::kColorTagAltitude,
            climb != 0 ? radar::kArrowGapPx : space * 2);
  info.arrow(climb, radar::kColorTagAltitude, space * 2);
  info.text(c.distance, radar::kColorLabel, 0);

  int text_w = 0;
  for (int i = 0; i < c.count; ++i) {
    text_w = std::max(text_w, cardLineWidth(c.lines[i], c.line_h));
  }
  const int w = text_w + 2 * radar::kCardPadXPx;
  const int h = c.count * c.line_h + 2 * radar::kCardPadYPx;
  const bool on_top = plane_y > radar::kCenterY;

  TagBox& b = c.box;
  b.left = static_cast<int16_t>(radar::kCenterX - w / 2);
  b.right = static_cast<int16_t>(b.left + w);
  if (on_top) {
    b.top = static_cast<int16_t>(radar::kCardEdgeInsetPx);
    b.bottom = static_cast<int16_t>(b.top + h);
  } else {
    b.bottom = static_cast<int16_t>(radar::kSize - radar::kCardEdgeInsetPx);
    b.top = static_cast<int16_t>(b.bottom - h);
  }
  // Slide toward the center until the corners clear the round edge.
  for (int step = 0; step < radar::kSize / 4 && !boxInsideDisc(b); ++step) {
    const int dy = on_top ? 1 : -1;
    b.top += dy;
    b.bottom += dy;
  }
  c.visible = true;
}

void drawFlightCard() {
  const FlightCard& c = s_card;
  if (!c.visible) {
    return;
  }
  const TagBox& b = c.box;
  const int w = b.right - b.left;
  const int h = b.bottom - b.top;
  const uint16_t border =
      c.emergency ? radar::kColorAircraft : radar::kColorCardBorder;
  s_draw->fillRoundRect(b.left, b.top, w, h, radar::kCardRadiusPx,
                        radar::kColorBackground);

  applyTagStyle();
  s_draw->setTextDatum(textdatum_t::top_left);
  int ly = b.top + radar::kCardPadYPx;
  for (int i = 0; i < c.count; ++i) {
    const CardLine& line = c.lines[i];
    uint16_t text_bg = radar::kColorBackground;
    if (line.band) {
      // Header band across the card's top, under the rounded corners.
      const int band_top = (i == 0) ? b.top : ly;
      const int band_h = (i == 0) ? ly + c.line_h - b.top : c.line_h;
      s_draw->fillRoundRect(b.left, band_top, w, band_h + radar::kCardRadiusPx,
                            radar::kCardRadiusPx, line.band_color);
      s_draw->fillRect(b.left, ly + c.line_h, w, radar::kCardRadiusPx,
                       radar::kColorBackground);
      text_bg = line.band_color;
    }
    int x = radar::kCenterX - cardLineWidth(line, c.line_h) / 2;
    for (int k = 0; k < line.n; ++k) {
      const CardSeg& s = line.seg[k];
      if (s.text != nullptr) {
        s_draw->setTextColor(s.color, text_bg);
        s_draw->drawString(s.text, x, ly);
        x += s_draw->textWidth(s.text);
      } else {
        drawArrow(x, ly, c.line_h, s.arrow, s.color);
        x += arrowSizePx(c.line_h);
      }
      x += s.gap_after;
    }
    ly += c.line_h;
  }
  for (int i = 0; i < radar::kHighlightRingPx; ++i) {
    s_draw->drawRoundRect(b.left + i, b.top + i, w - 2 * i, h - 2 * i,
                          radar::kCardRadiusPx, border);
  }
}

// ---------------------------------------------------------------------------
// Frame
// ---------------------------------------------------------------------------

/** Shown below the center while the ADS-B data is too old to draw, with
 *  why the last fetch failed and the free memory at the time. */
void drawNoDataNotice() {
  const int status = services::adsb::lastFetchStatus();
  char why[24];
  if (status > 0) {
    snprintf(why, sizeof(why), "adsb.fi HTTP %d", status);
  } else if (status == -1) {
    snprintf(why, sizeof(why), "Can't connect");
  } else if (status == -11) {
    snprintf(why, sizeof(why), "Timed out");
  } else if (status == -1000) {
    snprintf(why, sizeof(why), "Bad response");
  } else {
    snprintf(why, sizeof(why), "Error %d", status);
  }
  char mem[24];
  snprintf(mem, sizeof(mem), "%u KB free",
           services::adsb::lastFetchFreeHeap() / 1024);

  applyTagStyle();
  const int line_h = s_draw->fontHeight();
  const int y = radar::kCenterY - radar::kGridOuterRadius / 2;
  s_draw->setTextDatum(textdatum_t::middle_center);
  s_draw->setTextColor(radar::kColorLabel, radar::kColorBackground);
  s_draw->drawString("No ADS-B data", radar::kCenterX, y - line_h);
  s_draw->setTextColor(radar::kColorCardBorder, radar::kColorBackground);
  s_draw->drawString(why, radar::kCenterX, y);
  s_draw->drawString(mem, radar::kCenterX, y + line_h);
  s_draw->setTextDatum(textdatum_t::top_left);
}

void drawAircraft() {
  initLabelMetrics();

  // Snapshot under the adsb lock (the fetch may run on another thread).
  static services::adsb::Aircraft planes[services::adsb::kMaxAircraft];
  unsigned long base_ms = 0;
  size_t n = services::adsb::snapshotAircraft(
      planes, services::adsb::kMaxAircraft, &base_ms);
  // Feed down (fetches failing while Wi-Fi is up): rather than leave aircraft
  // coasting on old data, show none and say so.
  const bool stale = base_ms != 0 && millis() - base_ms > kAircraftStaleMs;
  if (stale) {
    n = 0;
    drawNoDataNotice();
  }

  // Recorded even with trails off, so turning them on shows history at once.
  recordTrails(planes, n, base_ms);
  const bool flash_on = (millis() / 500) % 2 == 0;

  // Static, like planes[]: the C3 loop task has an 8 KB stack.
  static AircraftDrawItem items[services::adsb::kMaxAircraft];
  static BeyondDotDrawItem dots[services::adsb::kMaxAircraft];
  size_t draw_count = 0;
  size_t dot_count = 0;

  // Nearest emergency anywhere in the fetch area.
  int emergency_index = -1;
  float emergency_km = 0.0f;
  int emergency_y = -1;

  for (size_t i = 0; i < n; ++i) {
    // Dead-reckoned position for smooth motion between fetches.
    float lat = 0.0f;
    float lon = 0.0f;
    extrapolatedLatLon(planes[i], base_ms, &lat, &lon);

    float dx_km = 0.0f;
    float dy_km = 0.0f;
    float dist_km = 0.0f;
    offsetKmFromCenter(lat, lon, &dx_km, &dy_km, &dist_km);

    const bool inside = isInsideOuterRingKm(dist_km);
    int x = 0;
    int y = 0;
    if (inside) {
      latLonToScreen(lat, lon, &x, &y);
    }

    if (isEmergency(planes[i]) &&
        (emergency_index < 0 || dist_km < emergency_km)) {
      emergency_index = static_cast<int>(i);
      emergency_km = dist_km;
      emergency_y = inside ? y : -1;
    }

    if (inside) {
      AircraftDrawItem& item = items[draw_count++];
      item.index = static_cast<uint8_t>(i);
      item.x = static_cast<int16_t>(x);
      item.y = static_cast<int16_t>(y);
      item.dist_sq = distSqFromCenter(x, y);
      item.dist_km = dist_km;
      continue;
    }

    int dot_x = 0;
    int dot_y = 0;
    if (!beyondRingEdgeDotFromLatLon(lat, lon, &dot_x, &dot_y)) {
      continue;
    }
    dots[dot_count].x = static_cast<int16_t>(dot_x);
    dots[dot_count].y = static_cast<int16_t>(dot_y);
    dots[dot_count].dist_sq = distSqFromCenter(dot_x, dot_y);
    dots[dot_count].color = isEmergency(planes[i]) ? emergencyFlashColor(flash_on)
                                                   : aircraftColor(planes[i]);
    ++dot_count;
  }

  // Which aircraft gets the flight card: an emergency, else the nearest inside
  // the first ring. The current pick is kept while it stays near that ring, so
  // two close aircraft don't make the card flicker between them.
  s_card.visible = false;
  int card_item = -1;
  if (radar::option(radar::Option::kFlightCard)) {
    if (emergency_index >= 0) {
      layoutFlightCard(planes[emergency_index], emergency_km, emergency_y, flash_on);
      for (size_t d = 0; d < draw_count; ++d) {
        if (items[d].index == static_cast<size_t>(emergency_index)) {
          card_item = static_cast<int>(d);
        }
      }
    } else {
      const float ring1_km = radar::rangeCurrent().outer_km / radar::kRingCount;
      for (size_t d = 0; d < draw_count; ++d) {
        const auto& p = planes[items[d].index];
        if (s_card_icao != 0 && p.icao == s_card_icao &&
            items[d].dist_km <= ring1_km * 1.15f) {
          card_item = static_cast<int>(d);
          break;
        }
      }
      if (card_item < 0) {
        for (size_t d = 0; d < draw_count; ++d) {
          if (items[d].dist_km <= ring1_km &&
              (card_item < 0 || items[d].dist_km < items[card_item].dist_km)) {
            card_item = static_cast<int>(d);
          }
        }
      }
      if (card_item >= 0) {
        const AircraftDrawItem& it = items[card_item];
        layoutFlightCard(planes[it.index], it.dist_km, it.y, flash_on);
      }
    }
  }
  s_card_icao = s_card.visible ? s_card.plane.icao : 0;

  sortBeyondDotsFarFirst(dots, dot_count);
  for (size_t d = 0; d < dot_count; ++d) {
    drawBeyondRingDot(dots[d].x, dots[d].y, dots[d].color);
  }

  // The card's aircraft: remember it across the sort below.
  const uint32_t card_icao = card_item >= 0 ? planes[items[card_item].index].icao : 0;
  const size_t card_index = card_item >= 0 ? items[card_item].index : SIZE_MAX;

  if (radar::option(radar::Option::kTrails)) {
    for (size_t d = 0; d < draw_count; ++d) {
      const auto& p = planes[items[d].index];
      const Trail* t = p.icao != 0 ? findTrail(p.icao) : nullptr;
      if (t != nullptr) {
        drawTrail(*t, items[d].x, items[d].y, aircraftColor(p));
      }
    }
  }

  sortDrawItemsFarFirst(items, draw_count);
  for (size_t d = 0; d < draw_count; ++d) {
    const size_t i = items[d].index;
    const int x = items[d].x;
    const int y = items[d].y;
    const SymbolShape shape = symbolShape(planes[i]);
    const bool emergency = isEmergency(planes[i]);
    const uint16_t color =
        emergency ? emergencyFlashColor(flash_on) : aircraftColor(planes[i]);
    drawSpeedVector(x, y, planes[i].nose_deg, planes[i].track_deg,
                    planes[i].gs_knots, shape, radar::kColorTrackVector);
    drawAircraftSymbol(x, y, planes[i].nose_deg, shape, color);
    if (emergency) {
      drawRing(x, y, shape.nose + 3, radar::kColorAircraft);
    } else if (i == card_index && planes[i].icao == card_icao) {
      drawRing(x, y, shape.nose + 3, radar::kColorLabel);
    }
  }
  placeAndDrawTags(items, draw_count, planes, flash_on,
                   s_card.visible ? &s_card.box : nullptr, card_index);
  drawFlightCard();
}

void applyCardinalStyle() {
  if (s_cardinal_use_vlw) {
    displayFontSetSmoothSize(*s_draw, s_cardinal_vlw_size);
  } else {
    displayFontSetBitmap(*s_draw, s_cardinal_gfx);
  }
}

void applyScaleStyle() {
  if (s_scale_use_vlw) {
    displayFontSetSmoothSize(*s_draw, s_scale_vlw_size);
  } else {
    displayFontSetBitmap(*s_draw, s_scale_gfx);
  }
}

void drawCardinalLabel(const char* text, int x, int y, textdatum_t datum) {
  applyCardinalStyle();
  s_draw->setTextDatum(datum);
  s_draw->setTextColor(radar::kColorLabel, radar::kColorBackground);
  s_draw->drawString(text, x, y);
}

void drawScaleLabelWithBackground(const char* text, int x, int y) {
  applyScaleStyle();
  s_draw->setTextDatum(textdatum_t::middle_right);

  const int tw = s_draw->textWidth(text);
  const int th = s_draw->fontHeight();
  constexpr int kPadX = 3 * radar::kUiScale;
  constexpr int kPadY = 2 * radar::kUiScale;

  const int left = x - tw - kPadX;
  const int top = y - th / 2 - kPadY;

  s_draw->fillRect(left, top, tw + kPadX * 2, th + kPadY * 2,
                   radar::kColorBackground);
  s_draw->setTextColor(radar::kColorGrid, radar::kColorBackground);
  s_draw->drawString(text, x, y);
}

void drawGridRing(int cx, int cy, int r, uint16_t color) {
  if (r <= 0) {
    return;
  }
  const int thickness =
      std::max(1, static_cast<int>(radar::kGridStrokeHalfWidth * 2.0f));
  for (int i = 0; i < thickness && r - i > 0; ++i) {
    s_draw->drawCircle(cx, cy, r - i, color);
  }
}

void drawRings(int cx, int cy, int outer_radius) {
  for (int i = 1; i <= radar::kRingCount; ++i) {
    const int r = (outer_radius * i) / radar::kRingCount;
    drawGridRing(cx, cy, r, radar::kColorGrid);
  }
}

void drawCrosshairs(int cx, int cy, int radius, uint16_t color) {
  s_draw->drawWideLine(cx, cy - radius, cx, cy + radius,
                       radar::kGridStrokeHalfWidth, color);
  s_draw->drawWideLine(cx - radius, cy, cx + radius, cy,
                       radar::kGridStrokeHalfWidth, color);
}

void drawCenterDot(int cx, int cy) {
  s_draw->fillSmoothCircle(cx, cy, radar::kCenterDotRadius, radar::kColorCenter);
}

void drawCardinalLabels() {
  const int cx = radar::kCenterX;
  const int cy = radar::kCenterY;
  const int edge = radar::kSize - 1;

  drawCardinalLabel("N", cx, radar::kCardinalNorthOffsetY, textdatum_t::top_center);
  drawCardinalLabel("S", cx, edge + radar::kCardinalSouthOffsetY,
                    textdatum_t::bottom_center);
  drawCardinalLabel("W", 0, cy, textdatum_t::middle_left);
  drawCardinalLabel("E", edge, cy, textdatum_t::middle_right);
}

int scaleLabelAnchorX(int cx, int outer_radius) {
  return cx + outer_radius - radar::kScaleGapFromOuterRing;
}

void drawScaleLabel(int cx, int cy, int outer_radius) {
  char scale_label[12];
  radar::formatCurrentRing3Label(scale_label, sizeof(scale_label));
  drawScaleLabelWithBackground(scale_label,
                               scaleLabelAnchorX(cx, outer_radius), cy);
}

/** Sweep angle in degrees, clockwise from north, from the clock: one turn
 *  per kSweepPeriodMs whatever the frame rate. */
float nextSweepAngleDeg() {
  return static_cast<float>(millis() % radar::kSweepPeriodMs) * 360.0f /
         static_cast<float>(radar::kSweepPeriodMs);
}

/** Point on the circle of radius r at bearing deg (clockwise from north). */
void bearingPoint(int cx, int cy, float r, float deg, int* x, int* y) {
  const float a = deg * kDegToRad;
  *x = cx + static_cast<int>(lroundf(r * sinf(a)));
  *y = cy - static_cast<int>(lroundf(r * cosf(a)));
}

template <typename Gfx>
void drawSweep(Gfx& gfx, int cx, int cy, int radius) {
  const float beam = nextSweepAngleDeg();
  const int steps = radar::kSweepTrailDeg / radar::kSweepStepDeg;
  // Afterglow: thin wedges from the beam backwards, dimmer each step. Each
  // wedge starts a little before the previous one ended so no seams show.
  for (int i = steps - 1; i >= 0; --i) {
    const float t = 1.0f - static_cast<float>(i) / static_cast<float>(steps);
    const float k = t * t;  // fades fast at first, then lingers faintly
    const uint8_t g = static_cast<uint8_t>(
        radar::kBgG + (radar::kSweepTrailPeakG - radar::kBgG) * k);
    const uint8_t rb = static_cast<uint8_t>(radar::kBgR * (1.0f - k));
    const uint16_t color = gfx.color565(rb, g, rb);
    const float a0 = beam - static_cast<float>((i + 1) * radar::kSweepStepDeg);
    const float a1 = beam - static_cast<float>(i * radar::kSweepStepDeg) + 0.5f;
    int x0, y0, x1, y1;
    bearingPoint(cx, cy, static_cast<float>(radius), a0, &x0, &y0);
    bearingPoint(cx, cy, static_cast<float>(radius), a1, &x1, &y1);
    gfx.fillTriangle(cx, cy, x0, y0, x1, y1, color);
  }
  int bx, by;
  bearingPoint(cx, cy, static_cast<float>(radius), beam, &bx, &by);
  gfx.drawLine(cx, cy, bx, by,
               gfx.color565(radar::kSweepBeamRB, radar::kSweepBeamG, radar::kSweepBeamRB));
}

template <typename Gfx>
void drawStaticGrid(Gfx& gfx) {
  initLabelMetrics();
  const DrawScope scope(gfx);
  displayFontEnsureLoaded(gfx);
  const int cx = radar::kCenterX;
  const int cy = radar::kCenterY;
  const int grid_r = radar::kGridOuterRadius;

  gfx.fillScreen(radar::kColorBackground);
  if (radar::option(radar::Option::kSweep)) {
    drawSweep(gfx, cx, cy, grid_r);
  }
  drawRings(cx, cy, grid_r);
  drawCrosshairs(cx, cy, grid_r, radar::kColorGrid);
  initPalette();
  runway::drawLargeAirportRunways(gfx);
  drawCenterDot(cx, cy);
  drawCardinalLabels();
  drawScaleLabel(cx, cy, grid_r);
  gfx.setTextDatum(textdatum_t::top_left);
}

bool ensureFrameSprite() {
  if (s_frame_ready) {
    return true;
  }
  s_frame.setColorDepth(lgfx::color_depth_t::rgb332_1Byte);
  if (!s_frame.createSprite(radar::kSize, radar::kSize)) {
    Serial.println("radar: frame sprite alloc failed");
    return false;
  }
  s_frame_ready = true;
  return true;
}

// Double-buffered frame: composite the grid AND aircraft into the off-screen
// sprite, then blit it to the panel in a single pushSprite. Because the panel
// is updated in one pass, labels never show an erase/redraw gap — no flicker.
void renderFrame() {
  drawStaticGrid(s_frame);  // opens its own DrawScope(s_frame)
  {
    const DrawScope scope(s_frame);
    drawAircraft();
  }
  const uint32_t t0 = micros();
  s_frame.pushSprite(0, 0);
  s_last_push_us = micros() - t0;
  tft.setTextDatum(textdatum_t::top_left);
}

#if defined(BOARD_CROWPANEL21)
// tft is already an off-screen canvas here, so draw into it and present.
void renderToCanvas() {
  const DrawScope scope(tft);
  drawStaticGrid(tft);
  drawAircraft();
  tft.setTextDatum(textdatum_t::top_left);
  displayPresent();
}
#endif

}  // namespace

void radarDisplayDraw() {
  initPalette();
  initLabelMetrics();

#if defined(BOARD_CROWPANEL21)
  renderToCanvas();
  return;
#endif

  if (ensureFrameSprite()) {
    renderFrame();
    return;
  }

  // Fallback when the sprite can't be allocated: draw straight to the panel.
  const DrawScope scope(tft);
  drawStaticGrid(tft);
  drawAircraft();
  tft.setTextDatum(textdatum_t::top_left);
}

uint32_t radarDisplayLastPushUs() { return s_last_push_us; }

void radarDisplayRefreshAircraft() {
  initPalette();

#if defined(BOARD_CROWPANEL21)
  initLabelMetrics();
  renderToCanvas();
  return;
#endif

  if (ensureFrameSprite()) {
    renderFrame();
    return;
  }

  radarDisplayDraw();
}

}  // namespace ui
