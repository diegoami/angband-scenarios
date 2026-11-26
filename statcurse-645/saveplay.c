/* Synthetic savefile player for diegoami/neo-angband-tracker#645
 * (statcurse-645).  Excluded from the source fix; evidence tooling only.
 *
 * Loads the savefile written by savegen.c through the production loader
 * (savefile_load + on_new_level + the view/monster updates - the worn
 * item, its curse and the player's knowledge of it ride in the save),
 * activates the borg, runs its real per-turn observation pass
 * (borg_update()), then one production borg_notice() and compares every
 * derived stat (BI_STR+i) with the game's own effective stat
 * (player->state.stat_use) and the derived carry allowance.
 *
 * Modes (the save carries the matching worn item):
 *  plain   control, uncursed gloves: the borg's stats already match the
 *          game's (identical logs).
 *  weak    weakness gloves (STR -10): the base borg derives STR 38 and
 *          carry 2400 where the game gives 10 and 1200; the correction
 *          matches the game.
 *  sickly  sickliness helm (STR/DEX/CON -5): the base borg derives
 *          38/18/18 where the game gives 15/13/13; the correction
 *          matches the game.
 *
 * Env: SCENARIO_PROFILE (user dir with borg.txt), SCENARIO_MODE
 *      (plain|weak|sickly), SCENARIO_SAVE (savefile name inside
 *      $SCENARIO_PROFILE/save).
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
     * PU_BONUS recomputes the game's stats from the saved gear). */
    on_new_level();
    player->upkeep->update |= PU_UPDATE_VIEW | PU_MONSTERS | PU_BONUS;
    update_stuff(player);
    /* Sanity: the loaded state. */
    if (!loc_eq(player->grid, loc(20, 12))) { printf("SETUPFAIL player=(%d,%d)\n", player->grid.x, player->grid.y); return 1; }
    if (player->depth != 5) { printf("SETUPFAIL depth=%d\n", player->depth); return 1; }
    printf("LOADED mode=%s save=%s class=%s clevel=%d hp=%d/%d depth=%d player=(%d,%d) game stats STR=%d DEX=%d CON=%d INT=%d WIS=%d\n",
           mode, savename, player->class->name, player->lev, player->chp, player->mhp,
           player->depth, player->grid.x, player->grid.y,
           player->state.stat_use[STAT_STR], player->state.stat_use[STAT_DEX],
           player->state.stat_use[STAT_CON], player->state.stat_use[STAT_INT],
           player->state.stat_use[STAT_WIS]);
    /* The borg's real activation path. */
    borg_rand_local = 1000; borg_init();
    if (borg_init_failure || borg_cfg[BORG_CHEAT_DEATH] || OPT(player, cheat_live)) { printf("SETUPFAIL borg\n"); return 1; }
    borg.c = player->grid;
    borg.status.active = true;
    borg.ready_morgoth = 0;
    borg.time.level = borg.time.town = borg.time.now;
    borg_alloc_detection();
    borg.avoidance = player->chp;
    printf("PREPARE infra=%d light=%d\n", borg.trait[BI_INFRA], borg.trait[BI_LIGHT]);
    borg_update();
    borg_update_entrypoint(true);
    return 0;
}

static int scenario_stats(void *state)
{
    /* One production notice pass on the loaded state: the borg
     * re-derives equipment and stats from the same worn items the game
     * just summed. */
    borg_equipment();
    borg_inventory();
    borg_notice(true);

    int stats_ok = 1;
    static const char *names[STAT_MAX] = {"STR", "INT", "WIS", "DEX", "CON", "CHR"};
    for (int i = 0; i < STAT_MAX; ++i) {
        int borg_stat = borg.trait[BI_STR + i];
        int game_stat = player->state.stat_use[i];
        int match     = (borg_stat == game_stat) ? 1 : 0;
        if (!match)
            stats_ok = 0;
        printf("STATINFO stat=%s borg=%d game=%d match=%d\n", names[i],
               borg_stat, game_stat, match);
    }
    printf("CURSEINFO weak=%d clum=%d sick=%d dull=%d str_index=%d carry=%d\n",
           borg.trait[BI_CRSWEAK] ? 1 : 0, borg.trait[BI_CRSCLUM] ? 1 : 0,
           borg.trait[BI_CRSSICK] ? 1 : 0, borg.trait[BI_CRSDULL] ? 1 : 0,
           borg.trait[BI_STR_INDEX], borg.trait[BI_CARRY]);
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
    printf("STATE stats_ok=%d carry=%d str_index=%d\n", stats_ok,
           borg.trait[BI_CARRY], borg.trait[BI_STR_INDEX]);
    int carry = borg.trait[BI_CARRY];
    printf("OUTCOME stats_ok=%d carry=%d\n", stats_ok, carry);
    /* Corrected contract: every derived stat equals the game's own
     * effective stat. */
    require(stats_ok == 1);
    ok;
}

int teardown_tests(void *state)
{
    borg_update_entrypoint(false);
    textui_prefs_free();
    cleanup_angband(); term_nuke(&screen); angband_term[0] = NULL; return 0;
}

const char *suite_name = "native-c/statcurse-645-saveplay";
struct test tests[] = {{"stats_match_engine", scenario_stats}, {NULL, NULL}};
