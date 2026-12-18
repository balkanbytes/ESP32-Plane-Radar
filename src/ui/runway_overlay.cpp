#include "ui/runway_overlay.h"

#include <lgfx/v1/lgfx_fonts.hpp>

#include <algorithm>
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
constexpr size_t kMaxAirportLabels = 32;

/** Airport label boxes drawn this frame (aircraft tags steer around them). */
LabelBox s_label_boxes[kMaxAirportLabels];
size_t s_label_box_count = 0;

bool s_in_range[data::large_airports::kAirportCount];
bool s_label_pending[data::large_airports::kAirportCount];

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

/** Screen-space box (inclusive bounds). */
struct ScreenBox {
  int left;
  int top;
  int right;
  int bottom;
};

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

bool overlapsPlacedLabel(const LabelBox& b) {
  for (size_t i = 0; i < s_label_box_count; ++i) {
    const LabelBox& o = s_label_boxes[i];
    if (b.left < o.right && o.left < b.right && b.top < o.bottom && o.top < b.bottom) {
      return true;
    }
  }
  return false;
}

/**
 * ICAO label beside (not on) the airport's runways: preferably on the side
 * facing away from the radar center, else the next side that is on screen and
 * clear of other airport labels.
 */
void drawAirportLabel(lgfx::LGFXBase& gfx, const char* ident,
                      const ScreenBox& runways) {
  const int tw = gfx.textWidth(ident);
  const int th = gfx.fontHeight();
  constexpr int kPadX = 2 * radar::kUiScale;
  constexpr int kPadY = 1 * radar::kUiScale;
  const int w = tw + kPadX * 2;
  const int h = th + kPadY;
  const int gap = radar::kRunwayLabelGapPx;
  const int mid_x = (runways.left + runways.right) / 2;
  const int mid_y = (runways.top + runways.bottom) / 2;

  auto above = [&] { return LabelBox{mid_x - w / 2, runways.top - gap - h, mid_x - w / 2 + w, runways.top - gap}; };
  auto below = [&] { return LabelBox{mid_x - w / 2, runways.bottom + gap, mid_x - w / 2 + w, runways.bottom + gap + h}; };
  auto left = [&] { return LabelBox{runways.left - gap - w, mid_y - h / 2, runways.left - gap, mid_y - h / 2 + h}; };
  auto right = [&] { return LabelBox{runways.right + gap, mid_y - h / 2, runways.right + gap + w, mid_y - h / 2 + h}; };

  const int ox = mid_x - radar::kCenterX;
  const int oy = mid_y - radar::kCenterY;
  const LabelBox vert_out = oy < 0 ? above() : below();
  const LabelBox vert_in = oy < 0 ? below() : above();
  const LabelBox horiz_out = ox < 0 ? left() : right();
  const LabelBox horiz_in = ox < 0 ? right() : left();
  LabelBox order[4];
  if (std::abs(oy) >= std::abs(ox)) {
    order[0] = vert_out; order[1] = horiz_out; order[2] = horiz_in; order[3] = vert_in;
  } else {
    order[0] = horiz_out; order[1] = vert_out; order[2] = vert_in; order[3] = horiz_in;
  }

  LabelBox box = order[0];
  for (const LabelBox& cand : order) {
    if (labelBoxInsideDisc(cand) && !overlapsPlacedLabel(cand)) {
      box = cand;
      break;
    }
  }

  gfx.fillRect(box.left, box.top, w, h, radar::kColorBackground);
  if (s_label_box_count < kMaxAirportLabels) {
    s_label_boxes[s_label_box_count++] = box;
  }
  gfx.setTextColor(radar::kColorRunwayLabel, radar::kColorBackground);
  gfx.setTextDatum(textdatum_t::top_left);
  gfx.drawString(ident, box.left + kPadX, box.top + kPadY);
}

bool drawRunwayLine(lgfx::LGFXBase& gfx, const data::large_airports::Runway& rw,
                    ScreenBox* drawn) {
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

  clipPointToOuterRing(x0, y0, &x1, &y1);
  clipPointToOuterRing(x1, y1, &x0, &y0);

  gfx.drawWideLine(x0, y0, x1, y1, radar::kRunwayLineHalfWidth,
                   radar::kColorRunway);
  const int stroke = static_cast<int>(radar::kRunwayLineHalfWidth + 0.5f);
  drawn->left = std::min(x0, x1) - stroke;
  drawn->right = std::max(x0, x1) + stroke;
  drawn->top = std::min(y0, y1) - stroke;
  drawn->bottom = std::max(y0, y1) + stroke;
  return true;
}

}  // namespace

size_t airportLabelCount() { return s_label_box_count; }

const LabelBox& airportLabel(size_t i) { return s_label_boxes[i]; }

void drawLargeAirportRunways(lgfx::LGFXBase& gfx) {
  s_label_box_count = 0;
  if (!radar::showRunways()) {
    return;
  }
  displayFontEnsureLoaded(gfx);
  const float radius_km = radar::fetchRadiusKm();

  uint16_t label_airports[kMaxAirportLabels];
  ScreenBox label_runways[kMaxAirportLabels];
  size_t label_count = 0;

  for (size_t i = 0; i < data::large_airports::kAirportCount; ++i) {
    s_in_range[i] = false;
    s_label_pending[i] = false;
  }

  for (size_t i = 0; i < data::large_airports::kRunwayCount; ++i) {
    const auto& rw = data::large_airports::kRunways[i];
    const uint16_t ap_idx = rw.airport_idx;
    if (!s_in_range[ap_idx]) {
      const auto& ap = data::large_airports::kAirports[ap_idx];
      float dx_km = 0.0f;
      float dy_km = 0.0f;
      float dist_km = 0.0f;
      offsetKmFromCenter(e7ToDeg(ap.lat_e7), e7ToDeg(ap.lon_e7), &dx_km, &dy_km,
                         &dist_km);
      s_in_range[ap_idx] = (dist_km <= radius_km);
    }
    if (!s_in_range[ap_idx]) {
      continue;
    }
    ScreenBox seg;
    if (!drawRunwayLine(gfx, rw, &seg)) {
      continue;
    }
    if (!s_label_pending[ap_idx] && label_count < kMaxAirportLabels) {
      s_label_pending[ap_idx] = true;
      label_airports[label_count] = ap_idx;
      label_runways[label_count] = seg;
      ++label_count;
    } else {
      for (size_t k = 0; k < label_count; ++k) {
        if (label_airports[k] == ap_idx) {
          ScreenBox& b = label_runways[k];
          b.left = std::min(b.left, seg.left);
          b.top = std::min(b.top, seg.top);
          b.right = std::max(b.right, seg.right);
          b.bottom = std::max(b.bottom, seg.bottom);
          break;
        }
      }
    }
  }

  if (label_count == 0) {
    return;
  }

  initRunwayLabelStyle(gfx);
  applyRunwayLabelStyle(gfx);
  for (size_t i = 0; i < label_count; ++i) {
    drawAirportLabel(gfx, data::large_airports::kAirports[label_airports[i]].ident,
                     label_runways[i]);
  }
}

}  // namespace ui::runway
