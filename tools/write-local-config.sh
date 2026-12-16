#!/usr/bin/env bash
# Writes sdkconfig.local (git-ignored, mode 600) from environment variables so Wi-Fi and
# broker secrets never enter the repository. Values are read from the environment, not arguments.
#   WIFI_SSID WIFI_PASSWORD            required
#   MQTT_URI MQTT_USERNAME MQTT_PASSWORD  optional; without MQTT_URI the Home Assistant link is off
# After running it, delete sdkconfig and build again so the new defaults are read:
#   rm -f sdkconfig && idf.py build
set -euo pipefail
: "${WIFI_SSID:?WIFI_SSID is required}"
: "${WIFI_PASSWORD:?WIFI_PASSWORD is required}"
out="$(dirname "$0")/../sdkconfig.local"
umask 077
esc() { printf '%s' "$1" | sed 's/\\/\\\\/g; s/"/\\"/g'; }
{
  echo "CONFIG_HAB_WIFI_SSID=\"$(esc "$WIFI_SSID")\""
  echo "CONFIG_HAB_WIFI_PASSWORD=\"$(esc "$WIFI_PASSWORD")\""
  echo "CONFIG_HAB_MQTT_URI=\"$(esc "${MQTT_URI:-}")\""
  echo "CONFIG_HAB_MQTT_USERNAME=\"$(esc "${MQTT_USERNAME:-}")\""
  echo "CONFIG_HAB_MQTT_PASSWORD=\"$(esc "${MQTT_PASSWORD:-}")\""
} > "$out"
echo "Wrote $out"
