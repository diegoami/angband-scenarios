/* Synthetic savefile generator for diegoami/neo-angband-tracker#645
 * (statcurse-645).  Excluded from the source fix; evidence tooling only.
 *
 * Writes the issue's situations as real savefiles: an open lit arena, a
 * Human Warrior wielding a wooden torch, and one worn item whose curse
 * (attached with the game's own append_object_curse() and learned
 * through the real wear-time notice path) is part of the saved state:
 *
 *  plain    control, uncursed Set of Leather Gloves (identical logs).
 *  weak     gloves with a known weakness curse (STR -10): the game's
 *           effective STR is 10 and its carry allowance 1200; the base
 *           borg derives STR 38 and carry 2400 because its equipment
 *           scan skips known-cursed non-artifacts entirely and the
 *           penalties it did apply were overwritten.  The correction
 *           matches the game.
 *  sickly   Iron Helm with a known sickliness curse (STR/DEX/CON -5):
 *           the game's effective stats are 15/13/13; the base borg
 *           derives 38/18/18.  The correction matches the game.
 *
 * Env: SCENARIO_PROFILE (user dir), SCENARIO_MODE
 *      (plain|weak|sickly), SCENARIO_SAVE (savefile name, written
 *      into $SCENARIO_PROFILE/save).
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
#include "obj-curse.h"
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
    int helm = streq(mode, "sickly");
    int gloves = streq(mode, "plain") || streq(mode, "weak");
    if (!helm && !gloves) return 1;
    set_file_paths();
    string_free(ANGBAND_DIR_USER); ANGBAND_DIR_USER = string_make(profile);
    string_free(ANGBAND_DIR_SAVE); ANGBAND_DIR_SAVE = string_make(format("%s/save", profile));
    string_free(ANGBAND_DIR_PANIC); ANGBAND_DIR_PANIC = string_make(format("%s/panic", profile));
    string_free(ANGBAND_DIR_SCORES); ANGBAND_DIR_SCORES = string_make(format("%s/scores", profile));
    string_free(ANGBAND_DIR_ARCHIVE); ANGBAND_DIR_ARCHIVE = string_make(format("%s/archive", profile));
    if (!init_angband()) { printf("SETUPFAIL init\n"); return 1; }
    create_needed_dirs();
    Rand_quick = false; Rand_state_init(645);
    if (!player_make_simple("Human", "Warrior", "StatCurse645")) { printf("SETUPFAIL birth\n"); return 1; }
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
    /* The mode's item, cursed through the game's own curse API and
     * wielded through the real wear path; the curse and the player's
     * knowledge of it are part of the saved state. */
    struct object *obj = NULL;
    if (gloves) {
        obj = known_item(TV_GLOVES, "Set of Leather Gloves", 1);
        if (streq(mode, "weak"))
            append_object_curse(obj, lookup_curse("weakness"), 100);
    } else if (helm) {
        obj = known_item(TV_HELM, "Iron Helm", 1);
        append_object_curse(obj, lookup_curse("sickliness"), 100);
    }
    inven_wield(obj, wield_slot(obj));
    object_learn_on_wield(player, obj);
    if (streq(mode, "weak"))
        player_learn_curse(player, &curses[lookup_curse("weakness")]);
    if (streq(mode, "sickly"))
        player_learn_curse(player, &curses[lookup_curse("sickliness")]);
    player->upkeep->update |= PU_BONUS | PU_HP | PU_TORCH | PU_INVEN | PU_UPDATE_VIEW | PU_MONSTERS;
    update_stuff(player);
    player->chp = player->mhp;
    memorize_view();
    printf("WORN mode=%s item=%s game stats STR=%d DEX=%d CON=%d carry_input known\n",
           mode, obj->kind->name, player->state.stat_use[STAT_STR],
           player->state.stat_use[STAT_DEX], player->state.stat_use[STAT_CON]);
    path_build(savepath, sizeof(savepath), ANGBAND_DIR_SAVE, savename);
    return 0;
}

static int scenario_save(void *state)
{
    if (!savefile_save(savepath)) { printf("SETUPFAIL save\n"); return 1; }
    printf("SAVED %s mode=%s class=%s clevel=%d hp=%d depth=%d torch=1\n",
           savepath, mode, player->class->name, player->lev, player->chp, player->depth);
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

const char *suite_name = "native-c/statcurse-645-savegen";
struct test tests[] = {{"save_written", scenario_save}, {NULL, NULL}};
