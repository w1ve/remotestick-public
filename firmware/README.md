# RemoteStick firmware

The stick firmware: Waveshare ESP32-S3-Touch-LCD-3.49, ESP-IDF 5.3 through PlatformIO,
LVGL 8. It shows the radio's controls and meters, plays the station's audio and sends voice
and CW back.

The [RemoteStick User Guide](../docs/USER-GUIDE.md) explains every stick screen with a
picture and a plain description.

**License: MIT** (see `LICENSE`). Fork it, test it, add to it.

## Install from the browser

The public repository has a browser installer at
<https://w1ve.github.io/remotestick-public/install/>. It uses ESP Web Tools and Web Serial, so
it needs Google Chrome or Microsoft Edge. It writes the same three images as the esptool
command below:

| Image | Flash offset |
|---|---|
| `bootloader.bin` | `0x0` |
| `partitions.bin` | `0x8000` |
| `firmware.bin` | `0x10000` |

The page, manifest and notices are in `docs/install/`. The published copy carries the three
images from the release build and the release version in `manifest.json`. The manifest sets
`new_install_prompt_erase`, so the user can keep the NVS partition (Wi-Fi and station settings)
on an update or erase it for a clean install.

## Build

```sh
python -m platformio run -e remotestick
python -m platformio run -e remotestick -t upload --upload-port COM15
```

`.pio/` and `managed_components/` are build output and are not in the repository. The first
build downloads the components listed in `dependencies.lock`.

Flashing at 921600 baud needs esptool 5.x. `platformio.ini` calls `python -m esptool`
directly, because the esptool 4.5.1 that PlatformIO ships drops the S3 USB-JTAG link in the
middle of a write.

## What it talks to

The stick is an RSP client. See `protocol/RSP-v0.md`. It connects to a relay server with an
account key, then shows the radio and carries Opus audio both ways.

The relay host has a build default in `src/store.h` (`RELAY_DEFAULT_HOST`). The setup page
overrides it, so a stick can point at any relay.

## Hardware notes

- Backlight is PWM on GPIO42, active low. Panel reset stays on GPIO21; using the expander
  gave a black screen.
- Battery voltage is on GPIO4 (ADC1 channel 3), VBAT divided by 3. The ETA6098 charger
  status pin drives only the charge LED and is not wired to the ESP32, so charging is inferred
  from a USB data connection or a rising cell voltage. A wall charger on a steady or full
  battery may not show the bolt. With no cell fitted, the charger holds VBAT at its
  end-of-charge voltage (about 4.2 V), like a full cell. A steady reading at or above
  4.20 V that never drops from its peak shows as no battery (empty icon with the bolt),
  with or without a USB data host. A cell still in top-off when the stick starts can show as
  no battery until the charge ends and the voltage relaxes. A unit whose charger ceiling
  reads below 4.20 V still shows a full battery.
- Auto-orientation comes from the QMI8658 IMU, on the X axis.
- Mic gain uses the ES7210 analog PGA.
- Free internal heap at boot is about 37 KB. Watch it before you add a feature.

## Third-party code

- `components/micro-opus/` is a vendored copy of
  [esphome-libs/micro-opus](https://github.com/esphome-libs/micro-opus), which is Opus
  (BSD-3, Xiph.Org). The MIT license of this repository does not replace those notices. Keep
  the copyright headers in the source files.
- `components/mumble/` is the Mumble voice client. Files that carry their own copyright
  notice keep it.

## Be careful

The firmware keys a real transmitter. It comes with no warranty. Check your radio's transmit
timeout, and never leave a station unattended while it can transmit.
