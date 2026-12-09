# RemoteStick Protocol (RSP) v0 - draft

Status: **v0, implemented** by relay/ and station/ (rs-station 0.1). Date: December 6, 2026.
License: **MIT** (see `LICENSE` in this folder). Copyright (c) 2026 Gerry Hull, W1VE.
Built on the Remote Anywhere normalized model, cut down to what RemoteStick shows. Where this document is silent, that model applies.

## 1. Parts

```
 RemoteStick ──wss──►  relay (Docker)                             ◄──wss── station agent (Windows service)
 (client)                accounts, routing, dashboard            radio drivers ─► COM/USB or TCP ─► radio
```

- **Relay**: routes messages between clients and station agents. It never talks to a radio
  and never interprets radio commands; it checks keys, routes, counts traffic and enforces
  one transmit lease per station.
- **Station agent**: owns the radio. Translates RSP to the radio's native CAT and back. Owns
  transmit safety (Section 7).
- **Client**: RemoteStick (later also other clients). Only ever speaks RSP.
- **Audio** is carried by RSP as Opus frames in binary messages (Section 6a), for radios
  with a USB sound card. A Mumble server is also supported, on the stick or at the station;
  that path is outside RSP.

## 2. Transport

- WebSocket over TLS through the Cloudflare tunnel:
  - station agents: `wss://relay.example.com/v0/station`
  - clients: `wss://relay.example.com/v0/client`
  - dashboard (browser): `https://relay.example.com/`

  `relay.example.com` stands for the relay's public host name. Each deployment has its own.
- The relay listens only on `127.0.0.1` on the VPS; `cloudflared` forwards to it. No public port.
- **Text frames** carry JSON messages (Section 4). **Binary frames** carry spectrum (Section 6).
- Every JSON message has `"t"` (type). Requests may carry `"id"`; the answer repeats it.
- Keepalive: WebSocket ping every 10 s from both ends. No pong for 30 s = connection dead.

## 3. Accounts, keys and stations

- The relay admin manages **accounts**: `call`, `email`, `key`.
- The **key** is a random 26-character string (base32, about 130 bits), shown once when
  created. The relay stores only a SHA-256 hash of it: the key already carries about 128
  bits of randomness, so there is nothing to brute-force, and a plain hash lets the relay
  look a key up directly. The same key is typed into the station agent and into the stick.
- **One station per account.** The station is named after the account's call (for example
  `W1VE`). A station agent logs in with the key and serves that station; a second agent on the
  same key is refused while the first is connected.
- The station serves **one radio at a time**. An operator with several radios picks the active
  one in the station agent's control panel; the agent then sends a fresh `describe` and `state`
  to every attached client.
- A client logs in with a key and uses **its own account's station**. (Sharing a station with
  another account is a later admin feature.)
- Keys can be revoked by the admin; open sessions on that key are closed at once.

## 4. JSON messages

### 4.1 Login (both roles)

```json
{"t":"hello","role":"client","key":"…","agent":"RemoteStick/2.1","proto":0}
{"t":"welcome","account":"W1VE","session":"c7f3…","proto":0}
{"t":"denied","reason":"bad key"}            // then the relay closes
```

Station agents say which radio is active:

```json
{"t":"hello","role":"station","key":"…","agent":"RS-Station/0.1","proto":0,
 "radio":"Icom IC-7300"}
```

### 4.2 Attaching to the station (client)

```json
{"t":"attach"}                                             // the account's own station
{"t":"attached","station":"W1VE","radio":"Icom IC-7300","users":1}   // then "describe" and "state"
{"t":"offline","station":"W1VE"}                           // agent not connected (sent again when it is)
{"t":"detach"}
```

### 4.3 Describe (station -> client, once after attach)

What this radio can do. The client shows only what is listed.

```json
{"t":"describe",
 "radio":{"maker":"Icom","model":"IC-7300"},
 "slots":["A","B"],                       // the radio's frequency slots (VFO A/B or main/sub)
 "slot_labels":{"A":"Main","B":"Sub"},    // what to call them on screen
 "select_style":"select",                 // "select" (Icom, Kenwood) or "swap" (K4), see 4.5
 "receivers":1,                           // 2 = dual receive (K4, IC-7610)
 "modes":[{"id":"lsb","label":"LSB"},{"id":"usb","label":"USB"},{"id":"cw","label":"CW"},
          {"id":"cw-r","label":"CW-R"},{"id":"am","label":"AM"},{"id":"fm","label":"FM"},
          {"id":"rtty","label":"RTTY"},{"id":"data-u","label":"DATA-U"}],
 "bands":[{"id":"160m","lo":1800000,"hi":2000000}, …],
 "steps_hz":[1,10,100,1000,10000],
 "controls":["rit","split","band","step","cw.text","cw.speed","smeter","power.meter"],
 "cw":{"max_text":30,"speed_min":6,"speed_max":48},
 "spectrum":{"receivers":1,"bins":475,"span_choices_hz":[5000,10000,25000,50000,100000,250000,500000],
             "calibrated":false},             // false: bins are display units (Icom), see section 6
                                          // values are illustrative; each driver reports its own
 "spectrum_note":"Scope needs CI-V USB Baud Rate 115200 …"}
                                          // why the scope cannot stream, although the radio has one
```

`spectrum` is absent when the radio has none (TS-590S/SG). `spectrum_note` is absent when
there is nothing to explain. It is set when the radio has a scope but cannot send it (for
example an Icom below 115200 baud, or the CI-V USB Port set to something other than
*Unlink from [REMOTE]*). Clients show this text instead of the panadapter.

### 4.4 State and changes (station -> client)

A full snapshot after attach and after any resync, then only changed fields:

```json
{"t":"state","full":true,
 "slots":{"A":{"hz":14142290,"mode":"usb","band":"20m"},"B":{"hz":7013000,"mode":"cw","band":"40m"}},
 "online":true,                            // the station's link to the radio is up
 "sel":"A","op":"A",                       // sel: the user's Main/Sub choice; op: the slot controls act on
 "rx":"A","tx":"A","split":false,
 "rit":{"on":false,"hz":0},"step_hz":100,"cw_speed":20,
 "tx_state":"rx","cw_busy":false}

{"t":"state","slots":{"A":{"hz":14142300}}}
{"t":"meter","s":7.5,"db_over_s9":0}           // receive: S-units (0..9), then dB over S9
{"t":"meter","fwd_w":95,"swr":1.2}            // transmit
```

`hz` always excludes RIT/XIT (normalized model rule 3.2.1).

### 4.5 Commands (client -> station)

| Message | Meaning |
|---|---|
| `{"t":"set","slot":"A","hz":14142300}` | Tune a slot |
| `{"t":"set","slot":"A","mode":"cw"}` | Mode |
| `{"t":"set","slot":"A","band":"40m"}` | Band (the radio's band stack where it has one) |
| `{"t":"select","slot":"B"}` | Operate on slot B. The **station** decides how (K4: swap; Icom: Main/Sub or A/B select) and applies the Main/Sub mode rule below. |
| `{"t":"set","rit":{"on":true}}`, `{"t":"set","rit":{"hz":120}}`, `{"t":"rit.clear"}` | Clarifier |
| `{"t":"set","step_hz":10}` | Tuning step (radio's own step where it has one) |
| `{"t":"set","split":true}` | Split |
| `{"t":"cw.send","text":"CQ W1VE"}` | Send CW text (needs a lease, Section 7) |
| `{"t":"cw.abort"}` | Stop CW now |
| `{"t":"set","cw_speed":25}` | Keyer speed |
| `{"t":"spectrum","on":true,"rx":0,"span_hz":25000}` | Start/stop/zoom the scope stream |

Answers: `{"t":"ok","id":…}` or `{"t":"error","id":…,"code":"unsupported|range|busy|radio","msg":"…"}`.
State changes are reported through `state`, never assumed: the station reads back from the
radio (design rule: "verify, don't assume").

**The radio is opened on demand.** The station holds the radio's port only while someone
needs it, so local programs (WSJT-X, loggers) can use it otherwise. Attaching (or
`{"t":"radio.open"}`, the client's retry) makes the station check the port:

```json
{"t":"radio.status","state":"on","msg":""}                                  // opened: describe + full state follow
{"t":"radio.status","state":"busy","msg":"COM5 is in use by another program"} // the stick plays a busy tone
{"t":"radio.status","state":"off","msg":"disconnected at the station"}        // released (tray, or no users left)
{"t":"radio.status","state":"error","msg":"cannot open COM5: ..."}            // radio off or unplugged
```

The station releases a remotely opened radio 5 s after the last client leaves. The station's
tray icon can also connect it for local use (then it is not released automatically) or
release it at any time. Commands while the radio is not open get `error` code `radio`.

**sel and op.** With `select_style` "select" (Icom, Kenwood), `op` follows `sel`: the
controls act on the selected slot. With "swap" (K4), `op` stays `A`; `select` trades the
contents of A and B on the radio and `sel` records which one the user picked.

`{"t":"get"}` asks for `describe` and a full `state` again. When the operator switches radios
in the station panel, the station sends `{"t":"radio","radio":"Icom IC-7610"}` (the relay
updates its dashboard) and a fresh `describe` + full `state` to every client.

**Main/Sub rule** (from the K4 work): selecting the other slot keeps the current mode if both
slots are on the same band, and takes the other slot's mode if they are on different bands.

### 4.6 Many clients

Several clients may attach to one station. All see the same state. Commands are applied in
arrival order (last writer wins). Only one client at a time may hold the transmit lease.

## 5. Station agent and radio drivers

One driver per radio model; each produces the `describe` above.

| Driver | Link | Notes |
|---|---|---|
| Elecraft K4 | TCP 9205 (or 9204 TLS-PSK) | Framed protocol; spectrum from PAN frames |
| Icom IC-7300 (original) | USB CI-V (virtual COM), address 0x94 | Scope via `27 00` |
| Icom IC-7300MK2 | USB CI-V | Scope via `27 00`; address and any differences confirmed on the radio |
| Icom IC-7610 | USB CI-V, address 0x98 | Main/Sub receivers, two scopes |
| Kenwood TS-590S / TS-590SG | USB or RS-232, Kenwood ASCII CAT | No scope; SG adds commands the S lacks |

## 6. Spectrum (binary frames)

```
offset  size  field
0       1     version = 0
1       1     receiver (0/1)
2       2     bin count n (LE)
4       8     left edge, Hz (LE, signed)
12      4     span, Hz (LE)
16      2     reference level, 0.1 dBm (LE, signed)  bin 0 = this level
18      1     dB per bin step x10 (for example 10 = 1 dB per count)
19      1     flags (bit 0 = calibrated in dBm)
20      n     bins, one byte each

Bin value i means `ref + i * step` (0.1 dB units). The K4 is calibrated (bin 0 = -162 dBm,
1 dB/step). Icom display units 0..200 (7610) / 0..160 (7300) are scaled to 0..255 and laid
over -140 dBm at 0.4 dB/step with flags bit 0 clear, so clients draw a sensible picture.
```

Only sent while a client asks for it (`spectrum on`). The station thins the rate to at most
15 frames/s per client.

## 6a. Station audio (binary frames)

Radios with a USB sound card (Icom, Kenwood) can send their audio through the station, with
no Mumble server. `describe` then has
`"audio":{"codec":"opus","rate":16000,"channels":1,"frame_ms":20,"tx":true}` and `"audio"`
in `controls`.

```
offset  size  field
0       1     type = 0x10 (audio; spectrum frames start with 0)
1       1     stream: 0 = receive (station -> client), 1 = transmit (client -> station)
2       2     sequence (LE), +1 per frame
4       n     one Opus packet, 20 ms, 16 kHz mono
```

Station -> client frames carry the relay's 4-byte client id in front like spectrum frames.
Client -> station frames are sent bare; the relay puts the sending client's id in front.

- `{"t":"audio","on":true}`: send me receive audio (off by default).
- `{"t":"ptt","on":true}`: key the radio for voice. Needs the transmit lease (Section 7).
  The station keys by CAT (Icom `1C 00 01`, Kenwood `TX1;`), plays the client's transmit
  frames into the radio, and unkeys on `{"t":"ptt","on":false}`, when frames stop for
  600 ms (or none arrive within 1.5 s), when the lease ends, or after 3 minutes, telling the
  client `{"t":"ptt.ended","reason":"..."}`.
- While the station holds the radio it sets the radio's voice input to USB (Icom DATA OFF
  MOD `1A 05 0091` on the IC-7610, `1A 05 0066` on the IC-7300; Kenwood menu 63 (S) or 69
  (SG), the data-transmit audio source) and puts the old setting back when it releases it.

## 7. Transmit safety (station-enforced)

- Keying actions (`cw.send`) require a lease: `{"t":"tx.lease"}` ->
  `{"t":"tx.granted","ms":15000,"renew_ms":5000}`. The client renews (sends `tx.lease` again)
  every `renew_ms` while sending and sends `{"t":"tx.release"}` when done. One lease per station:
  the relay answers a second client with `error` code `busy`; the station may answer `tx.denied`.
- The station ends a lease with `{"t":"tx.ended","reason":"lease expired"}` (to the holder).
- The station forces receive (and aborts CW) when: the lease expires, the holder disconnects,
  the relay connection drops, or the holder misses 2 renewals.
- Voice transmit has two paths. With station audio it is `{"t":"ptt"}` plus Opus binary
  frames inside RSP (Section 6a), and it needs the lease like CW. With Mumble the radio is
  keyed over the Mumble server and RSP is not involved.

## 8. Relay dashboard

`https://relay.example.com/` - admin login. Shows connected stations and clients,
traffic per session, lease holders, recent errors; manages accounts and keys.
