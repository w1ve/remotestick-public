# Licensing

RemoteStick has three licence groups. Each folder has one licence.

| Folder | License | Why |
|---|---|---|
| `firmware/` | **MIT** (open) | People must be able to fork it, test it and add radios. |
| `protocol/` | **MIT** (open) | Anyone may read it, copy it and implement it. |
| `ft8-sidecar/` | **GPL-3.0-only** (source private) | Separate FT8/FT4 modem program; it links mfsk-core (GPL-3.0-only). |
| `relay/` | **Proprietary** (closed) | The hosted service. |
| `getwebkey/` | **Proprietary** (closed) | The key authorization web service for the free relay. |
| `station/` | **Proprietary** (closed) | The agent, tray, panel and installer. |
| Everything else | **Proprietary** (closed) | The default, see `LICENSE`. |

## The MIT part

`firmware/LICENSE` and `protocol/LICENSE` hold the full MIT text. Copyright (c) 2026 Gerry
Hull, W1VE. This part is free to use, change and publish, including in other products.

Two folders inside `firmware/` are third-party code under their own license, and their
notices stay in place:

- `components/micro-opus/`: Opus (BSD-3, Xiph.Org), vendored from esphome-libs/micro-opus.
- `components/mumble/`: the Mumble voice client; files with a copyright header keep it.

MIT is compatible with both. Do not strip their headers.

## The GPL part

`ft8-sidecar/` is a separate program, **GPL-3.0-only**. It is the FT8/FT4 modem
(`rs-ft8`). It links **mfsk-core**, which is GPL-3.0-only. Its source is kept in the private
repository and is not part of the public repository. When an `rs-ft8` binary is distributed,
provide the corresponding source as GPL-3.0 requires.

The station agent does **not** link mfsk-core or the sidecar. The two programs talk over a
local TCP socket (`127.0.0.1`) with the JSON API in `protocol/FT8-SIDECAR-v0.md`, which is
MIT. Keep them as two programs. Do not copy sidecar code into `firmware/`, `protocol/` or
`station/`.

GPL-3.0 does not put the station under GPL as long as the programs stay separate. Have a
lawyer review the boundary before a public release.

## The closed part

The root `LICENSE` covers `relay/`, `station/` and everything not listed as MIT or GPL. All rights
are reserved. No license is granted. Do not publish, copy or share it.

## Three rules to keep the split clean

1. **Do not copy closed code into the open folders.** A helper moved from `station/agent`
   into `firmware/` would become MIT the moment it is published. Write it again instead.
2. **Do not paste third-party code that is not permissive.** The dependencies are fine
   (Opus BSD, cpal and axum MIT, LVGL MIT). **Hamlib is LGPL**: use its behavior as a
   reference, never paste its source into the MIT part.
3. **Do not copy the GPL sidecar into the MIT or closed folders.** `ft8-sidecar/` is a
   separate program. Its only link to the station is the local socket and the MIT API
   document. A file moved from the sidecar into `station/` or `firmware/` breaks the
   licence boundary.

## Where the code lives

- **Private repository**: the whole project, closed part included. This is where you work.
- **Public repository**: `firmware/`, `protocol/` and the stick user guide (`docs/` and
  `product.png`). `tools/publish.sh` builds it from an allow-list and checks it for private
  text. The public repository never holds closed code, in any commit.

Do not add the public repository as a remote of this one. Publish with the script only:

```
bash tools/publish.sh                                   # build and check, push nothing
bash tools/publish.sh --push git@github.com:<you>/<repo>.git
```

## Secrets

`.secrets/` holds live keys, passwords and notes on the real stations. It is in
`.gitignore` and is never committed or published. See `.secrets/README.md`.
