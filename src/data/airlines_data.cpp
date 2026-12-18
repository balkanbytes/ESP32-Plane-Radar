// Short airline names for the flight card. Codes checked against the Virtual
// Radar Server standing data (vradarserver/standing-data airlines.csv).

#include "data/airlines.h"

#include <cstring>

namespace data::airlines {

const Airline kAirlines[kAirlineCount] = {
    {"AAL", "American"},
    {"AAY", "Allegiant"},
    {"ABX", "ABX Air"},
    {"ACA", "Air Canada"},
    {"AFR", "Air France"},
    {"AIC", "Air India"},
    {"AJT", "Amerijet"},
    {"AMX", "Aeromexico"},
    {"ANA", "ANA"},
    {"ASA", "Alaska"},
    {"ASH", "Mesa"},
    {"ATN", "ATI"},
    {"AUA", "Austrian"},
    {"AVA", "Avianca"},
    {"AWI", "Air Wisconsin"},
    {"AZU", "Azul"},
    {"BAW", "British Airways"},
    {"BEL", "Brussels"},
    {"BWA", "Caribbean"},
    {"CCA", "Air China"},
    {"CFS", "Empire"},
    {"CJT", "Cargojet"},
    {"CKS", "Kalitta"},
    {"CLX", "Cargolux"},
    {"CMP", "Copa"},
    {"CNS", "PlaneSense"},
    {"CPA", "Cathay"},
    {"DAL", "Delta"},
    {"DLH", "Lufthansa"},
    {"EDV", "Endeavor"},
    {"EIN", "Aer Lingus"},
    {"EJA", "NetJets"},
    {"EJM", "Exec Jet Mgmt"},
    {"ELY", "El Al"},
    {"ENY", "Envoy"},
    {"ETD", "Etihad"},
    {"EVA", "EVA Air"},
    {"EZY", "easyJet"},
    {"FDX", "FedEx"},
    {"FFT", "Frontier"},
    {"FIN", "Finnair"},
    {"FLE", "Flair"},
    {"GJS", "GoJet"},
    {"GPD", "Tradewind"},
    {"GTI", "Atlas Air"},
    {"HAL", "Hawaiian"},
    {"IBE", "Iberia"},
    {"ICE", "Icelandair"},
    {"ITY", "ITA"},
    {"JAL", "Japan Airlines"},
    {"JBU", "JetBlue"},
    {"JIA", "PSA"},
    {"JTL", "Jet Linx"},
    {"JZA", "Air Canada"},
    {"KAL", "Korean Air"},
    {"KAP", "Cape Air"},
    {"KLM", "KLM"},
    {"LAN", "LATAM"},
    {"LOT", "LOT"},
    {"LXJ", "Flexjet"},
    {"MTN", "Mountain Air"},
    {"MXY", "Breeze"},
    {"NCR", "National"},
    {"NJE", "NetJets"},
    {"NKS", "Spirit"},
    {"OAE", "Omni"},
    {"PAT", "US Army"},
    {"PDT", "Piedmont"},
    {"POE", "Porter"},
    {"QFA", "Qantas"},
    {"QTR", "Qatar"},
    {"QXE", "Horizon"},
    {"RAM", "Royal Air Maroc"},
    {"RCH", "USAF"},
    {"ROU", "Air Canada"},
    {"RPA", "Republic"},
    {"SAS", "SAS"},
    {"SCX", "Sun Country"},
    {"SKW", "SkyWest"},
    {"SVA", "Saudia"},
    {"SWA", "Southwest"},
    {"SWG", "Sunwing"},
    {"SWR", "Swiss"},
    {"TAP", "TAP"},
    {"THY", "Turkish"},
    {"TOM", "TUI"},
    {"TSC", "Air Transat"},
    {"TWY", "Solairus"},
    {"UAE", "Emirates"},
    {"UAL", "United"},
    {"UPS", "UPS"},
    {"VIR", "Virgin Atlantic"},
    {"VJT", "VistaJet"},
    {"VOI", "Volaris"},
    {"WJA", "WestJet"},
    {"XOJ", "XO"},
};

const Airline* findByCallsign(const char* callsign) {
  if (callsign == nullptr || strlen(callsign) < 4) {
    return nullptr;
  }
  for (int i = 0; i < 3; ++i) {
    if (callsign[i] < 'A' || callsign[i] > 'Z') {
      return nullptr;
    }
  }
  if (callsign[3] < '0' || callsign[3] > '9') {
    return nullptr;  // "NASA1" style names, not an airline prefix
  }
  size_t lo = 0;
  size_t hi = kAirlineCount;
  while (lo < hi) {
    const size_t mid = (lo + hi) / 2;
    const int c = strncmp(kAirlines[mid].code, callsign, 3);
    if (c == 0) {
      return &kAirlines[mid];
    }
    if (c < 0) {
      lo = mid + 1;
    } else {
      hi = mid;
    }
  }
  return nullptr;
}

}  // namespace data::airlines
