/* Scenario savegen for issue #663 (killspeed-663).
 *
 * Stages the tracked-monster state into a savefile, loaded later
 * through the production loader: a Human Warrior, level 20, depth 5 on
 * an open lit arena, and a stock wild dog (base mspeed 110) three
 * grids east - awake, visible, out of melee reach - with the mode's
 * timed state applied through the production mon_inc_timed().
 *
 * Modes (the eye's timed state at save time):
 *  hasted-new        Monster Haste - the first tracking pass after the
 *                    load must read the net speed (+10).
 *  hasted-refresh    no timed state - the play pass applies the haste
 *                    and refreshes the existing record.
 *  slowed            Monster Slow (one effect level): net -2 x level.
 *  persists-offscreen Monster Haste - the play pass takes the eye out
 *                    of sight and checks the last observation persists.
 *  plain             no timed state (control, byte-identical).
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
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static term screen;
#define H 24
#define W 40
#define EYE_X 23
#define EYE_Y 12

static char savepath[1024];
static const char *mode;

static int mode_hasted(void)
{
    return streq(mode, "hasted-new") || streq(mode, "persists-offscreen");
}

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

/* Memorize the level the way drawing it does, so the savefile keeps it. */
static void memorize_view(void)
{
    struct grid_data g;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
            map_info(loc(x, y), &g);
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
    Rand_quick = false; Rand_state_init(663);
    if (!player_make_simple("Human", "Warrior", "KillSpeed663")) { printf("SETUPFAIL birth\n"); return 1; }
    term_init(&screen, 198, 66, 256); Term_activate(&screen); angband_term[0] = &screen;
    textui_prefs_init();
    /* An open, lit arena floor; sight is line-of-sight only. */
    cave = t_build_arena(H, W);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
            sqinfo_on(square(cave, loc(x, y))->info, SQUARE_GLOW);
    player->cave = cave_new(H, W);
    player_place(cave, player, loc(20, EYE_Y));
    player->depth = player->max_depth = cave->depth = player->cave->depth = 5;
    player_exp_gain(player, player_exp[18] * player->expfact / 100);
    character_dungeon = true;
    struct object *torch = known_item(TV_LIGHT, "Wooden Torch", 1);
    torch->timeout = 4000;
    inven_wield(torch, wield_slot(torch));
    known_item(TV_FOOD, "Ration of Food", 5);
    player->upkeep->update |= PU_BONUS | PU_HP | PU_MANA | PU_TORCH | PU_INVEN | PU_UPDATE_VIEW | PU_MONSTERS;
    update_stuff(player);
    player->chp = player->mhp;
    memorize_view();
    /* The wild dog: stock race, awake, visible, out of melee
     * reach, with the mode's timed state. */
    struct monster *mon = t_add_monster(cave, loc(EYE_X, EYE_Y), "wild dog");
    if (!mon) { printf("SETUPFAIL monster\n"); return 1; }
    mflag_on(mon->mflag, MFLAG_AWARE);
    /* Normalize the per-instance speed to the race value so the pinned
     * numbers read exactly like the data file (wild dog: speed 110). */
    mon->mspeed = mon->race->speed;
    if (mode_hasted())
        mon_inc_timed(mon, MON_TMD_FAST, 30, MON_TMD_FLG_NOMESSAGE | MON_TMD_FLG_NOFAIL);
    if (streq(mode, "slowed"))
        mon_inc_timed(mon, MON_TMD_SLOW, 20, MON_TMD_FLG_NOMESSAGE | MON_TMD_FLG_NOFAIL);
    update_mon(mon, cave, true);
    if (mon->m_timed[MON_TMD_SLEEP] != 0) { printf("SETUPFAIL eye asleep\n"); return 1; }
    if (!mflag_has(mon->mflag, MFLAG_VISIBLE)) { printf("SETUPFAIL eye visible\n"); return 1; }
    path_build(savepath, sizeof(savepath), ANGBAND_DIR_SAVE, savename);
    return 0;
}

static int scenario_save(void *state)
{
    struct monster *mon = square_monster(cave, loc(EYE_X, EYE_Y));
    if (!savefile_save(savepath)) { printf("SETUPFAIL save\n"); return 1; }
    printf("SAVED %s mode=%s class=%s clevel=%d hp=%d depth=%d player=(%d,%d) eye=(%d,%d) mspeed=%d fast=%d slow=%d\n",
           savepath, mode, player->class->name, player->lev, player->chp, player->depth,
           player->grid.x, player->grid.y, EYE_X, EYE_Y,
           mon ? mon->mspeed : -1,
           mon && mon->m_timed[MON_TMD_FAST] ? 1 : 0,
           mon && mon->m_timed[MON_TMD_SLOW] ? 1 : 0);
    printf("MAP The saved level: @ = the player, e = the wild dog\n");
    for (int y = 0; y < cave->height; ++y) {
        char row[256];
        int x;
        for (x = 0; x < cave->width && x < 255; ++x) {
            struct loc grid = loc(x, y);
            wchar_t c = f_info[square(cave, grid)->feat].d_char;
            struct monster *m = square_monster(cave, grid);
            if (m) c = m->race->d_char;
            if (loc_eq(grid, player->grid)) c = L'@';
            row[x] = (c > 31 && c < 127) ? (char)c : '?';
        }
        row[x] = 0;
        printf("MAPROW %s\n", row);
    }
    printf("MAPEND\n");
    require(file_exists(savepath));
    ok;
}

int teardown_tests(void *state)
{
    textui_prefs_free();
    cleanup_angband(); term_nuke(&screen); angband_term[0] = NULL; return 0;
}

const char *suite_name = "native-c/killspeed-663-savegen";
struct test tests[] = {{"save_written", scenario_save}, {NULL, NULL}};
