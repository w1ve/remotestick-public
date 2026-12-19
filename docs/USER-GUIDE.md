# RemoteStick User Guide

RemoteStick is a small touch-screen remote control for an amateur radio station. It connects to a RemoteStick station through the relay (or a direct link) and shows the radio's frequency, mode, meters, audio and CW controls. This guide explains every screen of the stick.

> **Safety first.** The stick can key a real transmitter. Use a dummy load or low power while you test it. Set the radio's transmit time limit. Do not leave a station unattended while it can transmit. The software comes with no warranty.

## Before you start

- **Stick controls.** The stick has a touch screen and one button, the **BOOT** key. Use the touch screen for all menus. Hold **BOOT** to transmit on the radio page or the Mumble page. The screen turns with the stick on portrait pages. The panadapter, FT8, FT8 defaults and amplifier pages use the wide landscape layout.
- **Station key.** You need the station's relay account key. Enter it on the stick's setup web page. The page address is shown on the startup screen, for example `http://192.168.88.210`. On the same page you can set the station name, relay or direct link, station Mumble server, CW macros and display options.
- **Firmware.** To install or update the firmware, connect the stick to a computer with a USB-C data cable and open the [firmware installer](https://w1ve.github.io/remotestick-public/install/) in Chrome or Edge. Click **Install RemoteStick** and pick the stick's serial port. Leave **Erase device** unchecked to keep your saved Wi-Fi and station settings. The stick restarts when the install finishes.
- **Touch controls.** Tap a button to use it. Touch and hold a button where this guide says "hold". A roller pill shows a value; tap it to open a five-row list, then turn the list to pick a value. Drag the large tuning dial with your finger. Drag the panadapter or rotator map to move it.
- **Screen images.** The pictures in this guide come from the stick's built-in sample gallery and from tests with a dummy TS-590SG radio. All Wi-Fi names, server names, hosts, callsigns and readings in the pictures are examples. The real values come from your station.

## Quick start

1. **Power on the stick.** The startup screen shows the Wi-Fi state. If the stick is not on Wi-Fi, tap **Wi-Fi Setup** and pick your network (screen 15).
2. **Open the setup web page** on a phone or computer at the address on the startup screen. Enter the station key and check the relay or direct link setting.
3. **Tap Connect.** If the station offers more than one radio, pick the radio you want (screen 5). If there is one radio, the radio page opens.
4. **Pick the audio path** in Settings (screens 13 and 24). **Opus Audio** is the normal path: radio audio and push-to-talk go straight through the station. **Mumble Audio** uses a Mumble server.
5. **Use the radio page** to change mode and band, tune, talk or send CW. Use **RIT / SPLT** for the clarifier, split and VFO swap (screens 21 to 23).

---

## Screen 1: Startup

| Image | Description |
|:---:|---|
| <img src="screens/01_startup.png" width="172" alt="Startup screen with Wi-Fi state, station name, Connect button and Settings button"> | **Startup.** This is the first screen after power-on and the place to start a session. The **Wi-Fi card** shows the network name, IP address and signal level (green is strong, yellow is fair, red is weak). If the stick is not on Wi-Fi, the card shows a **Wi-Fi Setup** button. Below it is the station name and how the station will connect: a radio name through the relay, with the audio path. **Connect** starts the link; it is disabled while Wi-Fi is down. **Setup** shows the web page address. **Settings** opens the settings screen before you connect. The footer shows the copyright and a green battery icon with the charge level. A lightning bolt shows charging; with no battery fitted, the empty battery icon shows the lightning bolt. |

## Screen 2: Radio in SSB mode

| Image | Description |
|:---:|---|
| <img src="screens/02_radio_ssb.png" width="172" alt="Radio page in USB mode with PTT, panadapter button, Main/Sub/RIT, frequency, S-meter and tuning dial"> | **Radio page, voice mode.** This is the main control screen. **Mode** and **Band** change with a tap (next) or a hold (previous). **PUSH TO TALK** sends voice on the selected audio path: hold it, or hold the **BOOT** key. Turn on **Latch PTT** in Settings to use a tap instead. The **Panadapter** button opens the wide spectrum page when the radio has a scope. **Main / Sub** (or **VFO A / VFO B** on single-receiver radios) chooses the receive VFO; tap the other one to swap VFOs. **RIT** starts the clarifier (see screens 21 to 23). The frequency card shows the receive frequency. Tap the underlined tuning digit to change the step: tap the 1 kHz, 100 Hz or 10 Hz digit so it is underlined. The dial tunes the radio; turn it slowly for single steps, or flick it for faster tuning. The S-meter shows receive signal from S1 to S9 and up to +60 dB over S9. While transmitting, the meter area changes to **Power** and **SWR**. The bottom line shows the link state (**Relay** or **Direct**), **Bye** to disconnect, and the settings gear. On a relay station, the **Radio** button at the top opens the radio picker. Pick another radio and the session stays up; tap **Back** to keep the current radio. |

## Screen 3: Radio in CW mode

| Image | Description |
|:---:|---|
| <img src="screens/03_radio_cw.png" width="172" alt="Radio page in CW mode with six CW macros, keyer speed, RIT offset and S-meter"> | **Radio page, CW mode.** The mode and band buttons, frequency card, meters, tuning dial and bottom bar work as on screen 2. The voice button is replaced by six **CW macro** buttons and the keyer **speed** control. Tap a macro to send its text. While a message is sending, the macro buttons turn red; tap any macro to stop. Use the speed arrows to open the speed list in wpm. The macro labels come from the CW macros screen (screen 16). Empty macros are disabled. In this example RIT is on: the frequency card shows `RIT +0.120` and the dial centre says **RIT**. The buttons in the place of PTT follow the **transmit** VFO: when split puts a CW VFO on transmit, the CW macros stay visible even if the receive VFO is in SSB. For CW text, the radio must be in CW mode with break-in on (the radio's own rule). |

## Screen 4: Panadapter

| Image | Description |
|:---:|---|
| <img src="screens/04_spectrum.png" width="640" alt="Landscape panadapter with spectrum trace, waterfall, frequency labels and zoom and PTT buttons"> | **Panadapter (landscape).** The top bar shows the frequency, mode, span and the current step, RIT offset or **NO SCOPE** warning. The plot shows signal strength above a scrolling waterfall. The red line marks your VFO. The dashed amber line marks the other VFO. The shaded block is the receive passband. **Tap the plot** to jump to that frequency. **Drag the plot** to tune: drag right to tune down, drag left to tune up. The right-hand buttons are **Back**, **+** (zoom in), **-** (zoom out), **M** (swap Main/Sub or VFO A/B) and **PTT**. In SSB, hold **PTT** to talk. In CW, tap **CW** to open the six macros over the plot; tap a macro to send it, or tap **STOP** to stop sending. Radios without a scope, such as the TS-590, do not show the Panadapter button. Some Icom radios show a note when the CI-V baud rate must be 115200 for the scope. |

## Screen 5: Choose a radio

| Image | Description |
|:---:|---|
| <img src="screens/05_pick_radio.png" width="172" alt="Choose a radio screen with available radios and an unavailable radio"> | **Choose a radio.** This screen appears after **Connect** when the station has more than one radio set up. Each button shows the radio's name. The line under it shows the model and port or address. The station's active radio has a violet border. Tap an available radio to open it. A radio that is off, unplugged or held by another program is greyed out and shows the reason. **Power Control** appears at the bottom only when the station has an LPC9 power switch that is online; tap it to open the outlet screen. When you leave Power Control, the stick checks the radios again and opens an available radio. **Back** disconnects and returns to the startup page. If no radio is available, the page says so and does not fail the connection. |

## Screen 6: FT8 / FT4

| Image | Description |
|:---:|---|
| <img src="screens/06_ft8.png" width="640" alt="Landscape FT8 page with decoded messages on the left, transmit log on the right and controls at the bottom"> | **FT8 / FT4 (landscape).** The station runs the modem, timing, QSO sequence and ADIF log. The top bar has **Back**, **FT8**, **FT4**, **Defaults**, the band button, dial frequency, seconds left in the slot, log count and status. **RX** on the left shows the last five decodes: time, text, signal report and audio offset. CQ lines are yellow. **TX** on the right shows the QSO call, stage and tries, then the last five sent lines. **Tap a decoded row** to call that station. **Enable TX** turns transmit on or off (red when on). **1st** and **2nd** select the transmit period. **Call CQ** starts a CQ call. **Stop** stops the sequence and turns transmit off. The note line shows warnings such as **Check the station clock**, or **TRANSMITTING**. The station sends the standard messages and turns Enable TX off when the QSO finishes or retries run out. A valid grid is needed before calling; if it is missing, the Sequence Defaults screen opens. When you leave the FT8 page, transmit stops. The radio page then shows an **FT8 RUNNING** button to return. |

## Screen 7: FT8 sequence defaults

| Image | Description |
|:---:|---|
| <img src="screens/07_ft8_defaults.png" width="640" alt="Landscape FT8 sequence defaults with grid, retry count, TX audio frequency, auto log switch, Save and Cancel"> | **FT8 sequence defaults (landscape).** **MY CALL** is read-only: it comes from the station's relay account. **MY GRID** opens the keyboard; enter 4 or 6 Maidenhead characters such as `FN54` or `FN54AA`. Only the first four characters go on air. **TX AUDIO (Hz)** sets the audio tone from 200 to 2900 Hz in 50 Hz steps. **RETRIES** sets how many times the station tries a message, from 1 to 10. **Auto log** turns ADIF logging on or off. **Save** sends the values to the station and returns to the FT8 page. **Cancel** returns without saving. If the grid is empty or not valid, the message at the bottom says what to correct. |

## Screen 8: Mumble servers

| Image | Description |
|:---:|---|
| <img src="screens/08_mumble_servers.png" width="172" alt="Mumble server list with Wi-Fi status, two sample server cards, add button and edit icons"> | **Mumble servers.** This page is the list of Mumble servers for the Mumble audio path. The Wi-Fi chip at the top opens the Wi-Fi page when tapped. Each server card shows the display name and its host line. Tap a card to connect. Touch and hold a card, or tap its pencil, to edit it. The **+** button adds a new server. When the station has its own Mumble server, that server is the first card (see screen 25). The hint at the bottom says "Tap to connect - hold to edit". **Mumble Audio** in Settings opens this page. |

## Screen 9: Edit a Mumble server

| Image | Description |
|:---:|---|
| <img src="screens/09_edit_server.png" width="172" alt="Edit server form with name, host, port, username, masked password and channel fields"> | **Edit server.** Use this form to change a saved Mumble server. Tap any field to open the text screen (screen 12). **NAME** is the name shown in the list. **HOST** is the server address or IP address; it is required. **PORT** defaults to 64738. **USERNAME** is your Mumble user name. **PASSWORD** is hidden as `********`; leave it empty for no password. **CHANNEL** is the channel to join; empty means the root channel. **Save** stores the server. **Delete** (red, on saved servers only) needs a second tap ("Tap again to delete"). The back arrow discards your changes. |

## Screen 10: Mumble session

| Image | Description |
|:---:|---|
| <img src="screens/10_mumble_session.png" width="172" alt="Mumble session with ping, channel card, users list, Mute and Deaf buttons and push-to-talk button"> | **Mumble session.** The header shows the server name, a **Rig** button to open the radio page, the settings gear, and the connection state: green dot with ping time and UDP/TCP, or a connecting or error message. The **Channel** card shows your current channel. Use the **Users** tab to see who is connected. A green dot and a highlight mark the person talking. Your own name is shown in blue. Small icons show muted or deafened users. The **Mute** and **Deaf** buttons toggle your own mute and deafen state; each turns red when on. The large **PUSH TO TALK** button sends Mumble voice: hold it, or hold **BOOT**; with **Latch PTT** on, tap it to toggle. The bar at the bottom shows the audio level. **Back** disconnects from the server and returns to the server list. This page keys Mumble only, not the station's Opus audio path. On the Mumble path, a Mumble client at the station handles the radio side. |

## Screen 11: Mumble channels

| Image | Description |
|:---:|---|
| <img src="screens/11_mumble_channels.png" width="172" alt="Mumble session with the Channels tab open showing Main, Ops and Antenna channels with user counts"> | **Mumble session, Channels tab.** Tap **Channels** to see the channel tree instead of the user list. Indentation shows parent and child channels. A number badge shows how many users are in each channel. The current channel has a violet background. Tap a channel to join it. The channel card, status line, Mute and Deaf buttons, and PUSH TO TALK stay on the screen. Tap **Users** to go back to the user list. |

## Screen 12: Text keyboard

| Image | Description |
|:---:|---|
| <img src="screens/12_text_keyboard.png" width="172" alt="Text entry screen with Display name field and on-screen keyboard"> | **Text entry.** This screen opens when you tap a text field, such as a name, host, channel, CW macro, grid or password. Type in the box at the top. The keyboard switches between lowercase, uppercase and symbols (`1#`). Use the space bar, backspace, **X** to cancel and the check mark to accept. A password field has a **Show** switch so you can check what you typed. The accepted value returns to the page that opened the keyboard. Numeric fields, such as a port or bearing, show a number keyboard. |

## Screen 13: Settings

| Image | Description |
|:---:|---|
| <img src="screens/13_settings.png" width="172" alt="Settings top section with Wi-Fi, Audio, Radio and Receive audio cards"> | **Settings (top).** The back arrow saves settings and returns to the previous page. **WI-FI** shows the connected network and IP address; **Choose network** opens the Wi-Fi screen. **AUDIO** selects **Opus Audio** or **Mumble Audio** (see screen 24). **RADIO** shows the setup web page address, the **Select Radio** button, the **CW macros** button, and **STATION CONTROL** buttons for **Rotator map**, **Amplifier** and **Power Control** when the station uses the relay. On a relay station, **Select Radio** opens the radio picker and keeps the session. The button is off until you connect. **RECEIVE AUDIO** has the **Volume** roller (tap for the list), a live receive level bar, and **Test speaker** to play a test beep. On a direct K4 connection this card also shows **RADIO RECEIVER** (Both, Main, Sub) and **RADIO GAIN**. Scroll down for the microphone, display and PTT settings on screen 14. |

## Screen 14: Settings (lower part)

| Image | Description |
|:---:|---|
| <img src="screens/14_settings_more.png" width="172" alt="Settings lower section with receive volume, mic level and gain, bass, treble, brightness, Flip screen and Latch PTT"> | **Settings (lower part).** Scroll down to reach these cards. **MIC LEVEL** is a live meter; hold the **BOOT** key to transmit while you set the level. Keep peaks out of the red. Use the **MIC GAIN**, **BASS** and **TREBLE** lists to adjust your voice (gain in 3 dB steps, bass and treble in 1 dB steps). **BRIGHT** sets the screen brightness. **Flip screen** turns the display upside down. The stick also flips the screen itself when you turn it. **Latch PTT** changes push-to-talk from hold-to-talk to tap-to-toggle on the radio, Mumble and panadapter pages. The footer shows the firmware version. |

## Screen 15: Wi-Fi

| Image | Description |
|:---:|---|
| <img src="screens/15_wifi.png" width="172" alt="Wi-Fi list with Home Wi-Fi, Club House, Field Day and Guest Network"> | **Wi-Fi.** The status line shows the current network and signal. The list shows networks found by the stick. The Wi-Fi symbol is green for a strong signal, yellow for a fair signal and red for a weak signal. The current network has a violet border. Tap a network to enter its password (with a **Show** switch if needed) and connect. Tap the refresh button in the header to scan again. The back arrow returns to the previous page. If the stick has no Wi-Fi setting at startup, the startup card has a **Wi-Fi Setup** button that opens this screen. |

## Screen 16: CW macros

| Image | Description |
|:---:|---|
| <img src="screens/16_cw_macros.png" width="172" alt="CW macros screen with six macro fields: CQ CQ W1VE, TU, 5NN, QRZ?, AGN and 73"> | **CW macros.** Six fields hold the CW messages sent from the radio page and the panadapter. Tap a field to edit its text with the keyboard. Text is stored in upper case. The `;` character is removed because it is the radio's command terminator. Keep each macro short so it fits on a button. Empty macros are disabled on the radio page. The macros appear as buttons in CW mode (screen 3) and in the panadapter CW macro panel (screen 4). The hint at the bottom shows the stick's setup page address. |

## Screen 17: Rotator map

| Image | Description |
|:---:|---|
| <img src="screens/17_rotator.png" width="172" alt="Rotator screen with three rotator selectors, world map, bearing entry, STOP and six direction presets"> | **Rotator.** Use this screen to turn station rotators. Select a rotator with its button at the top (up to four rotators). The map is centred on the station. Coloured arrows show each rotator's direction; a grey line shows its target. The status line shows the selected rotator's current and target bearing, for example `Rot 1 45.0° -> 60.0°`. **Touch and drag an arrow** on the map to set a new bearing and release to turn that rotator. You can also type a bearing from 0 to 359 in the box and tap **GO**. **STOP** stops the selected rotator at its current heading. **PRESET DIRECTION** buttons turn to common bearings (Europe, S. America, Caribbean, Africa, Asia, VK / ZL) calculated from the station location set in the station panel. Buttons are grey when the rotator is offline or no preset is available. The back arrow returns to Settings. |

## Screen 18: Amplifier

| Image | Description |
|:---:|---|
| <img src="screens/18_amplifier.png" width="640" alt="Landscape amplifier screen for an SPE 2K-FA in OPERATE with 850 W forward power, SWR 1.2 and control buttons"> | **Amplifier (landscape).** The header shows the amplifier name, a status light and its state (green in OPERATE, amber in STANDBY, grey off, red offline). The left card shows **FORWARD POWER** as a number and bar, reflected power (**REF**), **SWR**, band, antenna, ATU state and a fault or error line if one exists. The buttons depend on the amplifier model. The main controls are **POWER**, **OPERATE / STANDBY**, **TUNE**, **ATU**, **ANT** and **RESET**. A KPA-1500 adds **TUNE CANCEL**. An SPE 2K-FA hides **POWER** and adds **BAND -**, **BAND +** and **INPUT**; its power button is on the amplifier. Buttons are grey when they do not apply or the amplifier is not ready. **TUNE** can key the transmitter: use it only with a safe antenna or dummy load. The back arrow returns to Settings. |

## Screen 19: Power Control (top)

| Image | Description |
|:---:|---|
| <img src="screens/19_ac_outlets.png" width="172" alt="Power screen with LPC9 online status and outlets Radio, Amplifier, Rotator, Computer, Monitor, Lights and Spare 1"> | **Power Control.** This screen controls the outlets of an LPC9 power switch. The header says **Power**; the settings and radio-picker buttons call it **Power Control**. The status line shows whether the LPC9 is online and how many outlets can switch. Each outlet card shows a green or grey state dot, the outlet name and its state. Switched outlets have **ON**, **OFF** and **CYCLE** buttons. **ON** and **OFF** switch the outlet directly. **CYCLE** turns it off for a moment and then on again. **ON** is grey when the outlet is already on, and **OFF** is grey when it is already off. Scroll down for the remaining outlets. Be careful: an outlet may power the radio, computer or network equipment you are using. Check the outlet name before you switch it. The back arrow returns to Settings or to Choose a radio. |

## Screen 20: Power Control (lower outlets)

| Image | Description |
|:---:|---|
| <img src="screens/20_ac_outlets_more.png" width="172" alt="Power screen scrolled down to show Spare 2, UPS and Router outlets marked ALWAYS ON"> | **Power Control, lower part.** Scroll the outlet list to see the rest of the LPC9 outlets. Switchable outlets keep the **ON**, **OFF** and **CYCLE** buttons. The last two outlets are not switchable and do not have buttons; they are marked **ALWAYS ON**. In this example they are **UPS** and **Router**. If the LPC9 is offline, the status line shows the error and the buttons are disabled. |

## Screen 21: Radio with RIT on

| Image | Description |
|:---:|---|
| <img src="screens/21_radio_rit.png" width="172" alt="Radio screen on a dummy TS-590SG with VFO A at 14.074.000 USB, RIT on with +200 Hz offset and dial in RIT mode"> | **RIT on.** This screen shows a dummy TS-590SG radio on VFO A at `14.074.000` in USB. The radio's VFO names are **VFO A** and **VFO B**. Tap **RIT** once from the normal radio page to turn the clarifier on. The button turns violet and its label stays **RIT**. The frequency card shows the offset (`RIT +0.200` in this example), and the dial centre says **RIT**. While RIT is on, the tuning dial changes the RIT offset instead of the radio frequency. RIT works from -9990 Hz to +9990 Hz. Tap **RIT** again to go to split (screen 22). RIT and split are disabled while FT8 or FT4 is active. |

## Screen 22: Split: RX on B, TX on A

| Image | Description |
|:---:|---|
| <img src="screens/22_radio_split.png" width="172" alt="Radio screen in split mode with receive VFO B at 7.030.000 CW, SPLIT TX 14.074.000 and PTT shown"> | **Split.** Tap **RIT** a second time to start split. RIT turns off and its offset clears. The button now says **SPLT** and is violet. In relay mode, split uses **RX on VFO B and TX on VFO A**. The frequency card shows the receive VFO: `7.030.000` in CW on VFO B. The red line says `SPLIT TX 14.074.000`, the transmit frequency on VFO A. The dial tunes the receive VFO. **Main / Sub** (VFO A/B) buttons are disabled during split. The PTT or CW block follows the **transmit** VFO: here transmit VFO A is USB, so the screen shows **PUSH TO TALK**, not the CW macros, even though the receive VFO is CW. Tap **SPLT** again to swap the VFO contents (screen 23). With a direct K4 connection, the radio keeps its own split layout: RX on VFO A and TX on VFO B. |

## Screen 23: Split after VFO swap

| Image | Description |
|:---:|---|
| <img src="screens/23_radio_split_swapped.png" width="172" alt="Radio screen after split swap with VFO B at 14.074.000 USB, SPLIT TX 7.030.000 and CW macros shown"> | **Split after swap.** Tap **SPLT** while split is on to swap the full contents of VFO A and VFO B: both frequency and mode move. The split layout does not change: RX stays on VFO B and TX stays on VFO A. In the example, VFO B (receive) is now `14.074.000` in USB, and VFO A (transmit) is now `7.030.000` in CW. The frequency card shows the new receive VFO, and `SPLIT TX 7.030.000` shows the new transmit VFO. The mode and band controls follow the receive VFO. The transmit VFO is now CW, so the six CW macros and speed control replace **PUSH TO TALK**. Tap **SPLT** one more time to turn split off and return the button to **RIT**. The `swap` command is also available to other RSP clients; the station refuses it, split and VFO select during FT8/FT4. |

## Screen 24: Settings for audio

| Image | Description |
|:---:|---|
| <img src="screens/24_settings_audio.png" width="172" alt="Settings top section showing the Audio card with Opus Audio and Mumble Audio buttons"> | **Audio settings.** This is the same top view of Settings as screen 13, shown here for the **AUDIO** card. Use the **AUDIO** card to pick the voice and receive audio path. **Opus Audio** (the default) sends radio audio to the stick and sends your microphone audio back through the station. The station keys the radio for voice on this path. **Mumble Audio** opens the Mumble server list; pick a server and connect. With Mumble Audio, the stick uses the Mumble session screen, and a Mumble client at the station connects the radio audio and PTT. When you change the audio path, the stick stops the old audio stream and starts the new one. The **RADIO** card, **RECEIVE AUDIO** volume and **Test speaker** work with both paths. |

## Screen 25: Mumble servers with the station server

| Image | Description |
|:---:|---|
| <img src="screens/25_station_servers.png" width="172" alt="Mumble server list with the station server first, then saved Club House and Field Day servers"> | **Mumble servers with the station server.** When the station has its own Mumble server set up, that server is always the first card on the Mumble page, above your saved servers. In this example the first card is the station server (`W1VE`), followed by saved servers **Club House** and **Field Day**. Tap the station server to connect to it. Touch and hold it, or tap its pencil, to edit the station server (screen 26). The **+** button adds a saved server. The Wi-Fi chip at the top opens the Wi-Fi page. |

## Screen 26: Edit the station Mumble server

| Image | Description |
|:---:|---|
| <img src="screens/26_station_server_edit.png" width="172" alt="Station server edit form with title Station, name W1VE, host mumble.example.com, port 64738, user RemoteStick, masked password and root channel"> | **Edit the station Mumble server.** This is the same form as screen 9, but the header is **Station** and there is no Delete button. The fields set the station's own Mumble server: **NAME** (`W1VE` here), **HOST** (`mumble.example.com`), **PORT** (`64738`), **USERNAME** (`RemoteStick`), **PASSWORD** (masked, `(none)` if empty) and **CHANNEL** (empty means the root channel). **HOST** is required. Tap any field to open the text screen. **Save** stores the values for the station and returns to the server list. The back arrow discards changes. |

---

## Split, RIT and VFO swap: the button steps

The **RIT / SPLT** button has four states. Each tap moves to the next state:

| State | Button | Tuning dial | What happens |
|---|---|---|---|
| Off | **RIT** | Radio frequency | Normal tuning. |
| RIT on | **RIT** (violet) | RIT offset | The radio transmits and receives with the clarifier offset. The offset shows in the frequency card. |
| Split | **SPLT** (violet) | Receive VFO (B) | RIT turns off and its offset clears. RX is on VFO B and TX is on VFO A. `SPLIT TX` shows the transmit frequency. |
| Split after swap | **SPLT** (violet) | Receive VFO (B) | Full VFO A and B contents swap (frequency and mode). RX stays on B and TX stays on A. The next tap turns split off and returns to **RIT**. |

The **Main / Sub** (or **VFO A / VFO B**) buttons are disabled in split. The transmit VFO chooses the PTT or CW block. RIT, split, VFO select and swap are refused while FT8 or FT4 is active; leave FT8/FT4 first.

## Setup web page

The stick serves a setup web page at the address on its startup screen. Use a phone or computer on the same network. The page sets:

- the station name and the station key (relay account key),
- the relay or a direct connection,
- the station Mumble server details,
- CW macros,
- display options.

The web page also has a **Screen off** option to darken the display to save power. Press the **BOOT** key to wake the screen; that key press does not key the radio.

## Related documents

- [Station Agent Operations Guide](STATION-GUIDE.md) — install and operate the station agent, tray icon and control panel.
- [Firmware README](../firmware/README.md) — build, flash and hardware notes.
- [RemoteStick Protocol (RSP)](../protocol/RSP-v0.md) — the protocol between the stick, relay and station.
- [Releases page](https://github.com/w1ve/remotestick-public/releases) — station downloads and release notes. The station README is in the station downloads.
