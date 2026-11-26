/* Synthetic savefile generator for diegoami/neo-angband-tracker#648
 * (speedmodel-648).  Excluded from the source fix; evidence tooling only.
 *
 * Writes the issue's situations as real savefiles: an open lit arena, a
 * Human Warrior wielding a wooden torch, and one timed effect (or
 * combination) set through the game's own player_set_timed() before
 * saving - timed effects are part of the saved state:
 *
 *  none         control, no timed effect (identical logs).
 *  fast         control, haste only: both variants already add +10.
 *  slow         TMD_SLOW: the game's speed is 100; the base borg keeps
 *               planning at 110 (and budgets 10 energy per turn where
 *               the game grants 5).  The correction reports 100.
 *  terror       TMD_TERROR: the game adds +10 (120); the base borg adds
 *               only 5 (115).  The correction reports 120.
 *  fast-terror  TMD_FAST + TMD_TERROR: the game adds both (130); the
 *               base borg's else-if drops the terror bonus (120).  The
 *               correction reports 130.
 *
 * Env: SCENARIO_PROFILE (user dir), SCENARIO_MODE
 *      (none|fast|slow|terror|fast-terror), SCENARIO_SAVE (savefile
 *      name, written into $SCENARIO_PROFILE/save).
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
#include "player-timed.h"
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
static const char *mode;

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

/* Memorize the level the way drawing it does: map_info() copies the
 * features of every currently-seen grid into the player's known cave,
 * and the savefile keeps them. */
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
    Rand_quick = false; Rand_state_init(648);
    if (!player_make_simple("Human", "Warrior", "SpeedModel648")) { printf("SETUPFAIL birth\n"); return 1; }
    term_init(&screen, 198, 66, 256); Term_activate(&screen); angband_term[0] = &screen;
    textui_prefs_init();
    cave = t_build_arena(H, W);
    player->cave = cave_new(H, W);
    player_place(cave, player, loc(20, 12));
    player->depth = player->max_depth = cave->depth = player->cave->depth = 5;
    player_exp_gain(player, player_exp[18] * player->expfact / 100);
    character_dungeon = true;
    struct object *torch = known_item(TV_LIGHT, "Wooden Torch", 1);
    torch->timeout = 4000;
    inven_wield(torch, wield_slot(torch));
    known_item(TV_FOOD, "Ration of Food", 5);
    /* The mode's timed effect, set through the game's own API (no
     * message); the timer values persist in the save. */
    if (streq(mode, "fast") || streq(mode, "fast-terror"))
        player_set_timed(player, TMD_FAST, 30, false, false);
    if (streq(mode, "slow"))
        player_set_timed(player, TMD_SLOW, 30, false, false);
    if (streq(mode, "terror") || streq(mode, "fast-terror"))
        player_set_timed(player, TMD_TERROR, 30, false, false);
    player->upkeep->update |= PU_BONUS | PU_HP | PU_TORCH | PU_INVEN | PU_UPDATE_VIEW | PU_MONSTERS;
    update_stuff(player);
    player->chp = player->mhp;
    memorize_view();
    printf("TIMERS fast=%d slow=%d terror=%d game_speed=%d\n",
           player->timed[TMD_FAST] ? 1 : 0, player->timed[TMD_SLOW] ? 1 : 0,
           player->timed[TMD_TERROR] ? 1 : 0, player->state.speed);
    path_build(savepath, sizeof(savepath), ANGBAND_DIR_SAVE, savename);
    return 0;
}

static int scenario_save(void *state)
{
    if (!savefile_save(savepath)) { printf("SETUPFAIL save\n"); return 1; }
    printf("SAVED %s mode=%s class=%s clevel=%d hp=%d depth=%d torch=1 game_speed=%d\n",
           savepath, mode, player->class->name, player->lev, player->chp,
           player->depth, player->state.speed);
    printf("MAP The saved level: @ = the player, open lit arena, no monsters\n");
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
    require(file_exists(savepath));
    ok;
}

int teardown_tests(void *state)
{
    textui_prefs_free();
    cleanup_angband(); term_nuke(&screen); angband_term[0] = NULL; return 0;
}

const char *suite_name = "native-c/speedmodel-648-savegen";
struct test tests[] = {{"save_written", scenario_save}, {NULL, NULL}};
