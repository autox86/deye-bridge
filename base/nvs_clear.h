//script to clear the wifi override in NVS, so that the device can connect to a new network
//ESPHome legt unter diesem Key seine gespeicherten WLAN-Einstellungen 
//für die aktuelle Config-Version ab (SavedWifiSettings, u.a. für Fast/Override-Verhalten). 
//Im on_boot-Lambda von dualr3_idf.yaml wird die Funktion 
//bei einem Portal-Boot aufgerufen: 
//WLAN deaktivieren → gespeicherten WiFi-Override löschen → clear_sta() → WLAN wieder aktivieren. 
//Dadurch startet das Gerät im AP-/Captive-Portal-Modus, 
//statt sich mit den zuletzt gespeicherten WLAN-Daten zu verbinden.
#pragma once
#include <cstdio>
#include <nvs.h>
#include "esphome/core/application.h"

inline bool dualr3_clear_wifi_override() {
  nvs_handle_t handle;
  if (nvs_open("esphome", NVS_READWRITE, &handle) != ESP_OK) {
    return false;
  }
  char key[16];
  snprintf(key, sizeof(key), "%u", static_cast<unsigned>(esphome::App.get_config_version_hash()));
  const esp_err_t err = nvs_erase_key(handle, key);
  nvs_commit(handle);
  nvs_close(handle);
  return err == ESP_OK || err == ESP_ERR_NVS_NOT_FOUND;
}
