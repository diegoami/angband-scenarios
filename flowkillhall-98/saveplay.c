/* Synthetic savefile player for diegoami/neo-angband-tracker#98
 * (flowkillhall-98).  Excluded from the source fix; evidence tooling only.
 *
 * Loads the savefile written by savegen.c through the production loader
 * (savefile_load + on_new_level + the view/monster updates), activates the
 * borg, runs its real per-turn observation pass (borg_update(): map scan
 * through map_info, view, monster tracking), and reads the production hunt
 * decision borg_flow_kill().  At the base commit the two defects show; at
 * the fixed head the corrected decisions show.
 *
 * Env: SCENARIO_PROFILE (user dir with borg.txt), SCENARIO_MODE, SCENARIO_SAVE
 *      (savefile name inside $SCENARIO_PROFILE/save).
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
#include "obj-make.h"
#include "obj-pile.h"
#include "obj-util.h"
#include "player.h"
#include "player-birth.h"
#include "player-calcs.h"
#include "player-util.h"
#include "savefile.h"
#include "ui-term.h"
#include "ui-prefs.h"
#include "z-file.h"
#include "borg/borg-caution.h"
#include "borg/borg-cave.h"
#include "borg/borg-cave-view.h"
#include "borg/borg-danger.h"
#include "borg/borg-flow.h"
#include "borg/borg-flow-kill.h"
#include "borg/borg-flow-stairs.h"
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

/* Dungeon map with the game's own symbols (same inline helper as the
 * in-memory fixture). */
struct evidence_mark {
    struct loc grid;
    char glyph;
};

static void evidence_map(const char *caption, const struct evidence_mark *marks,
    int n)
{
    printf("MAP %s\n", caption);
    for (int y = 0; y < cave->height; ++y) {
        char row[256];
        int x;
        for (x = 0; x < cave->width && x < 255; ++x) {
            struct loc grid = loc(x, y);
            wchar_t c = f_info[square(cave, grid)->feat].d_char;
            struct monster *mon = square_monster(cave, grid);
            for (int i = 0; i < n; ++i)
                if (loc_eq(grid, marks[i].grid))
                    c = (wchar_t)marks[i].glyph;
            if (mon)
                c = mon->race->d_char;
            if (loc_eq(grid, player->grid))
                c = L'@';
            row[x] = (c > 31 && c < 127) ? (char)c : '?';
        }
        row[x] = 0;
        printf("MAPROW %s\n", row);
    }
    printf("MAPEND\n");
}

static term screen;
static char savepath[1024];
static const char *mode;

/* Wall count around a grid, the way borg_flow_kill() counts it; printed
 * as a diagnostic for the corridor rule. */
static int walls_around(int y, int x)
{
    int walls = 0;
    for (int dx = -1; dx <= 1; ++dx) for (int dy = -1; dy <= 1; ++dy) {
        if (!square_in_bounds_fully(cave, loc(x + dx, y + dy))) continue;
        borg_grid *ag = &borg_grids[y + dy][x + dx];
        if ((ag->glyph)
            || ((ag->feat >= FEAT_MAGMA) && (ag->feat <= FEAT_PERM))) {
            walls++;
        }
    }
    return walls;
}

int setup_tests(void **state)
{
    const char *profile  = getenv("SCENARIO_PROFILE");
    const char *savename = getenv("SCENARIO_SAVE");
    mode = getenv("SCENARIO_MODE");
    if (!profile || !mode || !savename) return 1;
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
    printf("LOADCHECK is_dead=%d character_generated=%d playing=%d\n",
           player->is_dead ? 1 : 0, character_generated ? 1 : 0,
           player->upkeep->playing ? 1 : 0);
    /* Production post-load setup (the game's own sequence after loading). */
    on_new_level();
    player->upkeep->update |= PU_UPDATE_VIEW | PU_MONSTERS;
    update_stuff(player);
    /* Sanity: report the loaded state (assertions relaxed for post-play
     * inspection: a save that was played on may legitimately have moved). */
    printf("POSITION loaded=(%d,%d) expected=(10,12) depth=%d hp=%d/%d\n",
           player->grid.x, player->grid.y, player->depth, player->chp,
           player->mhp);
    printf("LOADED mode=%s save=%s class=%s clevel=%d hp=%d depth=%d cave=%dx%d player=(%d,%d)\n",
           mode, savename, player->class->name, player->lev, player->chp, player->depth,
           cave->width, cave->height, player->grid.x, player->grid.y);
    /* Live monsters on the loaded level (printed before any position
     * assertion so played-on saves can be inspected). */
    for (int i = 1; i < cave_monster_max(cave); i++) {
        struct monster *mon = cave_monster(cave, i);
        if (!mon->race) continue;
        printf("MON i=%d race=%s pos=(%d,%d) visible=%d sleep=%d aware=%d\n", i,
               mon->race->name, mon->grid.x, mon->grid.y,
               mflag_has(mon->mflag, MFLAG_VISIBLE) ? 1 : 0,
               mon->m_timed[MON_TMD_SLEEP] > 0 ? 1 : 0,
               mflag_has(mon->mflag, MFLAG_AWARE) ? 1 : 0);
    }
    /* The borg's real activation path: borg_init reads borg.txt from the
     * user dir, and one borg_update() pass scans the visible map through
     * map_info(), maintains the borg's view, and notes every visible
     * monster in borg_kills in the borg's own scan order. */
    /* Fixture-position assertions: reported above; only enforced for the
     * pristine scenario (a played-on save may legitimately have moved). */
    if (!loc_eq(player->grid, loc(10, 12))) { printf("NOTE played-on save: player moved\n"); }
    else if (player->depth != 5) { printf("SETUPFAIL depth=%d\n", player->depth); return 1; }
    else if (player->chp != player->mhp) { printf("SETUPFAIL hp=%d/%d\n", player->chp, player->mhp); return 1; }
    borg_rand_local = 1000; borg_init();
    if (borg_init_failure || borg_cfg[BORG_CHEAT_DEATH] || OPT(player, cheat_live)) { printf("SETUPFAIL borg\n"); return 1; }
    borg.c = player->grid;
    borg.status.active = true;
    borg.ready_morgoth = 0;
    borg.time.level = borg.time.now;
    borg.time.town = borg.time.now;
    borg_equipment(); borg_inventory(); borg_notice(true);
    borg_alloc_detection();
    borg_update();
    borg_notice(true);
    borg.avoidance = player->chp;
    borg_update_entrypoint(true);
    return 0;
}

static int scenario_hunt(void *state)
{
    borg_flush();
    memset(&borg.goal, 0, sizeof(borg.goal));
    borg_notice(true);
    for (int k = 1; k < borg_kills_nxt; ++k) {
        borg_kill *kill = &borg_kills[k];
        if (!kill->r_idx) continue;
        printf("KILL k=%d race=%s pos=(%d,%d) dist=%d ranged=%d group_ai=%d awake=%d walls=%d\n", k,
               r_info[kill->r_idx].name, kill->pos.x, kill->pos.y,
               distance(borg.c, kill->pos), kill->ranged_attack,
               rf_has(r_info[kill->r_idx].flags, RF_GROUP_AI) ? 1 : 0, kill->awake,
               walls_around(kill->pos.y, kill->pos.x));
    }
    printf("HALLINFO player_walls=%d\n", walls_around(borg.c.y, borg.c.x));
    /* Production call: hunt a visible monster (viewable, nearness 250). */
    bool rc = borg_flow_kill(true, 250);
    keycode_t key = borg_inkey(false);
    printf("DECISION rc=%d key=%d goal=%d\n", rc ? 1 : 0, (int)key, borg.goal.type);
    /* The level after the decision; '*' marks the grid the queued step
     * (a keypad direction) leads to. */
    if (key >= '1' && key <= '9' && key != '5') {
        struct evidence_mark step = { loc_sum(player->grid, ddgrid[key - '0']), '*' };
        evidence_map("After the hunt decision: * = the Borg's first step", &step, 1);
    } else
        evidence_map("After the hunt decision: no step, the Borg stands still", NULL, 0);
    for (int i = 0; i < borg_temp_n; ++i)
        printf("TRACK target (%d,%d)\n", borg_temp_x[i], borg_temp_y[i]);
    printf("STATE targets=%d hp=%d avoidance=%d\n", borg_temp_n,
           borg.trait[BI_CURHP], borg.avoidance);
    int flowed = rc ? 1 : 0;
    printf("OUTCOME flowed=%d\n", flowed);
    /* Corrected contract: in the open room the farther ant is still hunted
     * after the two-step one is skipped; from a corridor the Borg does not
     * leave it for a pack monster out in the open room. */
    int want = streq(mode, "hall") ? 0 : 1;
    require(flowed == want);
    ok;
}

int teardown_tests(void *state)
{
    borg_update_entrypoint(false);
    textui_prefs_free();
    cleanup_angband(); term_nuke(&screen); angband_term[0] = NULL; return 0;
}

const char *suite_name = "native-c/flowkillhall-98-saveplay";
struct test tests[] = {{"hunt_decision_from_save", scenario_hunt}, {NULL, NULL}};
