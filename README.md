# Heart Attack Buzzer

An ESP32-C6 bridge for an apartment intercom. It watches the building's call signal and presents the call as a HomeKit doorbell alert, with a lock that can release the door.

The firmware is ESP-IDF 6.0.3 with the Espressif HomeKit SDK. The firmware builds, with a HomeKit doorbell and lock plus a Home Assistant link over MQTT. The circuit that connects it to the intercom is not built yet.

## Requirements

- Linux with [Nix](https://nixos.org/download) and flakes enabled.
- [direnv](https://direnv.net/) (optional, recommended).
- An ESP32-C6 board attached over USB.

Nothing else is installed by hand. ESP-IDF, the compiler, Python and the HomeKit SDK all come from `flake.nix`.

## Setup

```bash
git clone git@github.com:ubald/heart-attack-buzzer.git
cd heart-attack-buzzer

# With direnv
direnv allow

# Without direnv
nix develop
```

## Build

```bash
nix develop -c idf.py set-target esp32c6 build
```

The first build downloads the toolchain and the managed components (mDNS, libsodium, button, MQTT and the SDK's dependencies). `dependencies.lock` pins their versions.

## Flash and monitor

The board must be attached to the machine first (see below).

```bash
idf.py -p /dev/ttyACM0 flash monitor
```

## Attaching the board to WSL

On the Windows host, install [usbipd-win](https://github.com/dorssel/usbipd-win):

```powershell
winget install --exact dorssel.usbipd-win
```

Accept the administrator prompt, then open a new PowerShell window.

On NixOS-WSL, enable USB/IP in the NixOS configuration first. Without it, `usbipd attach` fails with "The 'modprobe' command is unavailable".

```nix
wsl.usbip.enable = true;
# Optional: attach the board automatically at boot
wsl.usbip.autoAttach = [ "<BUSID>" ];
```

Then, in WSL, apply the configuration and restart WSL from Windows before attaching:

```bash
sudo nixos-rebuild switch
```

```powershell
wsl --shutdown
```

1. Plug the board into its USB port, not the UART port.
2. In PowerShell as administrator, run `usbipd list`. Find the USB JTAG/serial debug unit (hardware ID `303a:1001`) and note its BUSID.
3. In the same administrator window, bind it:

   ```powershell
   usbipd bind --busid <BUSID>
   ```

4. In a normal PowerShell window, attach it to WSL and keep this window open:

   ```powershell
   usbipd attach --wsl --busid <BUSID> --auto-attach
   ```

5. In WSL, check that the board appears:

   ```bash
   ls -l /dev/ttyACM0
   ```

To use the board without root:

```bash
sudo usermod -a -G dialout $USER
```

Log out and back in after changing groups.

## Wi-Fi, broker and pairing

Wi-Fi and broker details are written in at build time from environment variables into the git-ignored `sdkconfig.local`; nothing secret is committed.

```bash
WIFI_SSID=... WIFI_PASSWORD=... MQTT_URI=mqtt://homeassistant.local:1883 MQTT_USERNAME=... MQTT_PASSWORD=... tools/write-local-config.sh
rm -f sdkconfig
idf.py build
```

The board joins that Wi-Fi network on first boot. Leave `MQTT_URI` out for HomeKit only. An `mqtts://` URI uses TLS with the broker certificate checked against the built-in public CA bundle.

Each board generates its own HomeKit setup code on first boot and prints it, with a QR code, in the serial log. Scan it in the Home app. The code is kept in a partition the factory reset leaves alone, so the QR does not change. The log also prints the PROV_ device name and proof of possession for phone Wi-Fi setup; note them at pairing. Hold BOOT for 3 s to forget the Wi-Fi network; the board then waits for the ESP BLE Provisioning phone app, which asks for those two. The built-in Wi-Fi network is stored once, on first boot; broker settings apply on every flash. After reflashing with a new Wi-Fi network, hold BOOT for 10 s (factory reset) to load it; a 3 s hold hands Wi-Fi to the phone app instead. Hold it for 10 s for a factory reset, which clears pairings and brings the built-in network back.

With a broker, Home Assistant discovers a doorbell event and a Door lock, and shows the board offline through a last-will topic. `homeassistant/android-doorbell.yaml` alerts an Android phone that opens the Door lock in the Home Assistant app.

The seconds a repeat ring is ignored default to 3 and are set by `CONFIG_HAB_RING_COOLDOWN_S` in `sdkconfig.defaults` (3 to 60; run `rm -f sdkconfig` and build after changing it). A new alert also needs 3 s with no press, so 3 is the shortest useful value.

## Layout

- `flake.nix`, `flake.lock`: the toolchain and the HomeKit SDK source.
- `.envrc`: loads the flake with direnv.
- `CMakeLists.txt`, `sdkconfig.defaults`, `partitions_hap.csv`: project build settings. The flash is 8 MB, matching the partition table.
- `main/`: the firmware. `accessory.c` defines the HomeKit accessory, `lock.c` drives the Door output (1.5 s pulse), `mqtt_link.c` is the Home Assistant link, `setup_code.c` makes the per-board setup code, `main.c` starts the task.
- `tools/write-local-config.sh`: writes `sdkconfig.local`.
- `homeassistant/`: the Android alert automation.
- `main/idf_component.yml`, `dependencies.lock`: managed components and their pinned versions.
- `AGENTS.md`: build, flash and attach commands and the dependency rule for contributors and agents.

## Pins

| Component | Version |
| --- | --- |
| ESP-IDF | 6.0.3 |
| espressif/button | 4.2.3 |
| espressif/libsodium | 1.0.22~1 |
| espressif/mdns | 1.16.0 |
| espressif/mqtt | 1.2.0 |
| esp-homekit-sdk | `master` at the commit in `flake.lock` |

## Known gaps

- The GDB builds are not in the dev shell. They fail to link libpython 3.14 in the current packaging, so on-device debugging needs another route for now.
- The firmware still runs the HomeKit accessory as it was. Ring events are not yet sent to the Home app, and MQTT is declared but not wired in.
- GPIO assignments are in `main/config.h`: ring input on GPIO 1, lock output on GPIO 10, reset button on GPIO 0. The circuit for these is not built yet.
