/* Synthetic savefile player for diegoami/neo-angband-tracker#648
 * (speedmodel-648).  Excluded from the source fix; evidence tooling only.
 *
 * Loads the savefile written by savegen.c through the production loader
 * (savefile_load + on_new_level + the view/monster updates - the timed
 * effects ride in the save), activates the borg, and runs its real
 * per-turn observation pass (borg_update()).  One production
 * borg_notice() then re-derives the borg's speed model from the loaded
 * player state; the scenario requires that model to equal the game's
 * own speed (player->state.speed, recomputed by the load path's
 * PU_BONUS pass).
 *
 * Modes (the save carries the matching timers):
 *  none         control, no timed effect: 110 vs 110 in both variants
 *               (identical logs).
 *  fast         control, haste only: 120 vs 120 (identical logs).
 *  slow         TMD_SLOW: the base borg reports 110 where the game
 *               grants 100 (energy 10 per turn budgeted where the game
 *               grants 5); the correction reports 100.
 *  terror       TMD_TERROR: the base borg reports 115 where the game
 *               grants 120; the correction reports 120.
 *  fast-terror  TMD_FAST + TMD_TERROR: the base borg reports 120 where
 *               the game grants 130; the correction reports 130.
 *
 * Env: SCENARIO_PROFILE (user dir with borg.txt), SCENARIO_MODE
 *      (none|fast|slow|terror|fast-terror), SCENARIO_SAVE (savefile
 *      name inside $SCENARIO_PROFILE/save).
 */
#include "unit-test.h"
#include "test-utils.h"
#include "cave.h"
#include "game-world.h"
#include "init.h"
#include "message.h"
#include "mon-make.h"
#include "mon-util.h"
#include "monster.h"
#include "object.h"
#include "obj-gear.h"
#include "obj-knowledge.h"
#include "obj-util.h"
#include "player.h"
#include "player-birth.h"
#include "player-calcs.h"
#include "player-timed.h"
#include "player-util.h"
#include "ui-term.h"
#include "ui-prefs.h"

/* The production loader (declared here as in the other scenario
 * observers; the fixture target does not get savefile.h). */
bool savefile_load(const char *path, bool cheat_death);

#include "borg/borg-cave.h"
#include "borg/borg-cave-util.h"
#include "borg/borg-init.h"
#include "borg/borg-inventory.h"
#include "borg/borg-io.h"
#include "borg/borg-item.h"
#include "borg/borg-trait.h"
#include "borg/borg-update.h"
#include "borg/borg.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static term screen;
static char savepath[1024];
static const char *mode;

int setup_tests(void **state)
{
    const char *profile  = getenv("SCENARIO_PROFILE");
    const char *savename = getenv("SCENARIO_SAVE");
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
    /* Production post-load setup (the game's own sequence after loading;
     * PU_BONUS recomputes the game's speed from the saved timers). */
    on_new_level();
    player->upkeep->update |= PU_UPDATE_VIEW | PU_MONSTERS | PU_BONUS;
    update_stuff(player);
    /* Sanity: the loaded state. */
    if (!loc_eq(player->grid, loc(20, 12))) { printf("SETUPFAIL player=(%d,%d)\n", player->grid.x, player->grid.y); return 1; }
    if (player->depth != 5) { printf("SETUPFAIL depth=%d\n", player->depth); return 1; }
    printf("LOADED mode=%s save=%s class=%s clevel=%d hp=%d/%d depth=%d player=(%d,%d) timers fast=%d slow=%d terror=%d game_speed=%d\n",
           mode, savename, player->class->name, player->lev, player->chp, player->mhp,
           player->depth, player->grid.x, player->grid.y,
           player->timed[TMD_FAST] ? 1 : 0, player->timed[TMD_SLOW] ? 1 : 0,
           player->timed[TMD_TERROR] ? 1 : 0, player->state.speed);
    /* The borg's real activation path. */
    borg_rand_local = 1000; borg_init();
    if (borg_init_failure || borg_cfg[BORG_CHEAT_DEATH] || OPT(player, cheat_live)) { printf("SETUPFAIL borg\n"); return 1; }
    borg.c = player->grid;
    borg.status.active = true;
    borg.ready_morgoth = 0;
    borg.time.level = borg.time.town = borg.time.now;
    borg_equipment(); borg_inventory(); borg_notice(true);
    borg_alloc_detection();
    borg.avoidance = player->chp;
    printf("PREPARE infra=%d light=%d\n", borg.trait[BI_INFRA], borg.trait[BI_LIGHT]);
    borg_update();
    borg_update_entrypoint(true);
    return 0;
}

static int scenario_speed(void *state)
{
    /* One production notice pass on the loaded state: the borg
     * re-derives its speed model from the same player state the game
     * just summed. */
    borg_notice(true);

    int borg_speed   = borg.trait[BI_SPEED];
    int engine_speed = player->state.speed;
    printf("SPEEDINFO mode=%s borg_speed=%d engine_speed=%d match=%d\n",
           mode, borg_speed, engine_speed, borg_speed == engine_speed);
    /* The energy a borg turn would collect at the modelled speed - the
     * number the danger and approach math uses. */
    printf("ENERGYINFO borg_energy=%d engine_energy=%d\n",
           extract_energy[borg_speed], extract_energy[engine_speed]);
    printf("MAP The loaded level: @ = the player, open lit arena, no monsters\n");
    for (int y = 0; y < cave->height; ++y) {
        char row[256];
        int x;
        for (x = 0; x < cave->width && x < 255; ++x) {
            struct loc grid = loc(x, y);
            wchar_t c = f_info[square(cave, grid)->feat].d_char;
            if (loc_eq(grid, player->grid)) c = L'@';
            row[x] = (c > 31 && c < 127) ? (char)c : '?';
        }
        row[x] = 0;
        printf("MAPROW %s\n", row);
    }
    printf("MAPEND\n");
    printf("STATE speed_ok=%d borg_speed=%d engine_speed=%d\n",
           (borg_speed == engine_speed) ? 1 : 0, borg_speed, engine_speed);
    int speed_ok = (borg_speed == engine_speed) ? 1 : 0;
    printf("OUTCOME speed_ok=%d borg_speed=%d engine_speed=%d\n", speed_ok, borg_speed, engine_speed);
    /* Corrected contract: the borg's modelled speed equals the game's. */
    require(speed_ok == 1);
    ok;
}

int teardown_tests(void *state)
{
    borg_update_entrypoint(false);
    textui_prefs_free();
    cleanup_angband(); term_nuke(&screen); angband_term[0] = NULL; return 0;
}

const char *suite_name = "native-c/speedmodel-648-saveplay";
struct test tests[] = {{"speed_model_matches_engine", scenario_speed}, {NULL, NULL}};
