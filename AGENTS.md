# Agent instructions

ESP32-C6 firmware for the apartment intercom bridge. Read `README.md` for what the device does.

## Dependencies: Nix flake, enabled by `.envrc`

- Every dependency is installed through the Nix flake and enabled by `.envrc`, which contains `use flake`.
- Tools (ESP-IDF, the RISC-V compiler, OpenOCD, Python and its packages) and the esp-homekit-sdk source come from `flake.nix`. `flake.lock` pins them.
- Do not install ESP-IDF or any tool by hand, run `install.sh`, or use `pip` or `brew` for project tooling.
- Do not add git submodules or vendored copies under `extlib/`. The homekit SDK path is `HOMEKIT_PATH`, set by the dev shell.
- Managed components (mDNS, libsodium, button, MQTT and the homekit SDK's own dependencies) are declared in `main/idf_component.yml` and resolved by the IDF component manager. `dependencies.lock` pins them. Commit it when it changes.
- To add a dependency: a tool or SDK goes in `flake.nix`; a component goes in `main/idf_component.yml`. Then run a build and commit the lock changes.
- If the shell does not load, run `direnv allow` once, or run commands with `nix develop -c <command>`.

## Build, flash and attach

Run from the repository root.

```bash
# Build (first run fetches the toolchain and components)
nix develop -c idf.py set-target esp32c6 build

# With direnv loaded, the same commands work without the prefix
idf.py set-target esp32c6 build
idf.py build

# Flash and open the serial monitor (the board must be attached first)
idf.py -p /dev/ttyACM0 flash monitor

# Clean generated state; sdkconfig is regenerated from sdkconfig.defaults
idf.py fullclean
```

USB attach, from WSL to the board (see `README.md` for the full steps):

```powershell
# Windows, PowerShell as administrator; once per board
usbipd bind --busid <busid>
# Windows; attach to WSL
usbipd attach --wsl --busid <busid> --auto-attach
```

```bash
# WSL: the board should appear as /dev/ttyACM0
ls -l /dev/ttyACM0
```

## Configuration

- `sdkconfig.defaults` is the source of truth for configuration. Do not commit `sdkconfig`; it is generated and ignored.
- Wi-Fi and broker secrets live only in `sdkconfig.local` (ignored, mode 600), written by `tools/write-local-config.sh` from `WIFI_SSID`, `WIFI_PASSWORD`, `MQTT_URI`, `MQTT_USERNAME` and `MQTT_PASSWORD` in the environment. `CMakeLists.txt` layers it over the defaults. After changing it, run `rm -f sdkconfig` before building, or the old values stay. Never print or commit its contents. Only the Wi-Fi network is stored once, on first boot: after a reflash with a new network, a 10 s BOOT factory reset loads it, while a 3 s hold hands Wi-Fi to the phone app. Broker values apply on every flash. Without it the board has no built-in Wi-Fi and waits for phone provisioning.
- The flash size is 8 MB and must match `partitions_hap.csv`. Both OTA slots are 2000K and the partition table ends near 4.1 MB.

