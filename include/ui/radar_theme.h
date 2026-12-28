#pragma once

#include <cstdint>

namespace ui::radar {

#if defined(BOARD_CROWPANEL21)

// 480×480 layout (CrowPanel 2.1"). Geometry is 2× the 240 px design; text is
// ~1.75×, so labels are larger on the desk but take less of the dial than on
// the 1.28" screen.
constexpr int kUiScale = 2;
constexpr int kSize = 480;
constexpr int kCenterX = kSize / 2;
constexpr int kCenterY = kSize / 2;

constexpr int kGridOuterRadius = 214;
constexpr int kCardinalNorthOffsetY = -2;
constexpr int kCardinalSouthOffsetY = 5;
constexpr int kScaleGapFromOuterRing = 12;
constexpr int kCardinalLabelHeightPx = 25;
constexpr int kScaleBelowCardinalPx = 5;
constexpr int kRingCount = 4;
constexpr float kGridStrokeHalfWidth = 1.5f;
constexpr int kCenterDotRadius = 4;

constexpr int kAircraftNoseLenPx = 16;
constexpr int kAircraftTailLenPx = 6;
constexpr int kAircraftTailHalfPx = 8;
constexpr float kAircraftTrackHorizonSec = 60.0f;
constexpr int kAircraftSpeedLineMinPx = 4;
constexpr float kAircraftTrackRefOuterKm = 13.3f;
constexpr float kAircraftTrackLengthScale = 1.5f / 5.0f;
constexpr float kAircraftTrackLineHalfWidth = 1.5f;

constexpr float kRunwayLineWidthPx = 3.0f;
constexpr float kRunwayLineHalfWidth = kRunwayLineWidthPx * 0.5f;
/** Airport ICAO labels: smaller than the N/S/E/W letters. */
constexpr int kRunwayLabelHeightPx = 20;
constexpr int kRunwayLabelGapPx = 6;
/** How far an airport label keeps from extended runway centerlines (px). */
constexpr int kRunwayLabelApproachClearPx = 12;
constexpr int kAircraftLabelGapPx = 3;
constexpr int kAircraftInsideRingInsetPx =
    kAircraftNoseLenPx + kAircraftTailHalfPx + 2;

constexpr int kBeyondRingDotRadiusPx = 7;
constexpr int kBeyondRingScreenMarginPx = 4;
constexpr int kAircraftTagLabelHeightPx = 23;
/** Trail stroke (drawWideLine half-width). */
constexpr float kTrailLineHalfWidth = 1.0f;
/** Helicopter rotor stroke (drawWideLine half-width). */
constexpr float kRotorLineHalfWidth = 1.25f;
/** Flight card: gap from the panel edge, inner padding, corner radius (px). */
constexpr int kCardEdgeInsetPx = 50;
constexpr int kCardPadXPx = 10;
constexpr int kCardPadYPx = 5;
constexpr int kCardRadiusPx = 10;
/** Space between text and a climb/descent or route arrow (px). */
constexpr int kArrowGapPx = 4;
/** Highlight ring stroke count (px) around the card's aircraft. */
constexpr int kHighlightRingPx = 2;

#else  // 240×240 layout (C3 Super Mini + GC9A01)

constexpr int kUiScale = 1;
constexpr int kSize = 240;
constexpr int kCenterX = kSize / 2;
constexpr int kCenterY = kSize / 2;

/** Outermost grid ring (inside edge labels). */
constexpr int kGridOuterRadius = 107;

/** N: offset from top edge (top_center, negative = up). */
constexpr int kCardinalNorthOffsetY = -1;
/** S: offset from bottom edge (bottom_center, positive = down). */
constexpr int kCardinalSouthOffsetY = 3;

/** Gap between scale label right edge and outer ring on the east spoke (px). */
constexpr int kScaleGapFromOuterRing = 6;

/** Target cap height (px) for N/S/E/W. */
constexpr int kCardinalLabelHeightPx = 14;
/** Scale label is this many px shorter than cardinals. */
constexpr int kScaleBelowCardinalPx = 3;

constexpr int kRingCount = 4;

/** Shared grid stroke: drawWideLine half-width (~2 px total); rings use the same px count. */
constexpr float kGridStrokeHalfWidth = 1.0f;

constexpr int kCenterDotRadius = 2;

/** Filled aircraft symbol (nose triangle). */
constexpr int kAircraftNoseLenPx = 8;
constexpr int kAircraftTailLenPx = 3;
constexpr int kAircraftTailHalfPx = 4;
/** Track vector: ground distance covered in this many seconds at current gs. */
constexpr float kAircraftTrackHorizonSec = 60.0f;
/** Minimum visible vector when gs > 0 (px). */
constexpr int kAircraftSpeedLineMinPx = 2;
/** Track line length uses this outer_km, not the active range preset. */
constexpr float kAircraftTrackRefOuterKm = 13.3f;
/** Shorter than full 60 s horizon at ref scale; ×1.5 length boost applied. */
constexpr float kAircraftTrackLengthScale = 1.5f / 5.0f;
/** drawWideLine half-width for speed vectors (~2 px total). */
constexpr float kAircraftTrackLineHalfWidth = 1.0f;

constexpr float kRunwayLineWidthPx = 2.0f;
constexpr float kRunwayLineHalfWidth = kRunwayLineWidthPx * 0.5f;
/** Airport ICAO labels: smaller than the N/S/E/W letters. */
constexpr int kRunwayLabelHeightPx = 11;
constexpr int kRunwayLabelGapPx = 3;
/** How far an airport label keeps from extended runway centerlines (px):
 *  6 px is ~750 m at the 6 mi range, tucking KBED's label under its runways. */
constexpr int kRunwayLabelApproachClearPx = 6;
/** Gap from triangle edge to tag block (px). */
constexpr int kAircraftLabelGapPx = 1;
/** Keep symbol centroid inside outer ring by at least this inset (px). */
constexpr int kAircraftInsideRingInsetPx =
    kAircraftNoseLenPx + kAircraftTailHalfPx + 1;

/** Beyond-ring traffic: bearing cues on screen rim (correct direction, fixed radius). */
constexpr int kBeyondRingDotRadiusPx = 4;
constexpr int kBeyondRingScreenMarginPx = 2;
/** Target cap height (px) for aircraft tags (bold, slightly above scale label). */
constexpr int kAircraftTagLabelHeightPx = 13;
/** Trail stroke: 0 = 1 px drawLine. */
constexpr float kTrailLineHalfWidth = 0.0f;
/** Helicopter rotor stroke (drawWideLine half-width). */
constexpr float kRotorLineHalfWidth = 0.75f;
/** Flight card: gap from the panel edge, inner padding, corner radius (px). */
constexpr int kCardEdgeInsetPx = 25;
constexpr int kCardPadXPx = 5;
constexpr int kCardPadYPx = 2;
constexpr int kCardRadiusPx = 5;
/** Space between text and a climb/descent or route arrow (px). */
constexpr int kArrowGapPx = 2;
/** Highlight ring stroke count (px) around the card's aircraft. */
constexpr int kHighlightRingPx = 1;

#endif  // BOARD_CROWPANEL21

/**
 * Radar sweep: a faint beam turning clockwise from north, with a dim green
 * afterglow over kSweepTrailDeg behind it. Drawn under the rings, runways and
 * aircraft. Pure green (R == B) so the panel's red/blue swap doesn't change it.
 * The beam moves the same angle every frame (one turn per kSweepPeriodMs at the
 * sweep frame rate), so uneven frame times slow it a touch instead of making it
 * jump.
 */
constexpr unsigned long kSweepPeriodMs = 6000;
constexpr int kSweepTrailDeg = 30;
constexpr int kSweepStepDeg = 3;          // afterglow drawn as wedges this wide
constexpr uint8_t kSweepTrailPeakG = 80;  // afterglow green right behind the beam
constexpr uint8_t kSweepBeamRB = 0;
constexpr uint8_t kSweepBeamG = 150;      // beam: about as bright as the rings

/** RGB565 palette targets (applied in initPalette). */
constexpr uint8_t kBgR = 4;
constexpr uint8_t kBgG = 10;
constexpr uint8_t kBgB = 28;
constexpr uint8_t kGridR = 16;
constexpr uint8_t kGridG = 100;
constexpr uint8_t kGridB = 32;
constexpr uint8_t kAircraftR = 255;
constexpr uint8_t kAircraftG = 0;
constexpr uint8_t kAircraftB = 0;
/**
 * Altitude bands for the aircraft symbol (portal: "Color aircraft by
 * altitude"). Below kAltBandLowMaxFt the symbol keeps kAircraft (red): traffic
 * you can usually see from the ground. Mid is bright green, cruise (at or
 * above FL180) is white. Both have R == B, so they look the same whether or
 * not the panel swaps red and blue (the GC9A01 build pre-swaps red only).
 */
constexpr int32_t kAltBandLowMaxFt = 5000;
constexpr int32_t kAltBandMidMaxFt = 18000;
constexpr uint8_t kAircraftMidR = 70;
constexpr uint8_t kAircraftMidG = 255;
constexpr uint8_t kAircraftMidB = 70;
constexpr uint8_t kAircraftHighR = 235;
constexpr uint8_t kAircraftHighG = 235;
constexpr uint8_t kAircraftHighB = 235;
constexpr uint8_t kTrackR = 255;
constexpr uint8_t kTrackG = 0;
constexpr uint8_t kTrackB = 255;
constexpr uint8_t kTagTypeR = 255;
constexpr uint8_t kTagTypeG = 200;
constexpr uint8_t kTagTypeB = 0;
constexpr uint8_t kTagAltR = 90;
constexpr uint8_t kTagAltG = 200;
constexpr uint8_t kTagAltB = 255;
constexpr uint8_t kRunwayR = 56;
constexpr uint8_t kRunwayG = 150;
constexpr uint8_t kRunwayB = 170;
/** Lighter teal for ICAO labels (vs runway lines). */
constexpr uint8_t kRunwayLabelR = 110;
constexpr uint8_t kRunwayLabelG = 210;
constexpr uint8_t kRunwayLabelB = 230;

/** Fixes kept per aircraft trail (one per fetch: 12 x 5 s = 1 minute). */
constexpr int kTrailPoints = 12;
/** Climb/descent arrow when |vertical rate| is at least this (ft/min). */
constexpr int kClimbArrowMinFpm = 300;
/** Military callsign color. R == B, so it reads the same on R/B-swapped panels. */
constexpr uint8_t kMilitaryR = 255;
constexpr uint8_t kMilitaryG = 140;
constexpr uint8_t kMilitaryB = 255;
/** Flight card border (neutral gray). */
constexpr uint8_t kCardBorderR = 150;
constexpr uint8_t kCardBorderG = 150;
constexpr uint8_t kCardBorderB = 150;

extern uint16_t kColorBackground;
extern uint16_t kColorGrid;
extern uint16_t kColorLabel;
extern uint16_t kColorCenter;
extern uint16_t kColorAircraft;
extern uint16_t kColorAircraftMid;
extern uint16_t kColorAircraftHigh;
extern uint16_t kColorTrackVector;
extern uint16_t kColorTagType;
extern uint16_t kColorTagAltitude;
extern uint16_t kColorRunway;
extern uint16_t kColorRunwayLabel;
extern uint16_t kColorMilitary;
extern uint16_t kColorCardBorder;

}  // namespace ui::radar
