/* Synthetic savefile generator for diegoami/neo-angband-tracker#98
 * (flowkillhall-98).  Excluded from the source fix; evidence tooling only.
 *
 * Builds the same fixture situations as the in-memory scenario, but as a
 * real savefile: the player and level are created, the monsters are placed
 * and seen, the seen map is memorized the way drawing it does, and
 * savefile_save() writes the game.  Loading this save (in the game, or in
 * saveplay.c) and activating the borg reproduces the two defects at the
 * base commit and the corrected decisions at the fixed head.
 *
 * Env: SCENARIO_PROFILE (user dir), SCENARIO_MODE (leak|reverse|hall|hallctl),
 *      SCENARIO_SAVE (savefile name, written into $SCENARIO_PROFILE/save).
 *
 * One difference from the in-memory fixture: after loading, the borg notes
 * monsters in its own order, which the wank passes make the REVERSE of the
 * screen scan order (the monster on the higher row is noted first), so the
 * note order is controlled by geometry.  The 'leak' mode therefore puts the
 * two-step ant on the higher row and the 'reverse' control puts the far ant
 * on the higher row, instead of relying on the manual observation order the
 * in-memory fixture used.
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
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static term screen;
#define H 24
#define W 40

static char savepath[1024];

static struct object *known_item(int tval, const char *name, int number)
{
    struct object *obj       = object_new();
    struct object_kind *kind = lookup_kind(tval, lookup_sval(tval, name));
    if (!kind) { fprintf(stderr, "MISSING KIND %s\n", name); quit("fixture item kind missing"); }
    object_prep(obj, kind, 50, MAXIMISE);
    obj->number = number;
    obj->known = object_new();
    object_set_base_known(player, obj);
    object_flavor_aware(player, obj);
    inven_carry(player, obj, false, false);
    object_touch(player, obj);
    player_know_object(player, obj);
    return obj;
}

static const char *mode;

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
    Rand_quick = false; Rand_state_init(98);
    if (!player_make_simple("Human", "Warrior", "FlowKill98")) { printf("SETUPFAIL birth\n"); return 1; }
    term_init(&screen, 198, 66, 256); Term_activate(&screen); angband_term[0] = &screen;
    textui_prefs_init();
    cave = t_build_arena(H, W);
    player->cave = cave_new(H, W);
    bool corridor = streq(mode, "hall") || streq(mode, "hallctl");
    /* Corridor modes: granite fills columns 1..14 except row 12, leaving a
     * one-wide corridor that opens into the lit room at column 15. */
    if (corridor)
        for (int y = 1; y < H - 1; ++y) for (int x = 1; x <= 14; ++x)
            if (y != 12) square_set_feat(cave, loc(x, y), FEAT_GRANITE);
    player_place(cave, player, loc(10, 12));
    player->depth = player->max_depth = cave->depth = player->cave->depth = 5;
    player_exp_gain(player, player_exp[18] * player->expfact / 100);
    character_dungeon = true;
    for (int y = 1; y < H - 1; ++y) for (int x = 1; x < W - 1; ++x)
        sqinfo_on(square(cave, loc(x, y))->info, SQUARE_GLOW);
    struct object *torch = known_item(TV_LIGHT, "Wooden Torch", 1);
    torch->timeout = 2000;
    inven_wield(torch, wield_slot(torch));
    known_item(TV_FOOD, "Ration of Food", 5);
    player->upkeep->update |= PU_BONUS | PU_HP | PU_TORCH | PU_INVEN | PU_UPDATE_VIEW | PU_MONSTERS;
    update_stuff(player);
    player->chp = player->mhp;
    /* Monsters, placed awake.  Note order after loading is the borg's own,
     * and it is REVERSED scan order: borg_update_map scans rows top to
     * bottom, but the wank passes that call observe_kill_diff() iterate the
     * wank array backwards, so the monster on the HIGHER row (larger y) is
     * noted first.  'Noted first' therefore means 'on the higher row'. */
    struct { const char *race; struct loc at; } m[2];
    int n = 0;
    if (streq(mode, "leak")) {
        m[n].race = "Soldier ant"; m[n].at = loc(10, 14); n++; /* d=2, noted first (row 14) */
        m[n].race = "Soldier ant"; m[n].at = loc(10, 7); n++;  /* d=5, noted second (row 7) */
    } else if (streq(mode, "reverse")) {
        m[n].race = "Soldier ant"; m[n].at = loc(10, 17); n++; /* d=5, noted first (row 17) */
        m[n].race = "Soldier ant"; m[n].at = loc(12, 12); n++; /* d=2, noted second (row 12) */
    } else if (streq(mode, "hall")) {
        m[n].race = "Wild dog"; m[n].at = loc(25, 12); n++;
    } else if (streq(mode, "hallctl")) {
        m[n].race = "Wild dog"; m[n].at = loc(5, 12); n++;
    } else { printf("SETUPFAIL mode\n"); return 1; }
    for (int i = 0; i < n; ++i) {
        struct monster *mon = t_add_monster(cave, m[i].at, m[i].race);
        if (!mon) { printf("SETUPFAIL monster %d\n", i); return 1; }
        mflag_on(mon->mflag, MFLAG_AWARE);
        update_mon(mon, cave, true);
        if (!mflag_has(mon->mflag, MFLAG_VISIBLE)) { printf("SETUPFAIL %s visible\n", m[i].race); return 1; }
    }
    /* Memorize what the player can see, exactly as drawing the map does:
     * map_info() copies seen features into player->cave, and the save
     * keeps them, so the borg (which reads the known cave through
     * map_info) sees the corridor walls and floors after loading. */
    {
        struct grid_data g;
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x)
            map_info(loc(x, y), &g);
    }
    path_build(savepath, sizeof(savepath), ANGBAND_DIR_SAVE, savename);
    if (!savefile_save(savepath)) { printf("SETUPFAIL save\n"); return 1; }
    printf("SAVED %s mode=%s class=%s clevel=%d hp=%d depth=%d corridor=%d player=(%d,%d) monsters=%d\n",
           savepath, mode, player->class->name, player->lev, player->chp, player->depth,
           corridor ? 1 : 0, player->grid.x, player->grid.y, n);
    return 0;
}

static int scenario_save(void *state)
{
    require(file_exists(savepath));
    ok;
}

int teardown_tests(void *state)
{
    textui_prefs_free();
    cleanup_angband(); term_nuke(&screen); angband_term[0] = NULL; return 0;
}

const char *suite_name = "native-c/flowkillhall-98-savegen";
struct test tests[] = {{"save_written", scenario_save}, {NULL, NULL}};
