/* Scenario saveplay for issue #663 (killspeed-663).
 *
 * Loads the staged savefile through the production loader and replays
 * the tracking: the borg observes the wild dog with real
 * production borg_update() passes - the arrival pass creates the kill
 * record (borg_update_kill_new), a later pass refreshes it
 * (borg_update_kill_old).  The tracked speed (kill->speed) is the
 * energy input for the danger math and the kill->speed > BI_SPEED
 * retreat and chooser gates; the engine grants a hasted monster +10
 * and takes 2 x effect level from a slowed one before giving energy.
 * The corrected tracker records the observed net speed; the original
 * tracked the base mspeed in every timed case.
 */
#include "unit-test.h"
#include "test-utils.h"
#include "cave.h"
#include "game-world.h"
#include "init.h"
#include "message.h"
#include "mon-make.h"
#include "mon-timed.h"
#include "mon-util.h"
#include "monster.h"
#include "object.h"
#include "obj-gear.h"
#include "obj-knowledge.h"
#include "obj-make.h"
#include "obj-pile.h"
#include "obj-util.h"
#include "player.h"
#include "player-birth.h"
#include "player-calcs.h"
#include "player-util.h"
#include "ui-input.h"
#include "ui-term.h"
#include "ui-prefs.h"
#include "savefile.h"
#include "borg/borg-cave.h"
#include "borg/borg-cave-util.h"
#include "borg/borg-cave-view.h"
#include "borg/borg-danger.h"
#include "borg/borg-flow-stairs.h"
#include "borg/borg-flow-kill.h"
#include "borg/borg-init.h"
#include "borg/borg-inventory.h"
#include "borg/borg-io.h"
#include "borg/borg-item.h"
#include "borg/borg-think.h"
#include "borg/borg-trait.h"
#include "borg/borg-update.h"
#include "borg/borg.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static term screen;
#define EYE_X 23
#define EYE_Y 12

static char savepath[1024];
static const char *mode;

/* The engine's net speed: +10 hasted, -2 x Slow effect level slowed. */
static int expected_net_speed(struct monster *mon)
{
    int net = mon->mspeed;
    if (mon->m_timed[MON_TMD_FAST]) net += 10;
    if (mon->m_timed[MON_TMD_SLOW])
        net -= 2 * monster_effect_level(mon, MON_TMD_SLOW);
    return (net > 0) ? net : 0;
}

int setup_tests(void **state)
{
    const char *profile  = getenv("SCENARIO_PROFILE");
    const char *savename = getenv("SCENARIO_SAVE");
    setvbuf(stdout, NULL, _IONBF, 0);
    mode = getenv("SCENARIO_MODE");
    if (!profile || !savename || !mode) return 1;
    set_file_paths();
    string_free(ANGBAND_DIR_USER); ANGBAND_DIR_USER = string_make(profile);
    string_free(ANGBAND_DIR_SAVE); ANGBAND_DIR_SAVE = string_make(format("%s/save", profile));
    string_free(ANGBAND_DIR_PANIC); ANGBAND_DIR_PANIC = string_make(format("%s/panic", profile));
    string_free(ANGBAND_DIR_SCORES); ANGBAND_DIR_SCORES = string_make(format("%s/scores", profile));
    string_free(ANGBAND_DIR_ARCHIVE); ANGBAND_DIR_ARCHIVE = string_make(format("%s/archive", profile));
    if (!init_angband()) { printf("SETUPFAIL init\n"); return 1; }
    create_needed_dirs();
    term_init(&screen, 198, 66, 256); Term_activate(&screen); angband_term[0] = &screen;
    textui_prefs_init();
    path_build(savepath, sizeof(savepath), ANGBAND_DIR_SAVE, savename);
    if (!savefile_load(savepath, false)) { printf("SETUPFAIL load\n"); return 1; }
    require(character_dungeon);
    /* Production post-load setup (the game's own sequence). */
    on_new_level();
    player->upkeep->update |= PU_UPDATE_VIEW | PU_MONSTERS;
    update_stuff(player);
    /* Sanity: the loaded state. */
    if (!loc_eq(player->grid, loc(20, EYE_Y))) { printf("SETUPFAIL player=(%d,%d)\n", player->grid.x, player->grid.y); return 1; }
    if (player->depth != 5) { printf("SETUPFAIL depth=%d\n", player->depth); return 1; }
    struct monster *mon = square_monster(cave, loc(EYE_X, EYE_Y));
    if (!mon) { printf("SETUPFAIL no eye\n"); return 1; }
    if (!mflag_has(mon->mflag, MFLAG_VISIBLE)) { printf("SETUPFAIL eye not visible\n"); return 1; }
    printf("LOADED mode=%s mspeed=%d fast=%d slow=%d p_speed=%d\n",
           mode, mon->mspeed,
           mon->m_timed[MON_TMD_FAST] ? 1 : 0,
           mon->m_timed[MON_TMD_SLOW] ? 1 : 0,
           player->lev);
    /* The borg's real activation path: the arrival update is the first
     * sighting (the new-record path). */
    borg_rand_local = 1000; borg_init();
    if (borg_init_failure || borg_cfg[BORG_CHEAT_DEATH] || OPT(player, cheat_live)) { printf("SETUPFAIL borg\n"); return 1; }
    borg.c = player->grid;
    borg.status.active = true;
    borg.ready_morgoth = 0;
    borg.time.level = borg.time.town = borg.time.now;
    borg_do_spell = true;
    borg_equipment(); borg_inventory(); borg_notice(true);
    borg_alloc_detection();
    borg.avoidance = player->chp;
    borg_update();
    borg_update_entrypoint(true);
    return 0;
}

static int scenario_kill_speed(void *state)
{
    struct monster *mon = square_monster(cave, loc(EYE_X, EYE_Y));
    if (!mon) { printf("SETUPFAIL eye gone\n"); return 1; }
    int passes = 1;

    /* The refresh path: the haste arrives after the first sighting. */
    if (streq(mode, "hasted-refresh")) {
        mon_inc_timed(mon, MON_TMD_FAST, 30, MON_TMD_FLG_NOMESSAGE | MON_TMD_FLG_NOFAIL);
        borg_update();
        passes = 2;
    }
    /* Off-screen: the eye leaves sight; the last observation must
     * persist (the borg cannot re-read a monster it cannot see). */
    if (streq(mode, "persists-offscreen")) {
        mflag_off(mon->mflag, MFLAG_VISIBLE);
        borg_update();
        passes = 2;
    }

    int k = borg_grids[EYE_Y][EYE_X].kill;
    if (k <= 0) { printf("SETUPFAIL kill_index\n"); return 1; }
    borg_kill *kill = &borg_kills[k];
    if (kill->r_idx != mon->race->ridx) { printf("SETUPFAIL race kill=%s\n", r_info[kill->r_idx].name); return 1; }

    /* The engine's net speed for the live monster, and the tracked
     * speed that feeds the danger and retreat comparisons. */
    int net = expected_net_speed(mon);
    printf("SPEED race=%s base=%d fast=%d slow=%d net=%d tracked=%d passes=%d\n",
           r_info[kill->r_idx].name, mon->mspeed,
           mon->m_timed[MON_TMD_FAST] ? 1 : 0,
           mon->m_timed[MON_TMD_SLOW] ? 1 : 0,
           net, kill->speed, passes);
    int danger = borg_danger(EYE_Y, EYE_X, 1, true, false);
    printf("STATE tracked=%d net=%d player=%d faster_than_me=%d\n",
           kill->speed, net, borg.trait[BI_SPEED],
           kill->speed > borg.trait[BI_SPEED] ? 1 : 0);
    printf("DANGER at_eye=%d tracked_speed=%d\n", danger, kill->speed);
    printf("OUTCOME tracked=%d net=%d\n", kill->speed, net);

    /* Corrected contract: the tracked speed is the observed net speed
     * (haste +10, Slow -2 x level), also when the effect started after
     * the first sighting, and also off-screen (last observation). */
    require(kill->speed == net);
    ok;
}

int teardown_tests(void *state)
{
    borg_update_entrypoint(false);
    textui_prefs_free();
    cleanup_angband(); term_nuke(&screen); angband_term[0] = NULL; return 0;
}

const char *suite_name = "native-c/killspeed-663-saveplay";
struct test tests[] = {{"tracked_speed_matches_observed_timed_state", scenario_kill_speed}, {NULL, NULL}};
