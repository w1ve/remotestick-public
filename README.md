<div align="center">

# 📻 RemoteStick

**A pocket-sized remote for a real amateur radio station.**

<sub>ESP32-S3 handheld &nbsp;·&nbsp; touch screen &nbsp;·&nbsp; Opus voice &nbsp;·&nbsp; CW &nbsp;·&nbsp; live panadapter</sub>

[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
[![Status](https://img.shields.io/badge/status-in%20development-orange.svg)](#-project-status)
[![Protocol](https://img.shields.io/badge/protocol-RSP%20v0-6f42c1.svg)](protocol/RSP-v0.md)
[![Platform](https://img.shields.io/badge/platform-ESP32--S3-e7352c.svg)](firmware/)
[![Framework](https://img.shields.io/badge/framework-ESP--IDF%205.3-000000.svg)](firmware/)
[![UI](https://img.shields.io/badge/UI-LVGL%208-2d8cf0.svg)](firmware/)
[![Releases](https://img.shields.io/badge/releases-none%20yet-red.svg)](#-project-status)

</div>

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

<!-- TODO: add a photo of the stick on the radio page here -->

---

## ⚙️ How it works

Three parts, and only the last one is you.

```mermaid
flowchart LR
    RADIO["📻 Radio<br/>ICOM · Kenwood · Yaesu · Elecraft"]
    AGENT["🖥️ Station agent<br/>Windows service<br/><i>closed source</i>"]
    RELAY["☁️ Relay<br/>behind a Cloudflare tunnel<br/><i>closed source</i>"]
    STICK["📱 RemoteStick<br/>ESP32-S3 handheld<br/><b>this repository</b>"]

    RADIO <-->|"CAT / CI-V · USB audio"| AGENT
    AGENT <-->|"WebSocket · Opus"| RELAY
    RELAY <-->|"WebSocket · Opus"| STICK
```

### 🖥️ The station agent

A Windows service on the PC next to the radio. It speaks the radio's own language (Icom CI-V,
Kenwood ASCII CAT, Yaesu CAT, Elecraft K4 network) and translates it to one simple protocol.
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
| ⌨️ **Send CW** | Six macros, speed slider, and a web CW keyboard from your phone |
| 🧭 **Work anywhere** | Wi-Fi setup page on the stick, auto-orientation, Morse announcements |

The setup page is served by the stick itself. Point a browser at its address to set the station
name, the relay or a direct connection, the account key, CW macros and display options.

---

## 📡 Radios

The station agent supports these radios today:

| Radio | Link | Notes |
|---|---|---|
| Icom IC-7610 | USB CI-V | Two receivers, panadapter at 115200 baud |
| Icom IC-7300 / IC-7300MK2 | USB CI-V | One receiver, panadapter at 115200 baud |
| Kenwood TS-590S / TS-590SG | USB or RS-232 | No scope over CAT |
| Yaesu FTDX10 | USB (Enhanced COM) | No scope over CAT |
| Yaesu FTDX101D / FTDX101MP | USB (Enhanced COM) | Two receivers, no scope over CAT |
| Elecraft K4 | Network, port 9205 | The K4 streams its own audio |

The IC-7610 path is proven on a real radio. The IC-7300, TS-590 and Yaesu paths are tested
against simulators and still need time on real hardware. Radio drivers live in the closed
station agent, so a new radio cannot be added here — but a protocol change that a driver needs
is very welcome against [`protocol/RSP-v0.md`](protocol/RSP-v0.md).

---

## 📦 Open and closed

| Part | Where | License |
|---|---|---|
| Stick firmware | [`firmware/`](firmware/) | **MIT** |
| Protocol specification | [`protocol/`](protocol/) | **MIT** |
| Station agent | separate, closed | Proprietary |
| Relay server | separate, closed | Proprietary |

The firmware and the protocol are open on purpose: read the spec, build your own client, fork
the firmware, add a feature. The hosted relay and the station agent are the product.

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

**There are no public releases yet.** The code is in flux: files move, names change, and the
protocol is still `v0`. Releases are coming very soon.

| | |
|---|---|
| Firmware | ✅ Builds and runs on hardware |
| Station agent | ✅ Working, private |
| Relay | ✅ Live, private |
| Public release | ⏳ **This is next** |

Watch or star the repository to see the first release. The tag will be `v0.1`.

---

## 🤝 Contributing

Bug reports and pull requests are welcome, and so is a plain "it works on my radio".

The most useful report includes:

- the radio model and firmware version,
- what you did, and what happened,
- the serial log or a photo of the screen.

Good places to help: the touch UI, the audio path, the Wi-Fi and relay handling, and the
documentation. Please keep MIT code in `firmware/` and `protocol/`, and do not copy closed code
into them.

---

## 📄 License

MIT, copyright © 2026 Gerry Hull, W1VE. See [`LICENSE`](LICENSE) and
[`LICENSING.md`](LICENSING.md) for the split and for the third-party notices.

<div align="center">
<sub>73 de W1VE</sub>
</div>
