#pragma once

// Optional second Wi-Fi network with its own location (say, a phone hotspot at
// the flying field). Stored in its own NVS namespace, apart from the home
// network that WiFiManager keeps in the Wi-Fi driver's storage.

#include "services/second_network_rules.h"

namespace services::second_network {

/** Load from NVS. Call once at boot before Wi-Fi setup. */
void load();

const Profile& profile();

/** True when a second network name is saved. */
bool configured();

/** Apply the setup-page fields (see applyFields) and save to NVS if changed. */
ApplyResult saveFromPortal(const char* ssid, const char* pass, const char* loc);

/** Remove the second network (with the BOOT-button reset). */
void clear();

}  // namespace services::second_network
