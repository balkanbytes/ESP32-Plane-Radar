/**
 * Plane Radar — WiFi setup, then radar UI on the round GC9A01 display.
 */

#include <Arduino.h>
#include <WiFi.h>

#include "config.h"
#include "hardware/display.h"
#if defined(BOARD_CROWPANEL21)
#include "hardware/crowpanel21_io.h"
#endif
#include "services/adsb_client.h"
#include "services/flight_routes.h"
#include "services/radar_location.h"
#include "services/second_network.h"
#include "services/wifi_setup.h"
#include "ui/radar_display.h"
#include "ui/radar_range.h"
#include "ui/status_screens.h"

namespace {

bool g_radar_visible = false;
unsigned long g_wifi_down_since = 0;
unsigned long g_last_reconnect_ms = 0;
unsigned long g_last_redraw_ms = 0;

// Frame timing for the serial log: frames drawn, total and worst draw time.
uint32_t g_frames = 0;
uint32_t g_frame_us_total = 0;
uint32_t g_frame_us_max = 0;
uint32_t g_push_us_total = 0;
unsigned long g_frame_stats_since = 0;

void noteFrameTime(uint32_t us) {
  ++g_frames;
  g_frame_us_total += us;
  g_push_us_total += ui::radarDisplayLastPushUs();
  g_frame_us_max = us > g_frame_us_max ? us : g_frame_us_max;
  const unsigned long now = millis();
  if (g_frame_stats_since == 0) {
    g_frame_stats_since = now;
  }
  const unsigned long span = now - g_frame_stats_since;
  if (span >= config::kFrameStatsIntervalMs) {
    Serial.printf("display: %.1f fps, frame %lu ms avg (%lu draw + %lu send), %lu ms max%s\n",
                  g_frames * 1000.0f / span,
                  static_cast<unsigned long>(g_frame_us_total / g_frames / 1000),
                  static_cast<unsigned long>((g_frame_us_total - g_push_us_total) / g_frames / 1000),
                  static_cast<unsigned long>(g_push_us_total / g_frames / 1000),
                  static_cast<unsigned long>(g_frame_us_max / 1000),
                  ui::radar::option(ui::radar::Option::kSweep) ? " (sweep on)" : "");
    g_frames = 0;
    g_frame_us_total = 0;
    g_frame_us_max = 0;
    g_push_us_total = 0;
    g_frame_stats_since = now;
  }
}

void showRadarIfConnected() {
  if (WiFi.status() != WL_CONNECTED) {
    g_radar_visible = false;
    return;
  }
  ui::radarDisplayDraw();
  g_radar_visible = true;
}

void onRangeTap() {
  ui::radar::rangeNext();
  char range_label[12];
  ui::radar::formatCurrentRing3Label(range_label, sizeof(range_label));
  Serial.printf("Range: %s (outer ~%.0f km)\n", range_label,
                ui::radar::rangeCurrent().outer_km);

  if (g_radar_visible && WiFi.status() == WL_CONNECTED) {
    ui::radarDisplayDraw();
  }
}

#if defined(BOARD_CROWPANEL21)
/** Knob: clockwise zooms out (larger range), counter-clockwise zooms in. */
void handleKnobRotation() {
  const int steps = crowpanel::knobConsumeSteps();
  if (steps == 0 || !ui::radar::rangeStep(steps)) {
    return;
  }
  char range_label[12];
  ui::radar::formatCurrentRing3Label(range_label, sizeof(range_label));
  Serial.printf("Range: %s (outer ~%.0f km)\n", range_label,
                ui::radar::rangeCurrent().outer_km);
  if (g_radar_visible && WiFi.status() == WL_CONNECTED) {
    ui::radarDisplayDraw();
  }
}
#endif

void handleBootButton() {
  bootButtonPollLongPress();
  if (bootButtonConsumeTap()) {
    onRangeTap();
  }
#if defined(BOARD_CROWPANEL21)
  handleKnobRotation();
#endif
}

// ADS-B fetch runs on its own task: the HTTPS request blocks for ~1-2 s, and
// keeping it off the main loop lets the radar keep redrawing (dead-reckoned) at
// 4 Hz throughout. The task publishes into the shared aircraft buffer under a
// lock; the render loop reads a snapshot.
//
// Route lookups (adsbdb.com) use the wait between fetches: a few per cycle,
// none started late in the wait, so the adsb.fi cadence stays the same.
//
// Self-recovery: if fetches have worked since boot and then fail for
// kFetchFailRestartMs with Wi-Fi up, restart. Long-running TLS on the C3 can
// end with no heap block big enough for a new session, and only a restart
// clears that. Never restarts if no fetch has worked since boot (service down
// or blocked), so an outage can't turn into a reboot loop.
void adsbFetchTask(void*) {
  unsigned long last_ok_ms = 0;
  bool ever_ok = false;
  for (;;) {
    bool fetched = false;
    if (WiFi.status() == WL_CONNECTED) {
      fetched = services::adsb::fetchUpdate(services::location::lat(),
                                            services::location::lon(),
                                            ui::radar::fetchRadiusKm());
      if (fetched) {
        last_ok_ms = millis();
        ever_ok = true;
      } else if (ever_ok && millis() - last_ok_ms > config::kFetchFailRestartMs) {
        Serial.printf("adsb: no data for %lu s, restarting\n",
                      config::kFetchFailRestartMs / 1000);
        delay(200);
        ESP.restart();
      }
    } else {
      last_ok_ms = millis();  // Wi-Fi outages are handled by the reconnect logic
    }
    const unsigned long wait_start = millis();

    if (fetched && ui::radar::option(ui::radar::Option::kRoutes)) {
      // This task is the list's only writer, so it can read it without a copy.
      services::routes::lookupPending(
          services::adsb::aircraftList(), services::adsb::aircraftCount(),
          services::location::lat(), services::location::lon(),
          config::kRouteLookupsPerCycle,
          wait_start + config::kRouteLookupWindowMs);
    }

    const unsigned long spent = millis() - wait_start;
    const unsigned long wait = config::kAdsbFetchIntervalMs > spent
                                   ? config::kAdsbFetchIntervalMs - spent
                                   : 0;
    vTaskDelay(pdMS_TO_TICKS(wait));
  }
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println();
  Serial.println("Plane Radar");

  bootButtonInit();
  displayInit();
  if (wifiShowsSetupScreenOnBoot()) {
    statusScreenPortal();
  }
  services::location::init();
  services::second_network::load();
  ui::radar::rangeInit();
  services::adsb::init();
  services::routes::init();

  if (wifiSetupConnect()) {
    showRadarIfConnected();
  }

  // Start the background ADS-B fetch (pinned to core 0, away from the render
  // loop on core 1). It checks Wi-Fi state each cycle.
  // 12 KB (was 16 KB, which comes out of the heap): the field log measured a
  // peak of 8.6 KB, 4.3 KB of it the parse buffer that is now static. That
  // leaves ~7 KB of margin; a stack overflow would reboot the board.
  xTaskCreatePinnedToCore(adsbFetchTask, "adsb", 12288, nullptr, 1, nullptr, 0);
}

void loop() {
  handleBootButton();
  wifiLoop();

  if (WiFi.status() != WL_CONNECTED) {
    if (g_radar_visible) {
      Serial.println("WiFi lost — will reconnect");
      g_radar_visible = false;
    }

    if (g_wifi_down_since == 0) {
      g_wifi_down_since = millis();
    }

    const unsigned long down_ms = millis() - g_wifi_down_since;
    if (down_ms >= config::kWifiDownGraceMs &&
        millis() - g_last_reconnect_ms >= config::kWifiReconnectIntervalMs) {
      g_last_reconnect_ms = millis();
      if (wifiReconnect()) {
        g_wifi_down_since = 0;
        showRadarIfConnected();
      }
    }
  } else {
    g_wifi_down_since = 0;
    if (!g_radar_visible) {
      showRadarIfConnected();
    } else if (millis() - g_last_redraw_ms >= (ui::radar::option(ui::radar::Option::kSweep)
                                                   ? config::kSweepRedrawIntervalMs
                                                   : config::kRadarRedrawIntervalMs)) {
      // Redraw at 4 Hz with dead-reckoned positions; the ADS-B fetch runs on
      // its own task (adsbFetchTask).
      g_last_redraw_ms = millis();
      const uint32_t t0 = micros();
      ui::radarDisplayRefreshAircraft();
      noteFrameTime(micros() - t0);
    }
  }

  delay(10);
}
