/* Synthetic savefile generator for diegoami/neo-angband-tracker#662
 * (killpower-662).  Excluded from the source fix; evidence tooling only.
 *
 * Writes the issue's situations as real savefiles: an open lit arena, a
 * Human Warrior wielding a wooden torch, and one awake floating eye one
 * grid east, visible in the save itself.  The eye's true hp is set by
 * the mode before saving:
 *
 *  full  the eye at full health - control; both build variants track
 *        its power correctly.
 *  one   the reported boundary: 1 of the eye's hit points.  The base
 *        commit's tracker rounds the percentage down and then rounds
 *        again on the way back (1/12 becomes 9% and then 0), so the
 *        borg tracks power 0 for a living monster and prices it as
 *        having no health worth attacking (the attack cap is twice the
 *        tracked power).  With the correction the tracked power is 1.
 *  two   2 hp, just above the rounding edge: the base tracks 1, the
 *        correction tracks 2.
 *  zero  control: exactly 0 hp while alive.  The game kills a monster
 *        only below 0 hp (its death test is hp < 0), so 0 is the
 *        faithful reading and both variants agree.
 *
 * Env: SCENARIO_PROFILE (user dir), SCENARIO_MODE
 *      (full|one|two|zero), SCENARIO_SAVE (savefile name, written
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
#include "obj-gear.h"
#include "obj-knowledge.h"
#include "obj-make.h"
#include "obj-pile.h"
#include "obj-util.h"
#include "player.h"
#include "player-birth.h"
#include "player-calcs.h"
#include "player-spell.h"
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

/* The eye stands one grid east of the player, inside the torch light. */
#define EYE_X 21
#define SHOOT_EYE_X 23
#define EYE_Y 12

static char savepath[1024];
static const char *mode;
static int eye_x;
static int eye_y = EYE_Y;

static int mode_hp(void)
{
    if (streq(mode, "full")) return -1;      /* full health */
    if (streq(mode, "one")) return 1;
    if (streq(mode, "two")) return 2;
    if (streq(mode, "zero")) return 0;
    if (streq(mode, "shoot")) return 1;      /* decision: 1-hp eye */
    if (streq(mode, "shoot-full")) return -1;/* decision control */
    if (streq(mode, "cross")) return 1;      /* corridor crossing: 1-hp eye */
    if (streq(mode, "cross-full")) return -1;/* corridor crossing control */
    if (streq(mode, "live-cross")) return 1; /* the crossing, real game loop */
    if (streq(mode, "live-cross-full")) return -1;
    if (streq(mode, "play-cross")) return 1; /* the crossing, for the real game */
    if (streq(mode, "dragon-sleep")) return 1; /* baby blue dragon at 1 hp, asleep */
    if (streq(mode, "dragon-awake")) return 1; /* the same, awake */
    if (streq(mode, "shoot-hp0")) return 0;  /* 9-hp eye at 0 hp: bar 10%, power 0 */
    if (streq(mode, "live-cross-hp0")) return 0;
    return -2;
}

static int mode_cross(const char *m)
{
    return streq(m, "cross") || streq(m, "cross-full")
        || streq(m, "live-cross") || streq(m, "live-cross-full")
        || streq(m, "live-cross-hp0") || streq(m, "play-cross");
}

static int mode_mage(const char *m)
{
    return streq(m, "shoot") || streq(m, "shoot-full") || streq(m, "shoot-hp0")
        || strstr(m, "dragon") || mode_cross(m);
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
    printf("TRACE init ok\n");
    Rand_quick = false; Rand_state_init(662);
    int mage = mode_mage(mode);
    if (!player_make_simple("Human", mage ? "Mage" : "Warrior", "KillPower662")) { printf("SETUPFAIL birth\n"); return 1; }
    term_init(&screen, 198, 66, 256); Term_activate(&screen); angband_term[0] = &screen;
    textui_prefs_init();
    /* An open, lit arena floor (SQUARE_GLOW everywhere, so sight is
     * line-of-sight only and the torch is not the limit) - except the
     * cross modes, which carve the recorded situation: a level-1 mage
     * at depth 5 wants the up staircase at the east end of a corridor
     * lit to x=16 and dark beyond, and the wounded eye sits in a lit
     * pocket beside the corridor - one grid off the path she must
     * pass. */
    cave = t_build_arena(H, W);
    if (mode_cross(mode)) {
        /* Corridor east from the player: lit to x=16, dark beyond - so
         * the borg's motive is exploration, and the wounded eye sits in
         * a lit pocket beside the path, right at its edge. */
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
                square_set_feat(cave, loc(x, y), FEAT_GRANITE);
        for (int x = 10; x <= 22; ++x)
            square_set_feat(cave, loc(x, 12), FEAT_FLOOR);
        for (int x = 13; x <= 18; ++x)
            square_set_feat(cave, loc(x, 13), FEAT_FLOOR);
        square_set_feat(cave, loc(22, 12), FEAT_LESS);
        for (int x = 10; x <= 16; ++x)
            sqinfo_on(square(cave, loc(x, 12))->info, SQUARE_GLOW);
        for (int x = 13; x <= 16; ++x)
            sqinfo_on(square(cave, loc(x, 13))->info, SQUARE_GLOW);
    } else {
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
                sqinfo_on(square(cave, loc(x, y))->info, SQUARE_GLOW);
    }
    printf("TRACE carve start mage=%d\n", mage);
    player->cave = cave_new(H, W);
    if (mode_cross(mode)) {
        eye_x = 16; eye_y = 13;        /* the pocket beside the corridor */
        player_place(cave, player, loc(10, EYE_Y));
    } else {
        eye_x = mage ? SHOOT_EYE_X : EYE_X;
        /* The mage stands three grids west of the eye: in sight, out of
         * melee reach, so the only way to act on it is the ranged
         * attack.  The ledger cases keep the Warrior one grid away. */
        player_place(cave, player, loc(mage ? eye_x - 3 : eye_x - 1, EYE_Y));
    }
    player->depth = player->max_depth = cave->depth = player->cave->depth = 5;
    /* The decision cases keep the recorded level-1 mage; the ledger
     * cases use the level-20 Warrior. */
    if (!mage)
        player_exp_gain(player, player_exp[18] * player->expfact / 100);
    character_dungeon = true;
    struct object *torch = known_item(TV_LIGHT, "Wooden Torch", 1);
    torch->timeout = 4000;
    inven_wield(torch, wield_slot(torch));
    known_item(TV_FOOD, "Ration of Food", 5);
    if (mage) {
        /* The recorded situation: a level-1 mage with her spellbook and
         * the mana to cast the killing shot. */
        known_item(TV_MAGIC_BOOK, "[First Spells]", 1);
        while (player_stat_inc(player, STAT_INT)) {}
        player_learn_all_runes(player);
        calc_inventory(player);
        for (int i = 0; i < player->class->magic.total_spells; ++i)
            if (streq(spell_by_index(player, i)->name, "Magic Missile"))
                spell_learn(i);
    }
    player->upkeep->update |= PU_BONUS | PU_HP | PU_MANA | PU_TORCH | PU_INVEN | PU_UPDATE_VIEW | PU_MONSTERS;
    update_stuff(player);
    player->chp = player->mhp;
    if (mage)
        player->csp = player->msp;
    memorize_view();
    printf("TRACE memorized\n");
    /* The floating eye: stock race (maxhp rolled per instance), awake,
     * and visible in the lit pocket (cross) or the torch light. */
    printf("TRACE pre-eye\n");
    /* The dragon modes: a monster with high max hp at 1 hp (the health
     * bar shows 10%), in place of the eye. */
    struct monster *mon = t_add_monster(cave, loc(eye_x, eye_y),
        strstr(mode, "dragon") ? "baby blue dragon" : "floating eye");
    printf("TRACE eye placed\n");
    if (!mon) { printf("SETUPFAIL monster\n"); return 1; }
    mflag_on(mon->mflag, MFLAG_AWARE);
    update_mon(mon, cave, true);
    if (mon->m_timed[MON_TMD_SLEEP] != 0) { printf("SETUPFAIL eye asleep\n"); return 1; }
    if (!mflag_has(mon->mflag, MFLAG_VISIBLE)) { printf("SETUPFAIL eye visible\n"); return 1; }
    if (mon->maxhp < 3) { printf("SETUPFAIL maxhp=%d\n", mon->maxhp); return 1; }
    /* The hp0 modes: a 9-hp eye, so the 10% bar estimates 0 hp. */
    if (strstr(mode, "hp0")) mon->maxhp = 9;
    /* The mode's true hp, saved into the file. */
    mon->hp = (mode_hp() < 0) ? mon->maxhp : mode_hp();
    if (streq(mode, "dragon-sleep"))
        mon->m_timed[MON_TMD_SLEEP] = 100;
    /* The savefile keeps the RNG state, so a game loaded from it plays
     * the same way every time; play-cross saves the state the real game
     * plays the death from (KP_SAVE_SEED reproduces the sweep). */
    if (streq(mode, "play-cross"))
        Rand_state_init(getenv("KP_SAVE_SEED") ? atoi(getenv("KP_SAVE_SEED")) : 4);
    path_build(savepath, sizeof(savepath), ANGBAND_DIR_SAVE, savename);
    return 0;
}

static int scenario_save(void *state)
{
    struct monster *mon = square_monster(cave, loc(eye_x, eye_y));
    const char *race = mon ? mon->race->name : "?";
    if (!savefile_save(savepath)) { printf("SETUPFAIL save\n"); return 1; }
    printf("SAVED %s mode=%s class=%s clevel=%d hp=%d depth=%d torch=1 player=(%d,%d) monster=%s(%d,%d) maxhp=%d saved_hp=%d\n",
           savepath, mode, player->class->name, player->lev, player->chp, player->depth,
           player->grid.x, player->grid.y,
           race, eye_x, eye_y, mon ? mon->maxhp : -1, mon ? mon->hp : -1);
    printf("MAP The saved level: @ = the player, %c = the floating eye\n", mon ? (char)mon->race->d_char : '?');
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

const char *suite_name = "native-c/killpower-662-savegen";
struct test tests[] = {{"save_written", scenario_save}, {NULL, NULL}};
