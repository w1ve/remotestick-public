# Licensing

RemoteStick is split into two parts. Each part has one license.

| Folder | License | Why |
|---|---|---|
| `firmware/` | **MIT** (open) | People must be able to fork it, test it and add radios. |
| `protocol/` | **MIT** (open) | Anyone may read it, copy it and implement it. |
| `relay/` | **Proprietary** (closed) | The hosted service. |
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

## The closed part

The root `LICENSE` covers `relay/`, `station/` and everything not listed as MIT. All rights
are reserved. No license is granted. Do not publish, copy or share it.

## Two rules to keep the split clean

1. **Do not copy closed code into the open folders.** A helper moved from `station/agent`
   into `firmware/` would become MIT the moment it is published. Write it again instead.
2. **Do not paste third-party code that is not permissive.** The dependencies are fine
   (Opus BSD, cpal and axum MIT, LVGL MIT). **Hamlib is LGPL**: use its behavior as a
   reference, never paste its source into the MIT part.

## Where the code lives

- **Private repository**: the whole project, closed part included. This is where you work.
- **Public repository**: only `firmware/` and `protocol/`. `tools/publish.sh` builds it from
  an allow-list and checks it for private text. The public repository never holds closed
  code, in any commit.

Do not add the public repository as a remote of this one. Publish with the script only:

```
bash tools/publish.sh                                   # build and check, push nothing
bash tools/publish.sh --push git@github.com:<you>/<repo>.git
```

## Secrets

`.secrets/` holds live keys, passwords and notes on the real stations. It is in
`.gitignore` and is never committed or published. See `.secrets/README.md`.
