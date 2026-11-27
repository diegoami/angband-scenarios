/* Scenario savegen for issue #661 (recallpoison-661).
 *
 * Stages the recorded Recall-wait state into a savefile, loaded later
 * through the production loader: a Human Warrior, level 20, depth 5 on
 * an open lit arena square with no monsters (a quiet square, danger 0),
 * a wooden torch as the only light, a fixed low HP, an active poison
 * timer, a Word of Recall already counting down (word_recall 100) and,
 * for the cure mode, one Potion of Cure Critical Wounds in the pack.
 *
 * Modes (hp / poison timer / cure):
 *  lethal-cure    7 / 40 / Cure Critical Wounds - the recorded D0017
 *                 shape: the pending poison outdamages the HP before
 *                 Recall lifts off, and a cure is in reach.
 *  lethal-no-cure 7 / 40 / nothing - no cure exists.
 *  boundary       8 / hp x decr / Cure Critical Wounds - the pending
 *                 poison reaches HP exactly on the last tick before
 *                 lift-off (decr = adj_con_fix(CON) + 1, the engine's
 *                 own per-turn timer decay).
 *  survivable     20 / 8 / Cure Critical Wounds - the poison cannot
 *                 kill before lift-off: resting is right (control).
 *  unpoisoned     7 / none / Cure Critical Wounds - the plain wait
 *                 (control).
 *  live-cure      7 / 40 / Neutralize Poison, plus a sleeping red naga
 *                 16 grids away - played in the real game loop.
 *  live-survivable 20 / 8 / Neutralize Poison, same level (control).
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

static char savepath[1024];
static const char *mode;

static int mode_hp(void)
{
    if (streq(mode, "lethal-cure") || streq(mode, "lethal-no-cure")
        || streq(mode, "unpoisoned"))
        return 7;
    if (streq(mode, "boundary")) return 8;
    if (streq(mode, "survivable") || streq(mode, "live-survivable"))
        return 20;
    if (streq(mode, "hunted")) return 2; /* the small hunted body */
    if (streq(mode, "live-cure")) return 7;
    return -2;
}
static int mode_poison(void)
{
    if (streq(mode, "lethal-cure") || streq(mode, "lethal-no-cure")
        || streq(mode, "live-cure"))
        return 40;
    if (streq(mode, "hunted"))
        /* The recorded shape's poison: powerful and long.  On the
         * small body (decr 1) it stays active for the whole flight. */
        return 300;
    if (streq(mode, "survivable") || streq(mode, "live-survivable"))
        return 8;
    return 0; /* unpoisoned; boundary computes its timer */
}
static int mode_cure(void)
{
    return !streq(mode, "lethal-no-cure");
}
static const char *mode_cure_name(void)
{
    /* The recorded case's cure: it clears the poison and does NOT
     * heal - no Cure Critical to rescue the body by accident. */
    return "Neutralize Poison";
}
/* The hunted mode stages the full recorded shape interactively: a
 * strong, slower melee hunter (stone golem) chasing along a lit
 * corridor with a bend, so the borg has to run and can break line of
 * sight - the flee-then-wait sequence the recorded death lived in. */
static int mode_hunted(void)
{
    return streq(mode, "hunted");
}
/* The live mode: the quiet lethal state plus a sleeping red naga far
 * down the arena.  A red naga is one of the borg's "scary guys" for a
 * level <= 20 character, and the scary-guy scan sets the fleeing goal
 * on its own - no staging - before the heal cascade runs.  Asleep and
 * more than 8 grids away, the naga is ignored by borg_check_rest, so
 * the square stays restable. */
static int mode_live(void)
{
    return streq(mode, "live-cure") || streq(mode, "live-survivable");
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
    if (!profile || !savename || !mode || mode_hp() == -2) return 1;
    set_file_paths();
    string_free(ANGBAND_DIR_USER); ANGBAND_DIR_USER = string_make(profile);
    string_free(ANGBAND_DIR_SAVE); ANGBAND_DIR_SAVE = string_make(format("%s/save", profile));
    string_free(ANGBAND_DIR_PANIC); ANGBAND_DIR_PANIC = string_make(format("%s/panic", profile));
    string_free(ANGBAND_DIR_SCORES); ANGBAND_DIR_SCORES = string_make(format("%s/scores", profile));
    string_free(ANGBAND_DIR_ARCHIVE); ANGBAND_DIR_ARCHIVE = string_make(format("%s/archive", profile));
    if (!init_angband()) { printf("SETUPFAIL init\n"); return 1; }
    create_needed_dirs();
    Rand_quick = false; Rand_state_init(661);
    if (!player_make_simple("Human", "Warrior", "RecallPoison661")) { printf("SETUPFAIL birth\n"); return 1; }
    term_init(&screen, 198, 66, 256); Term_activate(&screen); angband_term[0] = &screen;
    textui_prefs_init();
    if (mode_hunted()) {
        /* The hunted arena: a lit loop corridor.  The borg flees
         * around the loop away from the hunter and can run forever -
         * no dead end to be cornered in.  The walls between the loop's
         * far side and the giant break the line of sight: quiet
         * stretches where the poison decides. */
        cave = cave_new(H, W);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
                square_set_feat(cave, loc(x, y), FEAT_GRANITE);
        for (int x = 8; x <= 36; ++x) {
            square_set_feat(cave, loc(x, 12), FEAT_FLOOR);
            square_set_feat(cave, loc(x, 20), FEAT_FLOOR);
        }
        for (int y = 12; y <= 20; ++y) {
            square_set_feat(cave, loc(8, y), FEAT_FLOOR);
            square_set_feat(cave, loc(36, y), FEAT_FLOOR);
        }
        for (int x = 8; x <= 36; ++x) {
            sqinfo_on(square(cave, loc(x, 12))->info, SQUARE_GLOW);
            sqinfo_on(square(cave, loc(x, 20))->info, SQUARE_GLOW);
        }
        for (int y = 12; y <= 20; ++y) {
            sqinfo_on(square(cave, loc(8, y))->info, SQUARE_GLOW);
            sqinfo_on(square(cave, loc(36, y))->info, SQUARE_GLOW);
        }
    } else {
        /* An open, lit arena floor; no monsters: a quiet square. */
        cave = t_build_arena(H, W);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
                sqinfo_on(square(cave, loc(x, y))->info, SQUARE_GLOW);
    }
    player->cave = cave_new(H, W);
    if (mode_hunted()) {
        player_place(cave, player, loc(20, 12));
        player->depth = player->max_depth = cave->depth = player->cave->depth = 5;
    } else {
        player_place(cave, player, loc(20, 12));
        player->depth = player->max_depth = cave->depth = player->cave->depth = 5;
    }
    if (mode_hunted()) {
        /* The small body of the recorded case: a young Warrior, no
         * deep-level experience - a small hp pool and a weak regen. */
    } else {
        player_exp_gain(player, player_exp[18] * player->expfact / 100);
    }
    character_dungeon = true;
    struct object *torch = known_item(TV_LIGHT, "Wooden Torch", 1);
    torch->timeout = 4000;
    inven_wield(torch, wield_slot(torch));
    known_item(TV_FOOD, "Ration of Food", 5);
    if (mode_cure())
        known_item(TV_POTION, mode_cure_name(), 1);
    player->upkeep->update |= PU_BONUS | PU_HP | PU_MANA | PU_TORCH | PU_INVEN | PU_UPDATE_VIEW | PU_MONSTERS;
    update_stuff(player);

    /* The recorded state: low HP, an active poison timer, and a Recall
     * already counting down.  The counter is long (100 world turns) so
     * the interactive hunt has time to play out: flee, break line of
     * sight, and live with the poison while it ticks. */
    player->chp = mode_hp();
    if (streq(mode, "boundary")) {
        int decr = adj_con_fix[player->state.stat_ind[STAT_CON]] + 1;
        player_set_timed(player, TMD_POISONED, mode_hp() * decr, false, false);
    } else if (mode_poison()) {
        player_set_timed(player, TMD_POISONED, mode_poison(), false, false);
    }
    player->word_recall = 100;
    memorize_view();
    /* The hunter: a hill giant - strong melee AND a boulder it throws
     * from range, so its danger is priced while it is still far away
     * (a pure melee threat prices nothing until it is adjacent, and
     * the borg just rests or stands its ground).  It is already Slowed
     * (level 5, -10 speed): the borg's own Slow landed as it fled, so
     * the borg gains a grid every turn - the corner is reachable, the
     * giant is left permanently behind, and the fleeing state (which
     * skips the heal cascade) never clears. */
    if (mode_hunted()) {
        struct monster *hunter = t_add_monster(cave, loc(27, 12), "hill giant");
        if (!hunter) { printf("SETUPFAIL hunter\n"); return 1; }
        mflag_on(hunter->mflag, MFLAG_AWARE);
        mon_inc_timed(hunter, MON_TMD_SLOW, 100,
                      MON_TMD_FLG_NOMESSAGE | MON_TMD_FLG_NOFAIL);
        update_mon(hunter, cave, true);
        if (!mflag_has(hunter->mflag, MFLAG_VISIBLE)) { printf("SETUPFAIL hunter visible\n"); return 1; }
    }
    if (mode_live()) {
        struct monster *naga = t_add_monster(cave, loc(36, 12), "red naga");
        if (!naga) { printf("SETUPFAIL naga\n"); return 1; }
        mon_inc_timed(naga, MON_TMD_SLEEP, 250,
                      MON_TMD_FLG_NOMESSAGE | MON_TMD_FLG_NOFAIL);
        update_mon(naga, cave, true);
        if (!mflag_has(naga->mflag, MFLAG_VISIBLE)) { printf("SETUPFAIL naga visible\n"); return 1; }
    }
    path_build(savepath, sizeof(savepath), ANGBAND_DIR_SAVE, savename);
    return 0;
}

static int scenario_save(void *state)
{
    if (!savefile_save(savepath)) { printf("SETUPFAIL save\n"); return 1; }
    printf("SAVED %s mode=%s class=%s clevel=%d hp=%d poison=%d recall=%d depth=%d cure=%d\n",
           savepath, mode, player->class->name, player->lev, player->chp,
           player->timed[TMD_POISONED], player->word_recall, player->depth,
           mode_cure());    printf("MAP The saved level: @ = the player, alone on a quiet lit square\n");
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

const char *suite_name = "native-c/recallpoison-661-savegen";
struct test tests[] = {{"save_written", scenario_save}, {NULL, NULL}};
