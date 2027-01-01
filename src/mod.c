// SPDX-License-Identifier: MIT
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "openrac/openrac_mod.h"
#include "openrac/games/rac2.h"
#include "openrac/games/rac3.h"

OPENRAC_MOD_DEFINE("early-bolt-multiplier", "0.2.0")

static const openrac_api *api;
static openrac_mod *self;
static openrac_rac2_Moby_CountKill original_count_kill;
static uint32_t extras_address;
static int enabled, debug;
static int warned, first_call;

// g_miscExtras, verified against rac2-decomp symbol_addrs/{usa,usa-v2,eu}.
// The count-kill routine reads this byte at g_player_stats + 0x0A.
// Never set it globally: it also controls unrelated Challenge Mode features.
static uint32_t extras_for_disc(const char *disc) {
    if (strcmp(disc, "ntsc") == 0) return 0x001A7A0Au;
    if (strcmp(disc, "ntsc2") == 0) return 0x001A7A12u;
    if (strcmp(disc, "pal") == 0) return 0x001A7A92u;
    return 0;
}

static void count_kill(uint32_t moby, int32_t type) {
    if (!enabled) { original_count_kill(moby, type); return; }
    const uint32_t address = api->relocate_data(extras_address);
    if (!address) {
        if (!warned) { api->log(self, OPENRAC_LOG_WARN, "Could not relocate g_miscExtras; leaving vanilla behaviour unchanged."); warned = 1; }
        original_count_kill(moby, type);
        return;
    }
    uint8_t *const extras = api->memory + address;
    const uint8_t saved = *extras;
    if (saved != 0) { original_count_kill(moby, type); return; }

    // g_player_stats +0x32 = multiplier; +0x33 = progress to next tier.
    // Read only for optional diagnostics; never force either value.
    uint32_t mult_address = 0, progress_address = 0;
    unsigned before = 0, progress_before = 0;
    if (debug) {
        mult_address = api->relocate_data(extras_address + 0x28u);
        progress_address = api->relocate_data(extras_address + 0x29u);
        if (mult_address) before = api->memory[mult_address];
        if (progress_address) progress_before = api->memory[progress_address];
    }
    *extras = 1;
    original_count_kill(moby, type);
    *extras = saved;

    if (debug && mult_address && progress_address) {
        unsigned after = api->memory[mult_address], progress_after = api->memory[progress_address];
        if (!first_call || after != before || progress_after != progress_before) {
            char message[192];
            snprintf(message, sizeof(message), "Native count-kill: type=%d multiplier=%u->%u progress=%u->%u extras restored=%u", (int)type, before, after, progress_before, progress_after, (unsigned)*extras);
            api->log(self, OPENRAC_LOG_INFO, message);
            first_call = 1;
        }
    }
}

/* ---- Ratchet & Clank 3 (Up Your Arsenal) ----
 * Same idea as RAC2, but the native kill counter (challenge_mult_kill) is not a hook point, and the
 * reset on damage or death is also gated on Challenge Mode. So: call the native counter after each
 * enemy death with the mode byte set for that call only, and do the two resets here. The mode byte
 * is never set around the whole death routine: there it also rescales weapon XP and shows (and
 * records as seen) the Challenge Mode introduction.
 * Globals are at the same address on PAL and NTSC-U; verified against rac3-decomp. */
#define RAC3_PLAYER_BOLTS 0x00142660u
#define RAC3_MODE 0x32u       /* challenge_mode */
#define RAC3_MULTIPLIER 0x5Au /* multiplier less one, 0 to 19 */
#define RAC3_PROGRESS 0x5Bu   /* kills toward the next step */
#define RAC3_HERO 0x001A4BE0u
#define RAC3_GAME_MODE 0x001D6694u /* game_mode_current, a level global */

static openrac_rac3_Moby_RecordDeath original_record_death;
static openrac_rac3_Moby_PostHit original_post_hit;
static openrac_rac3_Hero_DeathDone original_death_done;
static void (*challenge_mult_kill)(void);

static uint32_t read_u32(uint32_t address) {
    uint32_t value;
    memcpy(&value, api->memory + address, sizeof(value));
    return value;
}

static uint16_t read_u16(uint32_t address) {
    uint16_t value;
    memcpy(&value, api->memory + address, sizeof(value));
    return value;
}

/* player_bolts when the mod should act: null in real Challenge Mode, where the game does it all. */
static uint8_t *rac3_first_playthrough(void) {
    const uint32_t address = api->relocate_data(RAC3_PLAYER_BOLTS);
    if (!address) {
        if (!warned) { api->log(self, OPENRAC_LOG_WARN, "Could not relocate player_bolts; leaving vanilla behaviour unchanged."); warned = 1; }
        return NULL;
    }
    uint8_t *const bolts = api->memory + address;
    return bolts[RAC3_MODE] == 0 ? bolts : NULL;
}

static void rac3_reset(uint8_t *bolts, const char *why) {
    if (debug && (bolts[RAC3_MULTIPLIER] || bolts[RAC3_PROGRESS])) {
        char message[96];
        snprintf(message, sizeof(message), "Multiplier x%u reset: %s", bolts[RAC3_MULTIPLIER] + 1u, why);
        api->log(self, OPENRAC_LOG_INFO, message);
    }
    bolts[RAC3_MULTIPLIER] = 0;
    bolts[RAC3_PROGRESS] = 0;
}

/* The tests moby_killed makes before it counts a kill: a placed moby, not already dead (+0xB1 bit
 * 0x80), whose class is an enemy's (kind 5). Crates come through here too and do not count. */
static int rac3_counts_as_kill(uint32_t moby) {
    if (!moby || (int16_t)read_u16(moby + 0xB2u) < 0 || (api->memory[moby + 0xB1u] & 0x80u)) return 0;
    const uint32_t moby_class = read_u32(moby + 0x24u);
    return moby_class && api->memory[moby_class + 0x46u] == 5;
}

static void rac3_record_death(uint32_t moby, int32_t hit, int32_t killer) {
    const int counts = rac3_counts_as_kill(moby);
    original_record_death(moby, hit, killer); /* pays at the multiplier before this kill, as the game does */
    uint8_t *const bolts = counts ? rac3_first_playthrough() : NULL;
    if (!bolts) return;

    const unsigned before = bolts[RAC3_MULTIPLIER], progress_before = bolts[RAC3_PROGRESS];
    bolts[RAC3_MODE] = 1;
    challenge_mult_kill();
    bolts[RAC3_MODE] = 0;
    if (debug) {
        char message[128];
        snprintf(message, sizeof(message), "Kill counted: multiplier x%u->x%u progress=%u->%u", before + 1u, bolts[RAC3_MULTIPLIER] + 1u, progress_before, (unsigned)bolts[RAC3_PROGRESS]);
        api->log(self, OPENRAC_LOG_INFO, message);
    }
}

/* Whether the hero's hit check would take this hit: its tests up to the Challenge Mode reset, which
 * comes before the Shield Charger absorbs anything. */
static int rac3_hit_lands(uint32_t victim, uint32_t record) {
    const uint32_t hero = api->relocate_data(RAC3_HERO);
    const uint32_t game_mode = api->relocate_level_data(1, RAC3_GAME_MODE);
    if (!hero || !victim || !record || read_u32(hero + 0x25C0u) != victim) return 0;
    const uint32_t state = read_u32(hero + 0x25C4u), state_type = read_u32(hero + 0x25CCu);
    if (state_type == 20 || state_type == 7 || state == 0x74 || state == 0x31) return 0;
    if (read_u16(hero + 0x1DCu) != 0) return 0;       /* invulnerable frames */
    if (game_mode && read_u32(game_mode) != 0) return 0;
    if (read_u32(hero + 0x234u) != 0) return 0;       /* Giant Clank */
    if (api->memory[hero + 0x25E4u] == 5) return 0;   /* body kind the game exempts */
    if (!(read_u32(record + 0x14u) & 9u)) return 0;   /* flags: hurts the hero */
    return (read_u32(record + 0x1Cu) & 0x7FFFFFFFu) != 0; /* damage, an f32, is not zero */
}

static void rac3_post_hit(uint32_t victim, uint32_t record) {
    const int lands = rac3_hit_lands(victim, record);
    original_post_hit(victim, record);
    uint8_t *const bolts = lands ? rac3_first_playthrough() : NULL;
    if (bolts) rac3_reset(bolts, "hit");
}

static void rac3_death_done(void) {
    original_death_done();
    uint8_t *const bolts = rac3_first_playthrough();
    if (bolts) rac3_reset(bolts, "death");
}

static int load_rac3(openrac_mod *mod) {
    const int pal = strcmp(api->version, "pal") == 0;
    if ((!pal && strcmp(api->version, "ntsc") != 0) || !api->memory || !api->relocate_data || !api->relocate_level_data || !api->function) {
        api->fail(mod, "Unsupported RAC3 disc or missing game-memory API."); return 1;
    }
    if (!enabled) { api->log(mod, OPENRAC_LOG_INFO, "Disabled in settings; vanilla behaviour unchanged."); return 0; }
    challenge_mult_kill = (void (*)(void))api->function(pal ? "func_L01_00444200" : "func_L01_004410E8");
    if (!challenge_mult_kill) { api->fail(mod, "RAC3's native kill counter was not found in this OpenRAC build."); return 1; }
    if (api->hook(mod, "rac3.moby.record_death", "void(u32,i32,i32)", (void *)rac3_record_death, (void **)&original_record_death) != OPENRAC_HOOK_OK ||
        api->hook(mod, "rac3.combat.post_hit", "void(u32,u32)", (void *)rac3_post_hit, (void **)&original_post_hit) != OPENRAC_HOOK_OK ||
        api->hook(mod, "rac3.player.death_done", "void()", (void *)rac3_death_done, (void **)&original_death_done) != OPENRAC_HOOK_OK) {
        api->fail(mod, "RAC3 hooks unavailable; use OpenRAC with SDK interface 1.42 or newer."); return 1;
    }
    api->log(mod, OPENRAC_LOG_INFO, "Early Bolt Multiplier active for RAC3.");
    return 0;
}

OPENRAC_MOD_EXPORT int openrac_mod_load(const openrac_api *host, openrac_mod *mod) {
    if (!host->game || !host->version || (strcmp(host->game, "rac2") != 0 && strcmp(host->game, "rac3") != 0)) {
        host->fail(mod, "Early Bolt Multiplier is for RAC2 and RAC3 only."); return 1;
    }
    api = host; self = mod;
    enabled = api->setting_bool(mod, "from_start");
    debug = api->setting_bool(mod, "diagnostics");
    warned = first_call = 0;
    if (strcmp(host->game, "rac3") == 0) return load_rac3(mod);

    extras_address = extras_for_disc(host->version);
    if (!extras_address || !host->memory || !host->relocate_data) {
        host->fail(mod, "Unsupported RAC2 disc or missing game-memory API."); return 1;
    }
    if (!enabled) { api->log(mod, OPENRAC_LOG_INFO, "Disabled in settings; vanilla behaviour unchanged."); return 0; }
    if (api->hook(mod, "rac2.combat.count_kill", "void(u32,i32)", (void *)count_kill, (void **)&original_count_kill) != OPENRAC_HOOK_OK) {
        api->fail(mod, "Native count-kill hook unavailable; use OpenRAC Development with SDK interface 1.42 or newer."); return 1;
    }
    api->log(mod, OPENRAC_LOG_INFO, "Early Bolt Multiplier active: native count-kill hook installed.");
    return 0;
}
