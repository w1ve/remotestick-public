# RemoteStick FT8 Sidecar (FSC) v0 - draft

Status: **v0, draft**. Date: December 13, 2026.
License: **MIT** (see `LICENSE` in this folder). Copyright (c) 2026 Gerry Hull, W1VE.

The FT8 sidecar is a local modem process. It turns text into FT8/FT4 audio and
audio into text. It does not touch a radio, does not key a transmitter, and
keeps no QSO state. The station agent owns all of that.

The sidecar is a separate program because it uses **mfsk-core**, which is
GPL-3.0-only. The station agent stays closed. The sidecar source is private; this
document is the public protocol specification.

```
station agent (closed)  ──TCP 127.0.0.1:8792──►  rs-ft8 sidecar (GPL)
        │                                             │
        └── radio, PTT, audio, lease, ADIF            └── mfsk-core
```

## 1. Transport

- TCP on `127.0.0.1:8792` by default. The sidecar listens on loopback only.
- One request per line, one response per line, UTF-8 JSON, `\n` terminated.
- Requests may be pipelined. Responses come in the same order.
- No TLS and no login: the loopback interface is the boundary. Do not expose
  the port.

## 2. Audio

- Sample rate: 12,000 Hz, mono, signed 16-bit little-endian, base64 in JSON.
- FT8 slot: 180,000 samples (15 s).
- FT4 slot: 90,000 samples (7.5 s).
- A decode request carries one whole slot. A shorter buffer is zero-padded at
  the end; a longer one is cut to the slot length.

## 3. Commands

Every request has `id` (any JSON value, echoed back) and `cmd`.

### 3.1 hello

```json
{"id":0,"cmd":"hello"}
{"id":0,"ok":true,"name":"rs-ft8","version":"0.1.0","protocol":1,
 "sample_rate":12000,"modes":["ft8","ft4"]}
```

### 3.2 encode

```json
{"id":1,"cmd":"encode","mode":"ft8","text":"CQ ZF2VE FK09","audio_hz":1500}
{"id":1,"ok":true,"mode":"ft8","text":"CQ ZF2VE FK09","sample_rate":12000,
 "slot_samples":180000,"tx_start":6000,"pcm":"<base64>"}
```

- `mode`: `ft8` or `ft4`.
- `text`: the message as WSJT-X shows it. The sidecar returns an error when the
  mode cannot send it.
- `audio_hz`: the audio frequency of the first tone, 200 to 2900 Hz.
- `amp`: optional, 0 to 32767, default 20000.
- `pcm` is the **whole slot**, with the frame placed at `tx_start` and silence
  before and after. The station plays it from the slot boundary.
- `tx_start` is 6000 for FT8 and 3600 for FT4.

### 3.3 decode

```json
{"id":2,"cmd":"decode","mode":"ft8","pcm":"<base64>"}
{"id":2,"ok":true,"mode":"ft8","messages":[
  {"text":"CQ W1ABC FN42","snr":-12.0,"dt":0.2,"hz":1240.0}
]}
```

- `snr` is dB over a 2500 Hz reference, WSJT-X convention.
- `dt` is seconds from the nominal slot start.
- `hz` is the audio frequency of the signal.
- `messages` is empty when nothing decoded. This is not an error.
- Optional `depth`: `fast`, `normal` (default), `deep`.
- Optional `max_messages`: default 40.

### 3.4 status

```json
{"id":3,"cmd":"status"}
{"id":3,"ok":true,"version":"0.1.0","uptime_s":120,"decodes":8,"encodes":3,"last_error":""}
```

### 3.5 shutdown

Only when the sidecar was started with `--allow-shutdown` (tests).

```json
{"id":4,"cmd":"shutdown"}
{"id":4,"ok":true}
```

## 4. Errors

```json
{"id":5,"ok":false,"error":"mode must be ft8 or ft4"}
```

- `id` is echoed when the request could be parsed.
- Bad JSON gets `{"ok":false,"error":"bad json"}` with no `id`.
- An encode error names the reason: `encode failed: text does not fit FT8`.
- A decode error is only a real failure (bad base64, wrong mode). Silence is
  an empty list.

## 5. Timing and state

- The sidecar has no clock and no slot timer. The station cuts the slot on the
  UTC boundary and sends it after the slot ends.
- The sidecar keeps one decoder per mode for the life of the process, so a
  callsign heard in one slot can resolve a hash in the next.
- Decode is CPU heavy. The sidecar handles one request at a time per
  connection. The station uses one connection.

## 6. Licence

This document is MIT. The sidecar implementation is **GPL-3.0-only** because it
links mfsk-core (GPL-3.0-only). Its source is not part of the public repository.
