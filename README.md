# Early Bolt Multiplier

Unlock the native Challenge Mode bolt multiplier from the start of Ratchet & Clank 2: Going Commando and Ratchet & Clank 3: Up Your Arsenal in OpenRAC.

## Features

- Original in-game multiplier and HUD, up to x20.
- Native progression, and the same resets as Challenge Mode. In RAC2, drowning retains the multiplier, as observed on NTSC-U; in RAC3, any death resets it.
- No custom HUD, extra bolt injection or direct save editing.
- Normal Challenge Mode behaviour is preserved.
- Optional launcher setting to disable early activation, and diagnostic logging (off by default).

## Installation

Requires OpenRAC native mod API 1.42 or newer. Install using the repository URL in the Mods tab or download the combined release ZIP from [Releases](https://github.com/glawks/early-bolt-multiplier/releases). Restart after changing settings.

## Compatibility

**RAC2:** NTSC-U v1.01 has been tested in-game: the native multiplier reached x14, reset and rebuilt, and the extras flag was restored after each kill. Drowning retained the multiplier. PAL and NTSC-U v2.00 have source-verified addresses and isolated wrapper tests but still need in-game testing. Other platforms need runtime testing.

**RAC3:** NTSC-U has been tested in-game on Windows, on two levels: the multiplier built up to x8, carried over to the next level, and reset on hits and on death. PAL has source-verified addresses and isolated tests but still needs in-game testing, as do other platforms and hits the Shield Charger absorbs.

## Implementation

### RAC2

The `rac2.combat.count_kill` hook temporarily sets `g_miscExtras` from 0 to 1 around the original kill/event counter, then immediately restores it. Existing nonzero values pass through unchanged. The game's own multiplier, reward and HUD logic are used.

Disc-specific addresses: NTSC-U v1.01 0x1A7A0A; NTSC-U v2.00 0x1A7A12; PAL 0x1A7A92. Addresses are relocated for each call.

### RAC3

RAC3's kill counter (`challenge_mult_kill`) is not a hook point, so the mod calls it itself after `rac3.moby.record_death`, for the enemies the game would count, with `challenge_mode` set to 1 for that call only. The game also resets the multiplier only in Challenge Mode, so `rac3.player.take_damage` resets it when a hit hurts the hero, a per-frame check of the Shield Charger's points resets it when the shield absorbs the whole hit, and `rac3.player.death_done` when he dies. Weapon XP scaling, enemies, the vendor and the Challenge Mode introduction stay as in a first playthrough. In real Challenge Mode the mod does nothing.

`challenge_mode` is at 0x142692, the multiplier at 0x1426BA and its progress at 0x1426BB, on PAL and NTSC-U alike.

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
- [RAC3 kill counter and enemy deaths](https://github.com/OpenRAC/rac3-decomp/blob/HEAD/src/levels/shared/weapons/ammo_crate_gun_allowed.c)
- [Disc symbol addresses](https://github.com/OpenRAC/rac2-decomp/tree/master/symbol_addrs)

MIT license.
