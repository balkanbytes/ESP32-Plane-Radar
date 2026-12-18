#include "services/wifi_setup.h"

#include <WiFi.h>
#include <WiFiManager.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include <Preferences.h>
#include <esp_system.h>
#include <esp_wifi.h>

#ifdef WM_MDNS
#include <ESPmDNS.h>
#endif

#include "config.h"
#if defined(BOARD_CROWPANEL21)
#include "hardware/crowpanel21_io.h"
#endif
#include "services/radar_location.h"
#include "ui/radar_range.h"
#include "ui/status_screens.h"

portMUX_TYPE s_boot_mux = portMUX_INITIALIZER_UNLOCKED;
volatile bool s_boot_tap_pending = false;
volatile bool s_boot_is_down = false;
volatile unsigned long s_boot_down_ms = 0;
bool s_long_press_handled = false;
bool s_boot_interrupt_attached = false;

#if !defined(BOARD_CROWPANEL21)
void IRAM_ATTR onBootButtonIsr() {
  const bool down = digitalRead(config::kBootPin) == LOW;
  const unsigned long now = millis();
  portENTER_CRITICAL_ISR(&s_boot_mux);
  if (down) {
    s_boot_is_down = true;
    s_boot_down_ms = now;
  } else if (s_boot_is_down) {
    const unsigned long held = now - s_boot_down_ms;
    if (held >= config::kBootTapMinMs && held < config::kBootResetHoldMs) {
      s_boot_tap_pending = true;
    }
    s_boot_is_down = false;
  }
  portEXIT_CRITICAL_ISR(&s_boot_mux);
}

void initBootButton() {
  pinMode(config::kBootPin, INPUT_PULLUP);
  if (s_boot_interrupt_attached) {
    return;
  }
  attachInterrupt(digitalPinToInterrupt(static_cast<uint8_t>(config::kBootPin)),
                  onBootButtonIsr, CHANGE);
  s_boot_interrupt_attached = true;
}
#else
// CrowPanel: the knob push switch sits on the PCF8574, so a sampling task
// replaces the GPIO interrupt (see hardware/crowpanel21_io.cpp).
void initBootButton() { crowpanel::inputStart(); }
#endif

namespace {

/** Separate from planeradar prefs (rangeInit) to avoid NVS handle conflicts. */
constexpr char kWifiPrefsNamespace[] = "wifi";
constexpr char kPrefsForcePortalKey[] = "portal";

bool s_force_config_portal = false;
WiFiManager s_wm;
bool s_wm_configured = false;

void ensureWifiManager();
void startLanWebPortal();
void stopLanWebPortal();
bool wifiLinkUp();

// --- Portal settings (shown on the Wi-Fi page and on the Setup page) ---

constexpr int kLocParamLen = 48;
WiFiManagerParameter s_param_loc(
    "radar_loc", "Home location (lat, lon)", "", kLocParamLen,
    "type='text' autocomplete='off' autocapitalize='off' "
    "placeholder='42.50480, -71.19560'");
WiFiManagerParameter s_loc_hint(
    "<div style='font-size:.85em;text-align:left;opacity:.75'>Paste from Google "
    "Maps: right-click (or long-press) your home and click the coordinates to "
    "copy them. Apple Maps format (42.5048&deg; N, 71.1956&deg; W) works too."
    "</div>");

// Range: a <select> (raw HTML) that writes into a hidden parameter, because
// WiFiManager only reads <input> fields it rendered itself.
char s_range_select_html[640] = "";
WiFiManagerParameter s_range_select(s_range_select_html);
WiFiManagerParameter s_param_range("radar_range", "", "10", 4, "type='hidden'",
                                   WFM_NO_LABEL);

char s_miles_checkbox_attrs[32] = "type=\"checkbox\"";
WiFiManagerParameter s_param_miles("use_miles", "Display distances in miles", "T", 2,
                                   s_miles_checkbox_attrs, WFM_LABEL_AFTER);

char s_runways_checkbox_attrs[32] = "type=\"checkbox\"";
WiFiManagerParameter s_param_runways("show_runways", "Show airport runways", "T", 2,
                                     s_runways_checkbox_attrs, WFM_LABEL_AFTER);

char s_altcolors_checkbox_attrs[32] = "type=\"checkbox\"";
WiFiManagerParameter s_param_altcolors("alt_colors",
                                       "Color aircraft by altitude", "T", 2,
                                       s_altcolors_checkbox_attrs, WFM_LABEL_AFTER);

/** One checkbox per ui::radar::Option, in enum order. */
char s_option_attrs[][32] = {"type=\"checkbox\"", "type=\"checkbox\"",
                             "type=\"checkbox\""};
WiFiManagerParameter s_option_params[] = {
    WiFiManagerParameter("opt_trails", "Show aircraft trails", "T", 2,
                         s_option_attrs[0], WFM_LABEL_AFTER),
    WiFiManagerParameter("opt_card", "Show a flight card for the nearest aircraft",
                         "T", 2, s_option_attrs[1], WFM_LABEL_AFTER),
    WiFiManagerParameter("opt_routes", "Look up routes (adsbdb.com)", "T", 2,
                         s_option_attrs[2], WFM_LABEL_AFTER),
};
constexpr size_t kOptionCount = static_cast<size_t>(ui::radar::Option::kCount);
static_assert(sizeof(s_option_params) / sizeof(s_option_params[0]) == kOptionCount,
              "one checkbox per display option");
static_assert(sizeof(s_option_attrs) / sizeof(s_option_attrs[0]) == kOptionCount,
              "one attribute buffer per display option");

/** "Setup" button: settings only, saved without touching the Wi-Fi connection. */
constexpr char kSetupMenuHtml[] =
    "<form action='/param' method='get'><button>Setup (location, range, "
    "display)</button></form><br/>\n";

void buildRangeSelectHtml() {
  const int current_km = ui::radar::rangeCurrentRing3Km();
  size_t used = static_cast<size_t>(snprintf(
      s_range_select_html, sizeof(s_range_select_html),
      "<br/><label for='rr_sel'>Radar range (ring label)</label>"
      "<select id='rr_sel' onchange=\"document.getElementById('radar_range')"
      ".value=this.value\">"));
  for (size_t i = 0; i < ui::radar::kRangePresetCount && used < sizeof(s_range_select_html);
       ++i) {
    const int km = static_cast<int>(lroundf(ui::radar::kRangePresets[i].ring3_km));
    const int mi = static_cast<int>(lroundf(ui::radar::kRangePresets[i].ring3_km /
                                            1.609344f));
    used += static_cast<size_t>(snprintf(
        s_range_select_html + used, sizeof(s_range_select_html) - used,
        "<option value='%d'%s>%d km / %d mi</option>", km,
        km == current_km ? " selected" : "", km, mi));
  }
  if (used < sizeof(s_range_select_html)) {
    snprintf(s_range_select_html + used, sizeof(s_range_select_html) - used,
             "</select>");
  }
}

void refreshPortalParamValues() {
  char loc_buf[kLocParamLen + 1];
  snprintf(loc_buf, sizeof(loc_buf), "%.6f, %.6f", services::location::lat(),
           services::location::lon());
  s_param_loc.setValue(loc_buf, kLocParamLen);

  buildRangeSelectHtml();
  char range_buf[8];
  snprintf(range_buf, sizeof(range_buf), "%d", ui::radar::rangeCurrentRing3Km());
  s_param_range.setValue(range_buf, 4);

  snprintf(s_miles_checkbox_attrs, sizeof(s_miles_checkbox_attrs), "type=\"checkbox\"%s",
           ui::radar::useMiles() ? " checked" : "");
  s_param_miles.setValue("T", 2);
  snprintf(s_runways_checkbox_attrs, sizeof(s_runways_checkbox_attrs),
           "type=\"checkbox\"%s", ui::radar::showRunways() ? " checked" : "");
  s_param_runways.setValue("T", 2);
  snprintf(s_altcolors_checkbox_attrs, sizeof(s_altcolors_checkbox_attrs),
           "type=\"checkbox\"%s", ui::radar::useAltitudeColors() ? " checked" : "");
  s_param_altcolors.setValue("T", 2);
  for (size_t i = 0; i < kOptionCount; ++i) {
    snprintf(s_option_attrs[i], sizeof(s_option_attrs[i]), "type=\"checkbox\"%s",
             ui::radar::option(static_cast<ui::radar::Option>(i)) ? " checked" : "");
    s_option_params[i].setValue("T", 2);
  }
}

void onPortalParamsSaved() {
  if (!services::location::saveFromText(s_param_loc.getValue())) {
    Serial.println("Invalid location in portal — keeping previous location");
  }
  ui::radar::saveRangeFromPortalKm(s_param_range.getValue());
  ui::radar::saveMilesFromPortal(s_param_miles.getValue());
  ui::radar::saveRunwaysFromPortal(s_param_runways.getValue());
  ui::radar::saveAltitudeColorsFromPortal(s_param_altcolors.getValue());
  for (size_t i = 0; i < kOptionCount; ++i) {
    ui::radar::saveOptionFromPortal(static_cast<ui::radar::Option>(i),
                                    s_option_params[i].getValue());
  }

  refreshPortalParamValues();
}

void attachPortalParams(WiFiManager& wm) {
  refreshPortalParamValues();
  wm.addParameter(&s_param_loc);
  wm.addParameter(&s_loc_hint);
  wm.addParameter(&s_range_select);
  wm.addParameter(&s_param_range);
  wm.addParameter(&s_param_miles);
  wm.addParameter(&s_param_runways);
  wm.addParameter(&s_param_altcolors);
  for (WiFiManagerParameter& p : s_option_params) {
    wm.addParameter(&p);
  }
  wm.setSaveParamsCallback(onPortalParamsSaved);
  // Keep the settings on the Wi-Fi page for first-time setup ("custom" does not
  // move them off it the way the "param" menu id does), and add a Setup button
  // that opens /param: same fields, saved without reconnecting Wi-Fi.
  wm.setCustomMenuHTML(kSetupMenuHtml);
  std::vector<const char*> menu = {"wifi", "custom", "info", "exit", "sep", "update"};
  wm.setMenu(menu);
}

void markForceConfigPortal() {
  s_force_config_portal = true;
  Preferences prefs;
  if (!prefs.begin(kWifiPrefsNamespace, false)) {
    return;
  }
  prefs.putBool(kPrefsForcePortalKey, true);
  prefs.end();
}

bool consumeForceConfigPortal() {
  if (s_force_config_portal) {
    s_force_config_portal = false;
    Preferences prefs;
    if (prefs.begin(kWifiPrefsNamespace, false)) {
      prefs.remove(kPrefsForcePortalKey);
      prefs.end();
    }
    return true;
  }

  Preferences prefs;
  if (!prefs.begin(kWifiPrefsNamespace, true)) {
    return false;
  }
  const bool pending = prefs.getBool(kPrefsForcePortalKey, false);
  prefs.end();
  if (!pending) {
    return false;
  }

  if (prefs.begin(kWifiPrefsNamespace, false)) {
    prefs.remove(kPrefsForcePortalKey);
    prefs.end();
  }
  return true;
}

bool storedWifiCredentials() {
  wifi_mode_t mode = WIFI_MODE_NULL;
  if (esp_wifi_get_mode(&mode) != ESP_OK || mode == WIFI_MODE_NULL) {
    WiFi.mode(WIFI_STA);
    delay(50);
  }

  wifi_config_t conf = {};
  if (esp_wifi_get_config(WIFI_IF_STA, &conf) != ESP_OK) {
    return false;
  }
  return conf.sta.ssid[0] != '\0';
}

void eraseWifiCredentials() {
  stopLanWebPortal();
  WiFi.setAutoReconnect(false);
  WiFi.mode(WIFI_OFF);
  delay(100);

  ensureWifiManager();
  WiFi.persistent(true);
  s_wm.resetSettings();
  s_wm.erase();
  WiFi.disconnect(true, true);
  WiFi.persistent(false);

  WiFi.mode(WIFI_OFF);
  delay(100);
}

void resetWifiCredentials() {
  markForceConfigPortal();
  eraseWifiCredentials();
  services::location::clear();
  ui::radar::unitsReset();
  Serial.println("WiFi credentials, location, and units cleared");
}

void onConfigPortalApStarted(WiFiManager*) {
  if (config::kLimitWifiTxPower) {
    WiFi.setTxPower(WIFI_POWER_8_5dBm);
  }
  statusScreenPortal();
#ifdef WM_MDNS
  if (MDNS.begin(config::kPortalHostname)) {
    MDNS.addService("http", "tcp", 80);
    Serial.printf("Setup portal: http://%s.local (or http://%s)\n",
                  config::kPortalHostname, config::kPortalIp);
  } else {
    Serial.printf("Setup portal: http://%s (mDNS unavailable)\n", config::kPortalIp);
  }
#else
  Serial.printf("Setup portal: http://%s\n", config::kPortalIp);
#endif
}

bool wifiLinkUp() {
  return WiFi.status() == WL_CONNECTED &&
         WiFi.localIP() != IPAddress(0, 0, 0, 0);
}

void ensureWifiManager() {
  if (s_wm_configured) {
    return;
  }
  s_wm.setConfigPortalTimeout(config::kWifiPortalTimeoutSec);
  s_wm.setAPStaticIPConfig(IPAddress(192, 168, 4, 1), IPAddress(192, 168, 4, 1),
                           IPAddress(255, 255, 255, 0));
  s_wm.setHostname(config::kPortalHostname);
  s_wm.setAPCallback(onConfigPortalApStarted);
  attachPortalParams(s_wm);
  s_wm_configured = true;
}

void startLanWebPortal() {
  if (!wifiLinkUp() || s_wm.getWebPortalActive() ||
      s_wm.getConfigPortalActive()) {
    return;
  }
  refreshPortalParamValues();
  WiFi.mode(WIFI_STA);
  s_wm.setConfigPortalBlocking(false);
#ifdef WM_MDNS
  MDNS.end();
  if (MDNS.begin(config::kPortalHostname)) {
    MDNS.addService("http", "tcp", 80);
  }
#endif
  s_wm.startWebPortal();
  Serial.printf("LAN config: http://%s.local or http://%s\n",
                config::kPortalHostname, WiFi.localIP().toString().c_str());
}

void stopLanWebPortal() {
  if (!s_wm.getWebPortalActive()) {
    return;
  }
  s_wm.stopWebPortal();
#ifdef WM_MDNS
  MDNS.end();
#endif
}

void prepareSta() {
  if (config::kLimitWifiTxPower) {
    WiFi.setTxPower(WIFI_POWER_8_5dBm);
  }
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(WIFI_PS_NONE);
  WiFi.setAutoReconnect(true);
}

void startStaConnect(const String& ssid, const String& pass) {
  prepareSta();
  if (ssid.length() > 0) {
    WiFi.begin(ssid.c_str(), pass.c_str());
  } else {
    WiFi.begin();
  }
}

bool waitForLinkWithUi(const char* ssid_for_ui, unsigned long attempt_ms) {
  const unsigned long deadline = millis() + attempt_ms;
  while (millis() < deadline) {
    if (wifiLinkUp()) {
      return true;
    }
    bootButtonPollLongPress();
    statusScreenConnectingTick();
    delay(config::kWifiConnectingFrameMs);
  }
  return wifiLinkUp();
}

bool tryConnectWithUi(const String& ssid, const String& pass, bool show_ui) {
  if (wifiLinkUp()) {
    return true;
  }

  const char* ui_ssid = ssid.length() > 0 ? ssid.c_str() : "network";
  if (show_ui) {
    statusScreenConnectingBegin(ui_ssid);
  }

  for (uint8_t attempt = 1; attempt <= config::kWifiConnectAttempts; ++attempt) {
    if (attempt > 1) {
      Serial.printf("WiFi connect retry %u/%u\n", attempt,
                    config::kWifiConnectAttempts);
      WiFi.disconnect(true);
      WiFi.mode(WIFI_OFF);
      delay(400);
    }

    startStaConnect(ssid, pass);

    if (waitForLinkWithUi(ui_ssid, config::kWifiConnectAttemptMs)) {
      return true;
    }
  }

  return false;
}

bool connectSavedNetwork(bool show_ui) {
  wifi_mode_t mode = WIFI_MODE_NULL;
  if (esp_wifi_get_mode(&mode) != ESP_OK || mode == WIFI_MODE_NULL) {
    WiFi.mode(WIFI_STA);
    delay(50);
  }

  wifi_config_t conf = {};
  if (esp_wifi_get_config(WIFI_IF_STA, &conf) != ESP_OK) {
    return false;
  }

  if (conf.sta.ssid[0] == '\0') {
    return false;
  }

  // ESP-IDF stores the SSID in a fixed 32-byte field. A maximum-length
  // SSID has no room for a trailing NUL, so copy it to a larger buffer
  // and explicitly terminate it before constructing an Arduino String.
  char ssid_buf[sizeof(conf.sta.ssid) + 1] = {};
  memcpy(ssid_buf, conf.sta.ssid, sizeof(conf.sta.ssid));
  ssid_buf[sizeof(conf.sta.ssid)] = '\0';

  char pass_buf[sizeof(conf.sta.password) + 1] = {};
  memcpy(pass_buf, conf.sta.password, sizeof(conf.sta.password));
  pass_buf[sizeof(conf.sta.password)] = '\0';

  const String ssid(ssid_buf);
  const String pass(pass_buf);

  return tryConnectWithUi(ssid, pass, show_ui);
}

bool openConfigPortal() {
  stopLanWebPortal();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  delay(50);
  statusScreenPortal();
  s_wm.setConfigPortalBlocking(false);
  s_wm.startConfigPortal(config::kPortalApName);
  while (s_wm.getConfigPortalActive()) {
    bootButtonPollLongPress();
    if (s_wm.process()) {
      return true;
    }
    delay(10);
  }
  return wifiLinkUp();
}

}  // namespace

bool wifiShowsSetupScreenOnBoot() {
  if (s_force_config_portal) {
    return true;
  }
  Preferences prefs;
  if (!prefs.begin(kWifiPrefsNamespace, true)) {
    return false;
  }
  const bool pending = prefs.getBool(kPrefsForcePortalKey, false);
  prefs.end();
  return pending;
}

bool wifiBootButtonPressed() {
#if defined(BOARD_CROWPANEL21)
  return crowpanel::knobPressed();
#else
  return digitalRead(config::kBootPin) == LOW;
#endif
}

void bootButtonInit() { initBootButton(); }

bool bootButtonConsumeTap() {
#if defined(BOARD_CROWPANEL21)
  return crowpanel::knobConsumeTap();
#endif
  portENTER_CRITICAL(&s_boot_mux);
  const bool tap = s_boot_tap_pending;
  if (tap) {
    s_boot_tap_pending = false;
  }
  portEXIT_CRITICAL(&s_boot_mux);
  return tap;
}

void bootButtonPollLongPress() {
  if (wifiBootButtonPressed()) {
    portENTER_CRITICAL(&s_boot_mux);
    if (!s_boot_is_down) {
      s_boot_is_down = true;
      s_boot_down_ms = millis();
    }
    const unsigned long down_ms = s_boot_down_ms;
    portEXIT_CRITICAL(&s_boot_mux);

    if (!s_long_press_handled &&
        millis() - down_ms >= config::kBootResetHoldMs) {
      s_long_press_handled = true;
      Serial.println("BOOT held — resetting WiFi");
      wifiResetCredentialsAndReboot();
    }
  } else {
    portENTER_CRITICAL(&s_boot_mux);
    s_boot_is_down = false;
    portEXIT_CRITICAL(&s_boot_mux);
    s_long_press_handled = false;
  }
}

void wifiResetCredentialsAndReboot() {
  resetWifiCredentials();
  statusScreenWifiReset();
  delay(800);
  esp_restart();
}

bool wifiReconnect() {
  initBootButton();
  Serial.println("WiFi reconnecting...");
  return connectSavedNetwork(true);
}

void wifiLoop() {
  ensureWifiManager();
  if (wifiLinkUp()) {
    if (!s_wm.getWebPortalActive() && !s_wm.getConfigPortalActive()) {
      startLanWebPortal();
    }
    if (s_wm.getWebPortalActive() || s_wm.getConfigPortalActive()) {
      bootButtonPollLongPress();
      s_wm.process();
    }
  } else {
    stopLanWebPortal();
  }
}

bool wifiSetupConnect() {
  initBootButton();
  ensureWifiManager();

  const bool force_portal = consumeForceConfigPortal();
  WiFi.setAutoReconnect(false);

  if (force_portal) {
    eraseWifiCredentials();
    WiFi.mode(WIFI_OFF);
    delay(100);
  }

  if (force_portal) {
    Serial.println("Opening WiFi setup portal (after reset)");
    if (openConfigPortal() && wifiLinkUp()) {
      WiFi.setAutoReconnect(true);
      Serial.printf("Connected: %s  IP %s\n", WiFi.SSID().c_str(),
                    WiFi.localIP().toString().c_str());
      return true;
    }
    Serial.println("WiFi connection failed");
    statusScreenConnectFailed();
    return false;
  }

  Serial.println("Connecting to WiFi (portal opens if needed)...");

  if (wifiLinkUp()) {
    WiFi.setAutoReconnect(true);
    Serial.printf("Connected: %s  IP %s\n", WiFi.SSID().c_str(),
                  WiFi.localIP().toString().c_str());
    return true;
  }

  if (storedWifiCredentials() && connectSavedNetwork(true)) {
    WiFi.setAutoReconnect(true);
    Serial.printf("Connected: %s  IP %s\n", WiFi.SSID().c_str(),
                  WiFi.localIP().toString().c_str());
    return true;
  }

  if (storedWifiCredentials()) {
    Serial.println("Saved WiFi could not connect — opening setup portal");
  } else {
    Serial.println("No saved WiFi — opening setup portal");
  }

  if (openConfigPortal() && wifiLinkUp()) {
    WiFi.setAutoReconnect(true);
    Serial.printf("Connected: %s  IP %s\n", WiFi.SSID().c_str(),
                  WiFi.localIP().toString().c_str());
    return true;
  }

  Serial.println("WiFi connection failed");
  statusScreenConnectFailed();
  return false;
}
