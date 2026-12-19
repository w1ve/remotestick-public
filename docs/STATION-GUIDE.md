# RemoteStick Station Agent Operations Guide

The Station Agent runs on the computer next to your radio. It connects out to the relay,
turns RemoteStick commands into radio CAT commands, carries Opus audio, and enforces
transmit safety. This guide covers installation, first-time setup, every control panel
tab, the tray icon, day-to-day operation, and troubleshooting.

> **Safety first.** The station can key a real transmitter. Use a dummy load or low power
> while you test it. Set the radio's transmit time limit. Do not leave a station unattended
> while it can transmit. The software comes with no warranty.

## Before you start

- **Station computer.** One Windows PC, Mac, or Linux computer (x86_64 or arm64) that stays
  on and connected to the radio and to the internet. The station needs a relay account key
  from the relay (the same key goes into the stick). The station dials out to the relay, so
  it needs no open port and no fixed address on your network.
- **The programs.** The station is made of four programs: `rs-station` (the background
  agent service), `rs-station-tray` (tray icon and notifications), `rs-station-panel` (the
  control panel), and `rs-ft8` (the optional FT8/FT4 modem sidecar).
- **Images in this guide.** The panel pictures show a Windows test station with a sample
  configuration. The dummy TS-590SG, serial ports, hosts, callsigns, frequencies and
  readings are examples. The real values come from your station.
- **Account key.** Find your 26-character account key from the relay admin or the relay key
  page. Keep it private: anyone with the key can connect to your station.

## Quick start

1. **Install the Station Agent** for your operating system (see the next section).
2. **Open the control panel.** Use the tray icon (**Open control panel**) or the Start
   menu / application menu shortcut.
3. **Enter the relay account key** in the **Relay** tab and press **Save relay settings**.
   The header pill should change to **Relay online (CALL)**.
4. **Add your radio** in the **Radios** tab. Pick the model and serial port, then press
   **Add radio**. Make sure the radio you want has the **Default** button selected.
5. **Set up hardware (optional)** in the **Hardware** tab: rotators, amplifier, LPC9 AC
   switch and the LCUS-1 power relay.
6. **Test with a dummy radio.** Add a radio with model **Kenwood TS-590SG (dummy)** to test
   the panel, relay, audio and stick without a real radio. It sends white noise on the
   audio channel and needs no serial port or sound card.
7. **Connect your stick.** The operator picks a radio on the stick; the station opens only
   the selected radio for the remote user. The header pill shows the live radio and the
   **Clients** count.

## Installation

All downloads are on the
[Releases page](https://github.com/w1ve/remotestick-public/releases). The alpha builds are
not code-signed. Download only from the Releases page.

### Windows

Run **`rs-station-setup.exe`**. It asks for administrator rights and installs or updates
the station in `C:\Program Files\RemoteStick`:

| Program | Purpose |
|---|---|
| `rs-station.exe` | Station service `RemoteStickStation`, starts with Windows |
| `rs-station-tray.exe` | Tray icon and notifications, starts at every logon |
| `rs-station-panel.exe` | Control panel window (960 × 540) |

The installer stops and removes any old `RemoteStickStation` service, closes the tray and
panel, copies the agent, tray icon and control panel, starts the service, and adds Start
menu shortcuts plus an Apps entry. Your settings stay in `%ProgramData%\RemoteStick`.

- Quiet install: `rs-station-setup.exe /quiet` (log in `%ProgramData%\RemoteStick\setup.log`).
- Uninstall: Windows Settings > Apps, or `rs-station-setup.exe /uninstall`. Uninstall keeps
  the settings folder.
- Unpack the FT8/FT4 sidecar `rs-ft8.exe` from the separate zip and run it beside the
  installed agent (see **FT8 and FT4** below).

### macOS

Open `rs-station-<version>-macos-universal.pkg` (universal: Apple silicon and Intel) and
follow the installer. The alpha package is ad-hoc signed and not notarized; if
Gatekeeper blocks it, allow it in System Settings > Privacy & Security. From a terminal:

```
sudo installer -pkg rs-station-<version>-macos-universal.pkg -target /
```

The package puts `RemoteStick Station.app` in `/Applications` (all four programs are in
`Contents/MacOS/`) and links in `/usr/local/bin`. When a desktop user is logged in, it
installs and starts the per-user station LaunchAgent and the tray login item. Open the
control panel from the tray menu or from `/Applications/RemoteStick Station.app/Contents/MacOS/rs-station-panel`.

Service commands (no sudo):

```
rs-station service install | uninstall | start | stop | status
```

On first use, approve **Microphone** (CoreAudio) and, on macOS 15 or later, **Local
Network** for **RemoteStick Station** in System Settings > Privacy & Security. If the
prompt does not appear under launchd, stop the service, run
`open -na "/Applications/RemoteStick Station.app" --args run`, approve the prompts, quit
that instance, and start the service again. If the Application Firewall is on, allow
incoming connections for the app, or the direct link stays off and the relay is used.

### Linux

Unpack the tar.gz for your CPU (x86_64 or aarch64) and run `./install.sh` (no sudo). It
copies the programs to `~/.local/share/remotestick`, installs and starts the per-user
systemd service `remotestick-station.service`, sets the tray icon to start at every login,
adds the panel to the application menu, and starts the tray when a desktop session is
present. `./uninstall.sh` removes the service, autostart entry, menu entry and programs;
settings stay in `~/.config/remotestick/`.

Service commands (no sudo):

```
rs-station service install | uninstall | start | stop | status
```

The service is a systemd user service in
`~/.config/systemd/user/remotestick-station.service`; it starts at login, and at boot when
lingering is enabled. For a headless system (for example a Raspberry Pi), run
`./rs-station run` or `rs-station service install`; the agent works without a desktop.
Tray and panel need the desktop libraries listed in the station README:

```
sudo apt install libwebkit2gtk-4.1-0 libgtk-3-0 libayatana-appindicator3-1 libxdo3 libasound2
```

Station audio uses ALSA. The serial user must be in the `dialout` group to open
`/dev/ttyUSB*` ports. Start the sidecar beside the agent when you use FT8/FT4:

```
./rs-ft8 --listen 127.0.0.1:8792 &
./rs-station run
```

### Where the files live

| | Windows | macOS | Linux |
|---|---|---|---|
| Programs | `C:\Program Files\RemoteStick` | `/Applications/RemoteStick Station.app/Contents/MacOS` | `~/.local/share/remotestick` |
| Settings and logs | `%ProgramData%\RemoteStick` | `~/.config/remotestick` | `~/.config/remotestick` |
| Main files | `station.json`, `station.log`, `direct-cert.pem`, `adif\` | same | same |

The agent keeps the settings folder private (SYSTEM, Administrators and the user that
runs the agent on Windows). For a test station, you can point the agent, tray and panel at
another folder with the `RS_STATION_DIR` environment variable; all three must use the same
folder.

## Control panel overview

The panel has five tabs: **Live**, **Radios**, **Hardware**, **Relay** and **Log**. The
top bar has a **File** menu with **Hide**, **Exit** and **About**. **Hide** hides the panel
window (open it again from the tray). **Exit** stops the agent, the tray icon and the panel.

The header pills show the station state at a glance:

| Pill | Meaning |
|---|---|
| **Relay online (CALL)** | The agent is connected to the relay as your account. Other states: **Relay connecting**, **Relay offline**, **Relay denied**, **Relay no key**. Hover the pill for the detail. |
| **Radio … connected** | The active radio profile and model, and the link state. **off (port free)** means no remote user is connected and the ports are released. **opening**, **port busy** and **not available** show why a radio cannot open. **No radio** means no radio is set up. |
| **Clients N** | Number of remote clients (sticks) currently attached. Green when one or more are attached. |
| **TX lease: client N** | Shown while a client holds the transmit lease. |

### Live tab

![Live tab](screens/station/01_live.png)

The **Live** tab shows the radio state reported by the active driver:

- **VFO A and VFO B cards.** Each card shows frequency and mode with the band. The
  selected VFO card has an amber border. **A** is the receive VFO in the example
  (`14.250.000 USB 20m`); **B** is on `7.030.000 CW 40m`.
- **State facts.** **State** is **RX** or **TX** (and **CW sending** while CW text is
  going out). **Selected / RX / TX** show which VFO is selected, receiving and
  transmitting, and **SPLIT** when split is on. **RIT** shows on/off and offset in Hz.
  Also shown: tuning **Step**, **CW** speed in wpm, **Meter** (S-meter in receive, forward
  power and SWR in transmit), **Sweeps sent** (panadapter spectrum frames) and **Commands**
  (radio commands sent).
- **Audio.** When station audio is streaming, this shows the input level in dBFS, audio
  frames sent to the stick, and frames played from the stick. **VOICE TX** appears while
  voice is being transmitted. If audio is off, the reason is shown.
- **Radio detail.** A short line from the driver (for example the dummy TS-590SG white
  noise source).
- **Disconnect radio (free the port).** Releases the radio at once, stops audio and any
  FT8/FT4 operation, and frees the port for local programs. Remote clients stay attached
  and see the radio off state. The button is disabled when no radio is open.

The radio opens only when a remote user connects, so a local logging or digital program
can use the radio's serial port while nobody is connected.

### Radios tab

![Radios tab](screens/station/02_radios.png)

The **Radios** tab lists every radio the stick can offer.

- **Radio table.** Columns are **Default**, **Name**, **Radio**, **Connection** and the
  **Edit** / **Delete** buttons. The **Default** radio is the one the station opens when a
  remote user connects. Click another Default button to change it. **Connection** shows
  the serial port and baud rate (plus CI-V address for Icom), the K4 network address, or
  `simulated` for the dummy. **Edit** loads the radio into the form below; **Delete**
  removes it after a confirmation.
- **Add or edit a radio.** Enter a **Name**, choose the **Model**, then fill the fields
  that the model needs. The form shows only the fields for the selected link type:

| Field | Used for | Notes |
|---|---|---|
| Serial port | Icom, Kenwood, Yaesu, K3/K3S | Pick from the dropdown. Press **↻** to look again. |
| Baud | Serial radios | Must match the radio's CAT/CI-V baud rate. Defaults: 115200 for Icom and TS-590, 38400 for Yaesu and K3/K3S. |
| CI-V address (hex) | Icom | Factory default: IC-7610 `98`, IC-7300 `94`, IC-7300MK2 `B6`. |
| K4 address, TCP port, Remote password | Elecraft K4 | Radio network address; port 9205; remote password from the radio (leave blank to keep the stored password). |
| Station audio | Serial radios | **On (radio's USB sound card)** sends Opus audio straight through the relay. Set **Off** for a K3 without USB audio and use Mumble. |
| Audio from the radio, Audio to the radio | Serial radios with audio on | **Automatic** finds the radio's USB Audio CODEC; pick specific devices when you have several sound cards. |
| Transmit level (dB), Transmit voice EQ | Serial radios with audio on | Defaults: -6 dB, EQ on. |

- **Serial port list.** The dropdown is filled from the live port list in COM-port order
  (COM2 before COM10; `/dev/ttyUSB2` before `/dev/ttyUSB10`). The list updates by itself
  when USB devices are connected or removed (the panel checks every second). A selected
  port is kept unless that device is removed; then the selection clears. A saved port
  that is not connected when the form loads is shown marked **(not present now)** so you
  can see it while the device is unplugged.
- **Model notes in the form.** Selecting a model shows its setup hint under the fields:
  - **IC-7610 / IC-7300 / IC-7300MK2:** USB CI-V. The scope works only at 115200 baud with
    CI-V USB Port = *Unlink from [REMOTE]*; at lower rates everything else works without
    it.
  - **TS-590S / TS-590SG:** USB or RS-232; set the radio's menu baud rate. No scope over
    CAT. The dummy model needs no port or sound card.
  - **FTDX10 / FTDX101D / FTDX101MP:** use the **Enhanced COM Port**, not the Standard
    one. Baud is the radio's CAT RATE (38400 recommended). Turn BK-IN on for CW from the
    stick: the station uses CW keyer memory 1 and restores it. No scope over CAT.
  - **Elecraft K4:** network address, port 9205, and the remote password (Menu >
    Remote).
  - **Elecraft K3 / K3S:** USB cable to the KIO3B USB port (or RS-232). Set the radio's
    RS232 baud rate to match; 38400 is recommended over USB (the station also tries
    19200, 9600 and 4800). No scope over CAT. With the KIO3B USB audio upgrade, station
    audio uses the radio's USB sound card: set the radio's **MIC SEL** to USB (or LINE IN)
    and use about 2.7–3 kHz width in DATA mode for FT8/FT4. A K3 without USB audio: set
    **Station audio** to **Off** and use Mumble.
- Press **Add radio** (or **Save radio**) to store the change. **Cancel** leaves the edit
  without saving. Changes are applied to the running agent without a restart.

### Hardware tab

The **Hardware** tab sets the station location, up to four rotators, one amplifier, the
Digital Loggers LPC9 AC switch and the LCUS-1 radio power relay. The form is long, so the
guide shows it in two pictures.

![Hardware tab, location and rotators](screens/station/03_hardware.png)

- **Station location.** Latitude and longitude in decimal degrees. The station uses them
  to compute the six rotator preset bearings for the stick; without the location the
  stick disables the presets.
- **Rotator 1–4.** Up to four rotators can be set up; all appear on the same stick map,
  each with its own color and distance from the edge. Give each rotator a **Name** and
  choose its **Type** and **Link**:
  - **Green Heron RT21 (DCU-1 serial):** link **Serial (RT21)**; set the serial port
    (dropdown) and baud (default 4800).
  - **PSTRotator:** link **PSTRotator TCP (rotctld, 4533)** or **PSTRotator UDP (XML,
    12000)**; set the host and TCP/UDP port. PSTRotator TCP uses its rotctld server
    (default 4533); UDP uses the PSTRotator XML server (default 12000).
  - An empty **Name** means that rotator slot is not used.

![Hardware tab, amplifier, LPC9 and LCUS-1 relay](screens/station/04_hardware_power.png)

- **Amplifier (one at a time).** Choose **Enable** On or Off, the **Type** (Elecraft
  KPA-1500, Alpha 87A (AlphaMate protocol) or SPE 2K-FA) and the **Link** (**Serial** or
  **Direct IP (KPA-1500 port 1500 only)**). For a serial link choose the port and baud
  (typical defaults: 38400 KPA-1500, 4800 Alpha 87A, 115200 SPE 2K-FA). For direct IP
  enter the KPA-1500 IP address and port 1500. KPA-1500 IP control connects directly to
  port 1500, not host mode. Turning **Enable** Off keeps the settings but does not open
  the link.
- **Digital Loggers LPC9.** Choose **Enable** On or Off, then the IP address, HTTP port
  (default 80), username and password. On the switch, enable **Allow REST-style API**.
  Password is masked; leave it blank to keep the stored password. Turning **Enable** Off
  keeps the settings but does not use the link. When the LPC9 is online, the stick shows
  **Power Control** on its radio-select page.
- **Radio power relay (LCUS-1 USB relay).** Wire the relay's normally-open (NO) and ground
  contacts to the radio's power-on contact on the Aux connector. The LCUS-1 is a CH340 USB
  serial device. The station probes CH340 serial ports with a read-only status query. The
  **status line** shows what was found:
  - **LCUS-1 found on COM…** The checkbox **Pulse the relay for 1 second when an Elecraft
    K3 or K4 radio cannot be found (relay NO/GND to the radio's power-on contact)** appears
    in place of the port dropdown. Tick it to enable the pulse and press **Save hardware**.
    The port that answered is kept automatically.
  - **No LCUS-1 found. Plug it in, or select its serial port.** (Shown in the picture,
    where no LCUS-1 is attached.) Pick the LCUS-1's port in the **LCUS-1 serial port**
    dropdown and press **Save hardware**. **Automatic (probe for LCUS-1)** keeps probing.
  - With the option on, a K3, K3S or K4 that cannot be found (its serial port does not
    answer, or the K4 address is unreachable) gets a 1-second ON pulse, then the station
    retries for up to 20 seconds (K3/K3S) or 45 seconds (K4). The relay pulse and boot wait
    run in the background: the stick gets the radio list at once (the radio shows
    "powering on with the LCUS-1 relay") and the list is sent again as soon as the radio
    answers. A port that is busy in another program is never pulsed, and a second check
    while the radio is booting does not pulse again.
- **Save hardware** stores the rotator, amplifier, LPC9 and LCUS-1 settings. Serial port
  lists update by themselves as USB devices come and go.

### Relay tab

![Relay tab](screens/station/05_relay.png)

The **Relay** tab sets the account the agent uses to connect out to the relay.

- **Relay server.** Choose **W1VE's free web relay** (the normal choice: connects to the
  hosted RemoteStick relay) or **Custom relay** and enter a Relay URL beginning with
  `wss://` (use `ws://` only for local testing). Press **Get Key** to open the RemoteStick
  Relay Key Authorization page in your browser.
- **Account key.** Enter the 26-character key from the relay admin. The same key goes into
  the RemoteStick. The key is never shown after saving; the field shows `key is set
  (…XXXX); type to replace`. Leave the field empty to keep the current key. Type a new key
  to replace it.
- Press **Save relay settings**. The agent reconnects with the new relay or key at once;
  the header pill shows **Relay online (CALL)** when the relay accepts the station. If the
  key is wrong or revoked the pill shows **Relay denied**; if another agent is already
  online with the same account, the relay refuses the second station with `station already
  connected`.

### Log tab

![Log tab](screens/station/06_log.png)

The **Log** tab shows the most recent agent log lines from memory, updated every few
seconds. Use it to check startup, relay login, client connections, radio opens, audio
start and warnings (for example a radio that did not power on because no LCUS-1 relay was
found). The footer shows the agent version and the path of `station.json`. The full log is
kept in `station.log` in the station data folder.

## The tray icon

The tray icon shows the station state at a glance:

- **Green circle:** the station holds the radio.
- **Red:** the radio port is free (or busy with another program).

The tray menu shows the station name, the live detail, and these items:

- **Disconnect radio (free the port):** releases the radio now (same as the Live tab
  button).
- **Open control panel:** opens or brings back the panel window.
- **Exit tray icon:** stops the tray icon only; the station agent service keeps running.

When the panel is hidden or closed, the tray shows notifications titled **RemoteStick**:
when a remote user connects (with the radio, its port or address, and whether the link is
direct or through the relay), every 10 minutes with the session time, and when the user
disconnects. Notifications are quiet while the panel is in view.

## Remote operation

- **Radio selection.** When a RemoteStick connects, the station checks each configured
  radio (serial port present and free, radio on; for a K4, the network address answers)
  and sends the list to the stick. The operator picks a radio there. A radio that another
  program holds, that is off, or that is unplugged shows disabled with the reason. When no
  radio is available, the stick shows **No radio available** and does not fail the
  connection.
- **Ports are shared, not held.** The service does not hold any serial port when no remote
  user is connected. When the last RemoteStick leaves, the radio is released and the port
  is free again. Rotator and amplifier links also open only while a remote user is
  connected.
- **Transmit safety.** The station grants one transmit lease at a time. It keys the radio
  only for the lease holder, unkeys when the stick's audio stops (0.6 s), when the lease
  ends, or at the hard time limit. CW text keys the radio only in CW mode with break-in on
  (the K3 driver switches to CW itself). A lost connection cannot leave a carrier on the
  air.
- **Station audio (Opus).** Icom, Kenwood, Yaesu and K3/K3S radios with a USB sound card
  send audio straight through the relay (Opus, 16 kHz, about 8–24 kbit/s), with no Mumble
  server. The station finds the radio's USB Audio CODEC by itself, or you pick devices per
  radio in the **Radios** tab. While the station holds the radio it switches the radio's
  voice and data inputs to USB and restores the old settings when it releases the radio.
  Voice transmit needs the transmit lease; the station keys the radio by CAT, sends the
  microphone audio to the radio's USB sound card, and unkeys when audio stops, the lease
  ends, or after 3 minutes.
- **Mumble.** The station agent has no Mumble client. The stick's Mumble audio path is
  separate: the stick connects to a Mumble server, and a Mumble client at the radio
  handles the radio audio and PTT. The station still does CAT control. Use this path for a
  K3 without USB audio or when you prefer Mumble.
- **Direct link.** The station tries to open one TCP port on the router with NAT-PMP
  (`direct.port`, default 8796) and serves the stick over TLS with its own certificate
  (`direct-cert.pem` in the station data folder). It sends the address and certificate to
  the stick over the relay; the stick pins the certificate, switches to the direct link
  and keeps the relay as a fallback. If the router does not answer NAT-PMP, the port is
  taken, or the firewall refuses it, no offer is sent and everything works on the relay.
  The agent adds a Windows firewall rule when it can. To stay relay-only, set
  `"direct": {"enabled": false}` in `station.json` and restart the agent.

## FT8 and FT4

FT8 and FT4 run at the station in a separate program, `rs-ft8`, built from the GPL-3.0
sidecar. The station agent does not link it; they talk over the local loopback address
`127.0.0.1:8792`.

1. Put `rs-ft8.exe` (Windows) or `rs-ft8` (macOS/Linux) on the station computer.
2. Keep it on loopback, next to the agent:
   - Windows: `rs-ft8.exe --listen 127.0.0.1:8792`
   - macOS/Linux: `./rs-ft8 --listen 127.0.0.1:8792 &`
   It can run as a service beside the station agent.
3. The `ft8` block in `station.json` sets `sidecar` (`127.0.0.1:8792`), `grid` (4 or 6
   Maidenhead characters, e.g. `EN19KV`), `tx_hz`, `retries`, `auto_log` and `log_dir`.
   The grid must be valid before calling; the stick's FT8 page and **Sequence Defaults**
   page show and change the grid, TX audio, retries and auto-log. The call is the account
   callsign from the relay; it is not set on the stick.
4. On the stick choose **FT8** or **FT4** from the mode menu. The station sets the radio
   to the data mode and standard dial for the band (K3/K3S use DATA A: DATA mode with the
   DATA A sub-mode) and keys the transmitter itself. QSOs log to `adif\<CALL>.adi` (ADIF
   3.1.4) in the station data folder, or under `log_dir`. The station sends each record
   to the stick.

If the sidecar is not running, the stick's FT8 page shows the socket error; the rest of
the station works as before.

## Command line

The `rs-station` program also works from a terminal:

```
rs-station run                         run in this console (Ctrl+C stops)
rs-station service install|uninstall|start|stop|status
rs-station ports                       list serial ports (COM-port order)
rs-station probe <model> <port|host> [baud|password] [civ]
                                       talk to a radio for 10 s (stop the service first)
rs-station key <KEY>                   store the account key
rs-station relay <wss://…/v0/station>  store the relay URL
rs-station add <name> <model> [port|host] [civ|password] [baud]
                                       add or replace a radio
rs-station use <name>                  make a radio the active one
rs-station show                        print the configuration (key hidden)
```

Models for `add`: `ic-7610 ic-7300 ic-7300-mk2 ts-590s ts-590sg ts-590sg-dummy ftdx10
ftdx101d ftdx101mp k4 k3 k3s mock`. The dummy needs no port or host:
`rs-station add Dummy ts-590sg-dummy`. A running service picks up command-line changes
when it is restarted, or when you save from the panel. Service management needs an
Administrator prompt on Windows; macOS and Linux use a per-user service and need no sudo.

## Radio setup notes

- **IC-7610:** USB cable to [USB 1]. Baud must match MENU > SET > Connectors > CI-V >
  CI-V USB Baud Rate. The scope works only at 115200 with CI-V USB Port = *Unlink from
  [REMOTE]*; at lower rates everything else works without it. Address 98h.
- **IC-7300 / IC-7300MK2:** as the IC-7610; factory addresses 94h / B6h. The agent selects
  VFO A when it connects.
- **TS-590S / TS-590SG:** baud rate as set in the radio's menu. No scope over CAT.
- **FTDX10 / FTDX101D / FTDX101MP:** Enhanced COM Port; baud = CAT RATE (38400
  recommended). No scope over CAT.
- **Elecraft K4:** network address, port 9205, remote password. The K4 streams its own
  audio.
- **Elecraft K3 / K3S:** KIO3B USB port (or RS-232), 38400 recommended. The driver puts
  the radio in K3 extended mode. VFO A is always the receive VFO, so Main/Sub is an A/B
  swap; split is TX on VFO B. RIT, split, CW text (KY), CW speed, S-meter, SWR and power
  bars work; no scope over CAT. FT8/FT4 use DATA A. USB audio: set MIC SEL to USB or
  LINE IN; without USB audio set Station audio Off and use Mumble.
- **TS-590SG (dummy) / Test radio (simulated):** for testing only. The dummy looks like a
  TS-590SG and sends white noise at about -10 dBFS peak on the audio channel. The test
  radio sends a tone.

## Troubleshooting

| Symptom | Check |
|---|---|
| Panel says **Agent not running** or cannot reach the agent | The station service is stopped or not installed. Start it: `rs-station service start` (Windows: Administrator prompt), or check the service in Windows Services / LaunchAgent / systemd. |
| Header pill **Relay no key** | Enter the account key in the **Relay** tab and save. |
| Header pill **Relay denied** | Check the 26-character key. If the detail says `station already connected`, another agent or computer is online with the same account and the relay refuses the second station. |
| Header pill **Relay offline** | The station cannot reach the relay URL. Check the internet connection and the relay URL under **Relay**. With a custom relay, check `wss://` and the host name. |
| Radio shows **port busy** or **not available** | Another program (for example WSJT-X or a logging program) holds the serial port, or the radio is off or unplugged. Close the other program or use **Disconnect radio (free the port)** if a session is stuck. |
| Radio does not answer at the configured baud | Check the radio's CAT/CI-V baud rate and the radio's CI-V address (Icom). For K3/K3S the agent tries the other K3 rates after the selected rate. Use `rs-station probe` with the service stopped. |
| LCUS-1 not found | Plug in the LCUS-1 (CH340 USB serial), press the port dropdown and pick its port, or leave **Automatic (probe for LCUS-1)**. If the port is in use by another program, it is not pulsed. The LCUS-1 works only for K3, K3S and K4 profiles. |
| K3/K4 does not power on with the relay | Tick the checkbox in **Hardware**, save, and confirm the relay NO/GND contacts are wired to the radio's power-on contact. The station retries for 20 s (K3/K3S) or 45 s (K4). |
| No receive audio | In **Radios**, check **Station audio** is On, and check **Audio from the radio** / **Audio to the radio** are Automatic or the radio's USB Audio CODEC. On the Mumble path, check the Mumble client at the station. On a K3 without USB audio, set Station audio Off and use Mumble. |
| A K3 does not transmit voice from the stick | Set the radio's MIC SEL to USB (or LINE IN) for the station sound-card path. |
| Stick shows no panadapter | The model has no scope over CAT (TS-590, Yaesu FTDX, K3/K3S), or an Icom is below 115200 baud or CI-V USB Port is not *Unlink from [REMOTE]*. |
| FT8 page shows a socket error | Start `rs-ft8 --listen 127.0.0.1:8792` on the station computer. The station must reach the sidecar on loopback. |
| Broadcast/transmit safety | Do not leave a station unattended while it can transmit. Use a dummy load or low power during tests, set the radio's transmit time limit, and check the **TX lease** pill and **Live** state. |

For more detail, check the **Log** tab first; it shows the agent's own reason for most
failures. The full log is `station.log` in the station data folder.

## Related documents

- [RemoteStick User Guide](USER-GUIDE.md) — every stick screen with a picture.
- [Releases page](https://github.com/w1ve/remotestick-public/releases) — station downloads,
  checksums and release notes.
- [RemoteStick Protocol (RSP)](../protocol/RSP-v0.md) — the protocol between the stick,
  relay and station.
- The station README in the downloads — platform build notes and development details.
