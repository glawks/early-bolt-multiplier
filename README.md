# Early Bolt Multiplier

Unlock the native Challenge Mode bolt multiplier from the start of Ratchet & Clank 2: Going Commando in OpenRAC.

## Features

- Original in-game multiplier and HUD, up to x20.
- Native progression and damage resets; drowning retains the multiplier, as observed on NTSC-U.
- No custom HUD, extra bolt injection or direct save editing.
- Normal Challenge Mode behaviour is preserved.
- Optional launcher setting to disable early activation, and diagnostic logging (off by default).

## Installation

Requires OpenRAC native mod API 1.42 or newer. Install using the repository URL in the Mods tab or download the combined release ZIP from [Releases](https://github.com/glawks/rac2-early-bolt-multiplier/releases). Restart after changing settings.

## Compatibility

NTSC-U v1.01 has been tested in-game: the native multiplier reached x14, reset and rebuilt, and the extras flag was restored after each kill. Drowning retained the multiplier. PAL and NTSC-U v2.00 have source-verified addresses and isolated wrapper tests but still need in-game testing. Other platforms need runtime testing.

## Implementation

The `rac2.combat.count_kill` hook temporarily sets `g_miscExtras` from 0 to 1 around the original kill/event counter, then immediately restores it. Existing nonzero values pass through unchanged. The game's own multiplier, reward and HUD logic are used.

Disc-specific addresses: NTSC-U v1.01 0x1A7A0A; NTSC-U v2.00 0x1A7A12; PAL 0x1A7A92. Addresses are relocated for each call.

## Build

```sh
python tools/fetch_sdk.py
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
python .sdk/openrac-mod-sdk-1.42.1/tools/package_mod.py build/package/early_bolt_multiplier -o dist
```

Use the x64 Visual Studio developer terminal on Windows, or pass an unpacked SDK path with `-DOPENRAC_SDK=...`. SDK 1.42.1 is pinned by SHA-256 in sdk.lock.

GitHub Actions builds release archives, generates SHA256SUMS and attests the exact ZIPs from the matching release tag. No manual binary upload is needed.

## Source references

- [OpenRAC SDK 1.42.1 hook bindings](https://github.com/OpenRAC/OpenRAC/blob/sdk-v1.42.1/sdk/bindings/rac2.json)
- [Native kill counter](https://github.com/OpenRAC/rac2-decomp/blob/master/src/game/002A0430-g8.c)
- [Native bolt rewards](https://github.com/OpenRAC/rac2-decomp/blob/master/src/game/002A0430.c)
- [Native HUD](https://github.com/OpenRAC/rac2-decomp/blob/master/src/game/0034CEA0-g8.c)
- [Disc symbol addresses](https://github.com/OpenRAC/rac2-decomp/tree/master/symbol_addrs)

MIT license.
