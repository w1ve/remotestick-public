<div align="center">

<img src="product.png" alt="RemoteStick handheld in front of an Icom radio" width="300">

# 📻 RemoteStick

**A pocket-sized remote for a real amateur radio station.**

<sub>ESP32-S3 handheld &nbsp;·&nbsp; touch screen &nbsp;·&nbsp; Opus voice &nbsp;·&nbsp; CW &nbsp;·&nbsp; live panadapter</sub>

[![License: MIT + GPL-3.0](https://img.shields.io/badge/license-MIT%20%2B%20GPL--3.0-blue.svg)](LICENSING.md)
[![Status](https://img.shields.io/badge/status-in%20development-orange.svg)](#-project-status)
[![Protocol](https://img.shields.io/badge/protocol-RSP%20v0-6f42c1.svg)](protocol/RSP-v0.md)
[![Platform](https://img.shields.io/badge/platform-ESP32--S3-e7352c.svg)](firmware/)
[![Framework](https://img.shields.io/badge/framework-ESP--IDF%205.3-000000.svg)](firmware/)
[![UI](https://img.shields.io/badge/UI-LVGL%208-2d8cf0.svg)](firmware/)
[![Releases](https://img.shields.io/badge/releases-alpha%205-orange.svg)](https://github.com/w1ve/remotestick-public/releases)
[![Firmware installer](https://img.shields.io/badge/firmware-browser%20install-2ea44f.svg)](https://w1ve.github.io/remotestick-public/install/)

</div>

---

## 📖 User guide

The [RemoteStick User Guide](docs/USER-GUIDE.md) explains every screen with a picture and a
plain description of what each control does. It covers startup, SSB and CW operation, RIT,
split and VFO swap, the panadapter, FT8/FT4, Mumble audio, settings, Wi-Fi, CW macros, the
rotator, the amplifier and Power Control.

The [Station Agent Operations Guide](docs/STATION-GUIDE.md) explains the station computer
side: install on Windows, macOS and Linux, the five control panel tabs with a picture of
each, the tray icon, remote operation, the direct link, FT8/FT4, the command line and
troubleshooting. It includes the new Elecraft K3/K3S support, the LCUS-1 USB relay for
K3/K3S/K4 power-on, and serial port lists that update when USB devices are connected or
removed.

---

## 🔌 Install the stick firmware

Open the **[RemoteStick firmware installer](https://w1ve.github.io/remotestick-public/install/)**
in Google Chrome or Microsoft Edge on a computer. Connect the stick to the computer with a
USB-C **data** cable, click **Install RemoteStick**, and pick the stick's serial port. The page
flashes the latest alpha firmware over USB with Web Serial. No build tools or drivers are
needed. Leave **Erase device** unchecked to keep your saved Wi-Fi and station settings, or check
it for a clean install.

The installer serves the same firmware images that `firmware/` builds. To flash from a terminal
instead, follow the build steps at the end of this page.

---

## 👋 Why this exists

**Gerry Hull, W1VE** has spent a lot of time on remote amateur radio. He runs remote stations,
builds the tools that drive them, and has several related projects on the go. Remote operation
is not a side interest for him. It is the main line of work.

Then he picked up a **Waveshare ESP32-S3-Touch-LCD-3.49**: a 3.49 inch touch screen, a fast
ESP32-S3, a speaker, microphones and a button, all on a board the size of a phone. The thought
was simple. *That would make a cool tiny remote radio.*

And so the adventure began.

RemoteStick is what came out of it: a handheld that shows a real radio's frequency, modes and
meters, plays its audio, and keys it for voice and CW — from anywhere, over the internet.

---

## ⚙️ How it works

Three parts for radio control, and only the last one is you.

```mermaid
flowchart LR
    RADIO["📻 Radio<br/>ICOM · Kenwood · Yaesu · Elecraft"]
    AGENT["🖥️ Station agent<br/>Windows · macOS · Linux<br/><i>closed source</i>"]
    RELAY["☁️ Relay<br/>behind a Cloudflare tunnel<br/><i>closed source</i>"]
    STICK["📱 RemoteStick<br/>ESP32-S3 handheld<br/><b>this repository</b>"]

    RADIO <-->|"CAT / CI-V · USB audio"| AGENT
    AGENT <-->|"WebSocket · Opus"| RELAY
    RELAY <-->|"WebSocket · Opus"| STICK
```

For FT8 and FT4, a fourth program (`rs-ft8`) runs beside the station agent and talks to it
over a local socket. It is GPL-3.0-only; its source is not in this repository.

### 🖥️ The station agent

A background service on the Windows, macOS or Linux computer next to the radio. It speaks the
radio's own language (Icom CI-V, Kenwood ASCII CAT, Yaesu CAT, Elecraft K4 network and
K3/K3S serial CAT) and translates it to one simple protocol.
It also owns transmit safety: a lease, a silence timer and a hard time limit, so a lost
connection cannot leave a carrier on the air.

The agent dials **out** to the relay. The radio PC needs no open port and no fixed address.

### ☁️ The relay

A small Rust server, reachable through a **Cloudflare tunnel**. Sticks and station agents both
connect outward to it, so a station behind CGNAT — or behind a mobile carrier — works exactly
like one at home.

The relay routes messages, checks account keys, and carries the Opus audio frame by frame. It
never talks to a radio and never parses a radio command.

### 📱 The stick

This repository. It is an RSP client: it logs in with an account key, attaches to the station,
and then draws what the radio reports — frequency, mode, band, split, RIT, S-meter, power and
SWR, the panadapter, and the CW keyer. Audio goes both ways as 20 ms Opus frames at about
24 kbit/s.

---

## 🎛️ What the stick does

| | |
|---|---|
| 📶 **Tune and switch** | Frequency by digit, band, mode, split, RIT, tuning step |
| 📊 **See the signal** | Calibrated S-meter, live panadapter, transmit power and SWR |
| 🎙️ **Talk** | Push to talk, Opus voice, microphone gain and EQ |
| 🔀 **Switch radios** | Change to another radio on a relay station without leaving the session |
| ⌨️ **Send CW** | Six macros, speed slider, and a web CW keyboard from your phone |
| 🧭 **Work anywhere** | Wi-Fi setup page on the stick, auto-orientation, Morse announcements |
| 🔋 **Check power** | Battery charge icon in the Connect screen footer, with a lightning bolt while charging |

The setup page is served by the stick itself. Point a browser at its address to set the station
name, the relay or a direct connection, the account key, CW macros and display options.

---

## 📶 FT8 and FT4

FT8 and FT4 run at the station, not on the stick. A small separate program, `rs-ft8`, turns
audio into text and text into audio. The station sets the radio's data mode and the standard
dial frequency, keys the transmitter, and logs each QSO to an ADIF file with the station call.

The stick shows the decoded calls and the five-line exchange, and sends the controls. Tap a
station to start the sequence.

`rs-ft8` is **GPL-3.0-only** because it uses mfsk-core. Its API is
[`protocol/FT8-SIDECAR-v0.md`](protocol/FT8-SIDECAR-v0.md). The station talks to it over a
local socket and stays closed. The `rs-ft8` source is private.

**Alpha:** `rs-ft8` is included in the [alpha release](https://github.com/w1ve/remotestick-public/releases)
for Windows, macOS, Linux x86_64 and Linux arm64.

---

## 📡 Radios

The station agent supports these radios today:

| Radio | Link | Notes |
|---|---|---|
| Icom IC-7610 | USB CI-V | Two receivers, panadapter at 115200 baud |
| Icom IC-7300 / IC-7300MK2 | USB CI-V | One receiver, panadapter at 115200 baud |
| Kenwood TS-590S / TS-590SG | USB or RS-232 | No scope over CAT |
| Kenwood TS-590SG (dummy) | none | Test radio: no rig and no audio; for testing a stick |
| Yaesu FTDX10 | USB (Enhanced COM) | No scope over CAT |
| Yaesu FTDX101D / FTDX101MP | USB (Enhanced COM) | Two receivers, no scope over CAT |
| Elecraft K4 | Network, port 9205 | The K4 streams its own audio |
| Elecraft K3 / K3S | USB or RS-232 | No scope over CAT; USB sound card audio or Mumble; LCUS-1 relay power-on |

The IC-7610 path is proven on a real radio. The IC-7300, TS-590, Yaesu and K3/K3S paths are
tested against simulators and still need time on real hardware. Radio drivers live in the closed
station agent, so a new radio cannot be added here — but a protocol change that a driver needs
is very welcome against [`protocol/RSP-v0.md`](protocol/RSP-v0.md).

---

## 📦 Open and closed

| Part | Where | License |
|---|---|---|
| Stick firmware | [`firmware/`](firmware/) | **MIT** |
| Protocol specification | [`protocol/`](protocol/) | **MIT** |
| FT8 / FT4 modem | separate, source private | **GPL-3.0-only** (binary) |
| Station agent | separate, closed | Proprietary |
| Relay server | separate, closed | Proprietary |

The firmware and the protocol are open on purpose: read the spec, build your own client, fork
the firmware, add a feature. The FT8/FT4 modem is a separate program, GPL-3.0-only, because
it uses mfsk-core; its source is private. The station talks to it over a local socket and
stays closed. The hosted relay and the station agent are the product.

`firmware/components/micro-opus` is Opus (BSD-3, Xiph.Org) and `firmware/components/mumble`
keeps its own notices. See [`LICENSING.md`](LICENSING.md).

---

## 🛠️ Build the firmware

PlatformIO with ESP-IDF:

```sh
python -m platformio run -e remotestick
python -m platformio run -e remotestick -t upload --upload-port COM15
```

`firmware/README.md` has the hardware notes, the flashing detail (esptool 5.x) and the
third-party notices. `.pio/` and `managed_components/` are build output and are not in the
repository; the first build downloads what `dependencies.lock` names.

⚠️ **The firmware keys a real transmitter.** It comes with no warranty. Set your radio's
transmit timeout, and never leave a station unattended while it can transmit.

---

## 🚦 Project status

**Alpha 5 (`v0.1.0-alpha5`) is available now** on the
[Releases page](https://github.com/w1ve/remotestick-public/releases). This is test software:
use a dummy load or low power, and set the radio's transmit timeout.

| | |
|---|---|
| Firmware | ✅ Builds and runs on hardware |
| Station agent | 🧪 Alpha builds for Windows, macOS, Linux (closed source) |
| Relay | ✅ Live, private |
| FT8 / FT4 | 🧪 Alpha builds in this release; source private |
| Public release | ✅ **Alpha 5** — Windows x64, macOS universal, Linux x86_64, Linux arm64 |

Alpha 5 adds radio switching without leaving the session. A **Radio** button on the radio page
and **Select Radio** in Settings open the radio picker; pick another radio and the session
stays up. It also fixes the battery indicator: with USB power and no battery fitted, the
startup footer now shows the empty battery icon with the bolt. Alpha 5 also includes the Alpha 4
battery gauge and cleaner startup footer, and the Alpha 3 station apps: Elecraft K3/K3S
support, the LCUS-1 USB relay to power on K3/K3S/K4 radios, live serial port dropdowns, and
the Station Agent Operations Guide with images of every panel tab.

Downloads include the Windows installer and FT8 sidecar, the macOS universal package, and
Linux tar.gz files for x86_64 and arm64 (Ubuntu 22.04+ / Raspberry Pi OS 64-bit). The
station agent, relay and rs-ft8 source stay private.

---

## 🤝 Contributing

Bug reports and pull requests are welcome, and so is a plain "it works on my radio".

The most useful report includes:

- the radio model and firmware version,
- what you did, and what happened,
- the serial log or a photo of the screen.

Good places to help: the touch UI, the audio path, the Wi-Fi and relay handling, and the
documentation. Please keep MIT code in `firmware/` and `protocol/`, and do not copy closed
code into the open folders.

---

## 📄 License

MIT for the firmware and the protocol. The separate `rs-ft8` binary is GPL-3.0-only.
Copyright © 2026 Gerry Hull, W1VE. See [`LICENSE`](LICENSE) and [`LICENSING.md`](LICENSING.md)
for the split and for the third-party notices.

<div align="center">
<sub>73 de W1VE</sub>
</div>
