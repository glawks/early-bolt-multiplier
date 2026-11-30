// SPDX-License-Identifier: MIT
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "openrac/openrac_mod.h"
#include "openrac/games/rac2.h"

OPENRAC_MOD_DEFINE("early-bolt-multiplier", "0.1.0")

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

OPENRAC_MOD_EXPORT int openrac_mod_load(const openrac_api *host, openrac_mod *mod) {
    if (!host->game || strcmp(host->game, "rac2") != 0 || !host->version) {
        host->fail(mod, "Early Bolt Multiplier is for RAC2 only."); return 1;
    }
    extras_address = extras_for_disc(host->version);
    if (!extras_address || !host->memory || !host->relocate_data) {
        host->fail(mod, "Unsupported RAC2 disc or missing game-memory API."); return 1;
    }
    api = host; self = mod;
    enabled = api->setting_bool(mod, "from_start");
    debug = api->setting_bool(mod, "diagnostics");
    warned = first_call = 0;
    if (!enabled) { api->log(mod, OPENRAC_LOG_INFO, "Disabled in settings; vanilla behaviour unchanged."); return 0; }
    if (api->hook(mod, "rac2.combat.count_kill", "void(u32,i32)", (void *)count_kill, (void **)&original_count_kill) != OPENRAC_HOOK_OK) {
        api->fail(mod, "Native count-kill hook unavailable; use OpenRAC Development with SDK interface 1.42 or newer."); return 1;
    }
    api->log(mod, OPENRAC_LOG_INFO, "Early Bolt Multiplier active: native count-kill hook installed.");
    return 0;
}
