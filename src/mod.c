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

static openrac_rac3_Moby_RecordDeath original_record_death;
static openrac_rac3_Hero_TakeDamage original_take_damage;
static openrac_rac3_Hero_DeathDone original_death_done;
static void (*challenge_mult_kill)(void);
static float (*shield_charger_points_get)(void);
static float shield_points;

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

/* The game resets where the hero's hit check accepts a queued hit, which is not a hook point, and hits
 * are queued by two functions of which only one is (rac3.combat.post_hit). Every hit that hurts him
 * ends in hero_damage, so reset there. Two things come through that the hit check does not reset for:
 * body kind 5, and the hazard floor (material 0x11), which hurts him with no hit pending (+0xA8). */
static int rac3_damage_resets(int32_t amount) {
    const uint32_t hero = api->relocate_data(RAC3_HERO);
    if (amount == 0 || !hero || api->memory[hero + 0x25E4u] == 5) return 0;
    const uint32_t moby = read_u32(hero + 0x25C0u);
    const int hit_pending = moby && api->memory[moby + 0xA8u] != 0xFF;
    return hit_pending || read_u16(hero + 0x1470u) != 0x11;
}

static void rac3_take_damage(int32_t amount) {
    const int resets = rac3_damage_resets(amount);
    original_take_damage(amount);
    uint8_t *const bolts = resets ? rac3_first_playthrough() : NULL;
    if (bolts) rac3_reset(bolts, "hit");
}

/* A hit the Shield Charger absorbs whole never reaches hero_damage but resets in Challenge Mode too.
 * Only a hit takes points off and leaves some; the shield ending sets them to 0. */
static void rac3_frame(void *user) {
    (void)user;
    const float points = api->loaded_level() > 0 ? shield_charger_points_get() : 0.0f;
    if (points > 0.0f && points < shield_points) {
        uint8_t *const bolts = rac3_first_playthrough();
        if (bolts) rac3_reset(bolts, "hit on the Shield Charger");
    }
    shield_points = points;
}

static void rac3_death_done(void) {
    original_death_done();
    uint8_t *const bolts = rac3_first_playthrough();
    if (bolts) rac3_reset(bolts, "death");
}

static int load_rac3(openrac_mod *mod) {
    const int pal = strcmp(api->version, "pal") == 0;
    if ((!pal && strcmp(api->version, "ntsc") != 0) || !api->memory || !api->relocate_data || !api->function || !api->on_frame || !api->loaded_level) {
        api->fail(mod, "Unsupported RAC3 disc or missing game-memory API."); return 1;
    }
    if (!enabled) { api->log(mod, OPENRAC_LOG_INFO, "Disabled in settings; vanilla behaviour unchanged."); return 0; }
    challenge_mult_kill = (void (*)(void))api->function(pal ? "func_L01_00444200" : "func_L01_004410E8");
    if (!challenge_mult_kill) { api->fail(mod, "RAC3's native kill counter was not found in this OpenRAC build."); return 1; }
    if (api->hook(mod, "rac3.moby.record_death", "void(u32,i32,i32)", (void *)rac3_record_death, (void **)&original_record_death) != OPENRAC_HOOK_OK ||
        api->hook(mod, "rac3.player.take_damage", "void(i32)", (void *)rac3_take_damage, (void **)&original_take_damage) != OPENRAC_HOOK_OK ||
        api->hook(mod, "rac3.player.death_done", "void()", (void *)rac3_death_done, (void **)&original_death_done) != OPENRAC_HOOK_OK) {
        api->fail(mod, "RAC3 hooks unavailable; use OpenRAC with SDK interface 1.42 or newer."); return 1;
    }
    shield_points = 0.0f;
    shield_charger_points_get = (float (*)(void))api->function(pal ? "func_L01_004C93D8" : "func_L01_004C5828");
    if (!shield_charger_points_get || api->on_frame(mod, rac3_frame, NULL) != 0)
        api->log(mod, OPENRAC_LOG_WARN, "Hits fully absorbed by the Shield Charger will not reset the multiplier.");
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
