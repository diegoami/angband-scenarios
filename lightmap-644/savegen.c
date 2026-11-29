/* Synthetic savefile generator for diegoami/neo-angband-tracker#644
 * (lightmap-644).  Excluded from the source fix; evidence tooling only.
 *
 * Writes the issue's situations as real savefiles: a dark one-grid-wide
 * dead-end corridor (no glow anywhere, so the torch is the only light),
 * a Human Warrior who walked the corridor to its end and back (so the
 * game's memory of the level covers the corridor's last floor), wielding
 * a wooden torch, with one awake soldier ant:
 *
 *  retreat  the ant holds the corridor's last floor, two grids east of
 *           the player, in the dark outside the torch's real light.
 *           saveplay.c steps the player one grid east (the ant becomes
 *           visible and is noted), then back west: on the next
 *           borg_update() the base commit's light map still marks the
 *           ant's grid lit, the record is judged viewable and is
 *           deleted as one that "did not really move" - the borg
 *           forgets a monster waiting just outside its light.  With the
 *           correction the grid is dark, the record is not viewable,
 *           and it is kept.
 *  worm     as retreat, but the corridor's last floor is held by a
 *           white worm mass (slow, random-mover: the lingering hunter).
 *  lure     a level 1 Human Druid with a whip, played by saveplay.c
 *           through borg_think().  The borg came down the up staircase east
 *           of the corridor and walked west into the room; the level
 *           memory covers the corridor, the room and the staircase.
 *           A kobold lurks in the dark of the west room - a scary guy
 *           for a character of its level, and the reason the borg is going
 *           back east to the stairs - and a white worm mass spawned on
 *           the corridor's middle grid, two grids east, in the dark:
 *           after the dances (glimpse the kobold, retreat, glimpse the
 *           worms, retreat) the base borg forgets the worm, keeps only
 *           the kobold's fear, and walks east toward the stairs
 *           straight past the breeding mass; the corrected borg keeps
 *           both records, prices the worm against its 12 HP, and
 *           leaves the level by recall instead.
 *  stay     control: the ant stands one grid east, inside the real
 *           light, visible in the save itself.
 *
 * Env: SCENARIO_PROFILE (user dir), SCENARIO_MODE
 *      (retreat|worm|lure|stay), SCENARIO_SAVE (savefile name, written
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
#include "obj-tval.h"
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

/* The level by mode.  retreat/stay/worm: floor on row 12 from x=1 to
 * x=12 (dead end).  lure: the corridor runs east from the player (x=10)
 * to an up staircase (x=14), and west of the player a small room holds
 * a kobold - so what the borg wants (the way back up, away from the
 * scary guy) lies beyond the monster. */
#define CORR_Y 12
#define CORR_X0 1
#define CORR_X1 12
#define LURE_X0 10
#define LURE_X1 13
#define LURE_STAIR_Y 12
#define LURE_STAIR_X 14
#define LURE_ROOM_X0 5
#define LURE_ROOM_X1 9
#define LURE_ROOM_Y0 11
#define LURE_ROOM_Y1 13
#define LURE_KOBOLD_X 7
#define LURE_KOBOLD_Y 12

/* The bounce level: '@' the player, '1' the worm, '<' the way up. */
#define BOUNCE_MAP "#################/#...............#/#.#############.#/#@......1......<#"
#define PLAY_SAVE_SEED "1"

static char savepath[1024];
static const char *mode;
static int ant_x;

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


/* arena: the level from LM_MAP (rows split by '/': '#' granite, '.'
 * floor, '<' '>' stairs, '@' the player, '1'..'9' the races LM_MON1..9),
 * memorized whole; LM_CLASS, LM_CLEVEL, LM_DEPTH, LM_ITEMS
 * ("Name:count,..." of potions/scrolls/flasks), LM_SLEEP (1: asleep). */
static const char *env_or(const char *k, const char *d)
{
    const char *v = getenv(k);
    return v ? v : d;
}

static int arena_kind(const char *name, int *tval)
{
    static const int tvals[] = {TV_POTION, TV_SCROLL, TV_FLASK, TV_FOOD, TV_STAFF, TV_WAND, TV_ROD};
    for (size_t i = 0; i < sizeof(tvals) / sizeof(tvals[0]); i++)
        if (lookup_sval(tvals[i], name) >= 0) { *tval = tvals[i]; return lookup_sval(tvals[i], name); }
    return -1;
}

static int arena_setup(void)
{
    char map[2048];
    my_strcpy(map, env_or("LM_MAP", "#####/#@.1#/#####"), sizeof(map));
    char *rows[64]; int nrows = 0;
    for (char *r = strtok(map, "/"); r && nrows < 64; r = strtok(NULL, "/")) rows[nrows++] = r;
    int h = nrows + 2, w = 0;
    for (int i = 0; i < nrows; i++) if ((int)strlen(rows[i]) + 2 > w) w = strlen(rows[i]) + 2;
    if (!player_make_simple("Human", env_or("LM_CLASS", "Warrior"), "LightMap644")) { printf("SETUPFAIL birth\n"); return 1; }
    term_init(&screen, 198, 66, 256); Term_activate(&screen); angband_term[0] = &screen;
    textui_prefs_init();
    cave = t_build_arena(h, w);
    struct loc start = loc(1, 1);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            char c = (y >= 1 && y <= nrows && x >= 1 && x <= (int)strlen(rows[y - 1])) ? rows[y - 1][x - 1] : '#';
            int feat = c == '#' ? FEAT_GRANITE : c == '<' ? FEAT_LESS : c == '>' ? FEAT_MORE : FEAT_FLOOR;
            square_set_feat(cave, loc(x, y), feat);
            if (feat != FEAT_GRANITE && atoi(env_or("LM_GLOW", "0")))
                sqinfo_on(square(cave, loc(x, y))->info, SQUARE_GLOW);
            if (c == '@') start = loc(x, y);
        }
    player->cave = cave_new(h, w);
    int depth = atoi(env_or("LM_DEPTH", "5"));
    player->depth = player->max_depth = cave->depth = player->cave->depth = depth;
    int clevel = atoi(env_or("LM_CLEVEL", "1"));
    if (clevel > 1) player_exp_gain(player, player_exp[clevel - 2] * player->expfact / 100);
    character_dungeon = true;
    struct object *torch = known_item(TV_LIGHT, "Wooden Torch", 1);
    torch->timeout = 4000;
    inven_wield(torch, wield_slot(torch));
    char items[1024];
    my_strcpy(items, env_or("LM_ITEMS", ""), sizeof(items));
    for (char *it = strtok(items, ","); it; it = strtok(NULL, ",")) {
        char *colon = strchr(it, ':');
        int n = 1, tval;
        if (colon) { *colon = 0; n = atoi(colon + 1); }
        if (arena_kind(it, &tval) < 0) { printf("SETUPFAIL item %s\n", it); return 1; }
        if (n > 0) known_item(tval, it, n);
    }
    player->upkeep->update |= PU_BONUS | PU_HP | PU_TORCH | PU_INVEN | PU_UPDATE_VIEW | PU_MONSTERS;
    update_stuff(player);
    player_place(cave, player, start);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            square_memorize(cave, loc(x, y));
    player->upkeep->update |= PU_UPDATE_VIEW | PU_MONSTERS;
    update_stuff(player);
    player->chp = player->mhp;
    bool asleep = atoi(env_or("LM_SLEEP", "0"));
    for (int y = 1; y <= nrows; ++y)
        for (int x = 1; x <= (int)strlen(rows[y - 1]); ++x) {
            char c = rows[y - 1][x - 1];
            if (c < '1' || c > '9') continue;
            char key[16]; strnfmt(key, sizeof(key), "LM_MON%c", c);
            const char *race = getenv(key);
            if (!race) { printf("SETUPFAIL no %s\n", key); return 1; }
            struct monster *mon = t_add_monster(cave, loc(x, y), race);
            if (!mon) { printf("SETUPFAIL monster %s\n", race); return 1; }
            if (asleep) {
                mon->m_timed[MON_TMD_SLEEP] = 200;
            } else {
                mflag_on(mon->mflag, MFLAG_AWARE);
                mon->m_timed[MON_TMD_SLEEP] = 0;
            }
            update_mon(mon, cave, true);
        }
    return 0;
}

int setup_tests(void **state)
{
    const char *profile  = getenv("SCENARIO_PROFILE");
    const char *savename = getenv("SCENARIO_SAVE");
    mode = getenv("SCENARIO_MODE");
    if (!profile || !savename || !mode) return 1;
    /* live-<mode>: the same save, played in the real game loop;
     * play-<mode>: the same, reseeded before saving (LM_SAVE_SEED) so
     * that a real Angband loading it plays the recorded game. */
    if (!strncmp(mode, "live-", 5)) mode += 5;
    if (!strncmp(mode, "play-", 5)) {
        mode += 5;
        setenv("LM_SAVE_SEED", PLAY_SAVE_SEED, 0);
    }
    /* bounce: a level 1 Warrior with a torch at depth 5 (too deep: the borg
     * climbs), a dark one-grid corridor east to the up staircase and a
     * longer bypass above it, and an awake green worm mass (a slow
     * breeder) in the corridor.  bounce-lit: the same with every floor
     * grid lit, so the worm stays in view two grids away. */
    if (streq(mode, "bounce") || streq(mode, "bounce-lit")) {
        setenv("LM_MAP", BOUNCE_MAP, 0);
        setenv("LM_MON1", "Green worm mass", 0);
        setenv("LM_CLASS", "Warrior", 0);
        setenv("LM_GLOW", streq(mode, "bounce-lit") ? "1" : "0", 0);
        mode = "arena";
    }
    bool weak = streq(mode, "lure");
    set_file_paths();
    string_free(ANGBAND_DIR_USER); ANGBAND_DIR_USER = string_make(profile);
    string_free(ANGBAND_DIR_SAVE); ANGBAND_DIR_SAVE = string_make(format("%s/save", profile));
    string_free(ANGBAND_DIR_PANIC); ANGBAND_DIR_PANIC = string_make(format("%s/panic", profile));
    string_free(ANGBAND_DIR_SCORES); ANGBAND_DIR_SCORES = string_make(format("%s/scores", profile));
    string_free(ANGBAND_DIR_ARCHIVE); ANGBAND_DIR_ARCHIVE = string_make(format("%s/archive", profile));
    if (!init_angband()) { printf("SETUPFAIL init\n"); return 1; }
    create_needed_dirs();
    Rand_quick = false; Rand_state_init(644);
    if (streq(mode, "arena")) {
        if (arena_setup()) return 1;
        path_build(savepath, sizeof(savepath), ANGBAND_DIR_SAVE, savename);
        return 0;
    }
    /* The lure save is played by a level 1 Human Druid with a whip: too
     * weak to out-damage a breeding white worm mass.  The other saves
     * keep the level 20 Warrior of the in-memory fixture. */
    if (!player_make_simple("Human", weak ? "Druid" : "Warrior", "LightMap644")) { printf("SETUPFAIL birth\n"); return 1; }
    term_init(&screen, 198, 66, 256); Term_activate(&screen); angband_term[0] = &screen;
    textui_prefs_init();
    cave = t_build_arena(H, W);
    /* A dark corridor (no SQUARE_GLOW anywhere); the lure corridor runs
     * east from the player to the up staircase, and west of the player
     * a small room opens onto it. */
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            bool floor_grid = streq(mode, "lure")
                ? ((y == LURE_STAIR_Y && x >= LURE_X0 && x <= LURE_X1)
                   || (y >= LURE_ROOM_Y0 && y <= LURE_ROOM_Y1
                       && x >= LURE_ROOM_X0 && x <= LURE_ROOM_X1))
                : (y == CORR_Y && x >= CORR_X0 && x <= CORR_X1);
            square_set_feat(cave, loc(x, y), floor_grid ? FEAT_FLOOR : FEAT_GRANITE);
        }
    if (streq(mode, "lure"))
        square_set_feat(cave, loc(LURE_STAIR_X, LURE_STAIR_Y), FEAT_LESS);
    player->cave = cave_new(H, W);
    player->depth = player->max_depth = cave->depth = player->cave->depth = 5;
    if (!weak)
        player_exp_gain(player, player_exp[18] * player->expfact / 100);
    character_dungeon = true;
    struct object *torch = known_item(TV_LIGHT, "Wooden Torch", 1);
    torch->timeout = 4000;
    inven_wield(torch, wield_slot(torch));
    if (weak) {
        struct object *whip = known_item(TV_HAFTED, "Whip", 1);
        inven_wield(whip, wield_slot(whip));
    }
    known_item(TV_FOOD, "Ration of Food", 5);
    if (weak) {
        /* The druid carries no spellbook: nothing to study, nothing to
         * cast, so the borg's attention goes straight to what its level
         * memory offers - the way back up, east of the corridor. */
        struct object *books[16];
        int nbooks = 0;
        for (struct object *obj = player->gear; obj; obj = obj->next) {
            if (tval_is_book_k(obj->kind) && nbooks < 16)
                books[nbooks++] = obj;
        }
        for (int i = 0; i < nbooks; i++) {
            bool none_left = false;
            struct object *book = gear_object_for_use(
                player, books[i], books[i]->number, false, &none_left);
            object_delete(NULL, NULL, &book);
        }
    }
    /* Compute the torch's radius once (and the HPs), then walk. */
    player->upkeep->update |= PU_BONUS | PU_HP | PU_TORCH | PU_INVEN | PU_UPDATE_VIEW | PU_MONSTERS;
    update_stuff(player);
    /* The player walked the corridor: stand on every lit step of it (so
     * the whole floor and, in lure mode, the staircase are memorized),
     * then walk back west. */
    {
        /* loc() takes (x, y).  The player came down the up staircase in
         * the east (14, 12), walked the corridor west into the room to
         * its west edge, and turned back east to (10, 12): every stand
         * memorizes its lit ring, so the corridor, the room and the
         * staircase are all in the level memory.  The kobold and the
         * worm mass are placed only after this walk - in the meantime,
         * as it were. */
        int walk_lure[][2] = {
            {14, CORR_Y}, {13, CORR_Y}, {12, CORR_Y}, {11, CORR_Y},
            {10, CORR_Y}, {9, CORR_Y}, {8, CORR_Y}, {7, CORR_Y},
            {6, CORR_Y}, {7, CORR_Y}, {8, CORR_Y}, {9, CORR_Y},
            {10, CORR_Y}
        };
        int walk_flat[][2] = {{11, CORR_Y}, {10, CORR_Y}};
        int (*walk)[2] = streq(mode, "lure") ? walk_lure : walk_flat;
        size_t nwalk = streq(mode, "lure")
            ? sizeof(walk_lure) / sizeof(walk_lure[0])
            : sizeof(walk_flat) / sizeof(walk_flat[0]);
        for (size_t i = 0; i < nwalk; i++) {
            square_set_mon(cave, player->grid, 0);
            player_place(cave, player, loc(walk[i][0], walk[i][1]));
            player->upkeep->update |= PU_UPDATE_VIEW | PU_MONSTERS;
            update_stuff(player);
            memorize_view();
        }
    }
    player->chp = player->mhp;
    /* The monster, awake: retreat/stay a soldier ant (on the corridor's
     * last floor, or one grid east of the player for the control); lure
     * and worm a white worm mass holding the dark grid two grids east
     * of the player (the lure's mid-corridor corner, the retreat/worm's
     * last floor) - slow, random-moving, breeding, poison: the
     * lingering hunter, spawned after the player walked past, and a
     * real threat to the level 1 Druid with a whip that plays the lure
     * save. */
    ant_x = streq(mode, "stay") ? 11 : 12;
    const char *race;
    if (streq(mode, "lure") || streq(mode, "worm"))
        race = getenv("LM_RACE") ? getenv("LM_RACE") : "White worm mass";
    else
        race = "Soldier ant";
    struct monster *mon = t_add_monster(cave, loc(ant_x, CORR_Y), race);
    if (!mon) { printf("SETUPFAIL monster\n"); return 1; }
    mflag_on(mon->mflag, MFLAG_AWARE);
    update_mon(mon, cave, true);
    if (rf_has(mon->race->flags, RF_NEVER_MOVE)) { printf("SETUPFAIL %s never moves\n", race); return 1; }
    if (mon->m_timed[MON_TMD_SLEEP] != 0) { printf("SETUPFAIL monster asleep\n"); return 1; }
    if (mflag_has(mon->mflag, MFLAG_VISIBLE) != (ant_x == 11)) {
        printf("SETUPFAIL ant visible=%d expected=%d\n",
               mflag_has(mon->mflag, MFLAG_VISIBLE) ? 1 : 0, ant_x == 11 ? 1 : 0);
        return 1;
    }
    if (streq(mode, "lure")) {
        /* The kobold in the west room: awake, mobile, three grids west
         * of the player and dark.  It is in the borg's scary-guy list
         * (BI_CLEVEL <= 8), so once the borg has seen it the borg
         * flees the level - back east, to the up staircase. */
        struct monster *kob =
            t_add_monster(cave, loc(LURE_KOBOLD_X, LURE_KOBOLD_Y), "Kobold");
        if (!kob) { printf("SETUPFAIL kobold\n"); return 1; }
        mflag_on(kob->mflag, MFLAG_AWARE);
        update_mon(kob, cave, true);
        if (rf_has(kob->race->flags, RF_NEVER_MOVE)) { printf("SETUPFAIL kobold never moves\n"); return 1; }
        if (kob->m_timed[MON_TMD_SLEEP] != 0) { printf("SETUPFAIL kobold asleep\n"); return 1; }
        if (mflag_has(kob->mflag, MFLAG_VISIBLE)) { printf("SETUPFAIL kobold visible\n"); return 1; }
    }
    path_build(savepath, sizeof(savepath), ANGBAND_DIR_SAVE, savename);
    return 0;
}

static int scenario_save(void *state)
{
    struct monster *mon = square_monster(cave, loc(ant_x, CORR_Y));
    const char *race = mon ? mon->race->name : "?";
    /* The save carries the RNG state: LM_SAVE_SEED picks the game a
     * real Angband plays from it. */
    if (getenv("LM_SAVE_SEED")) Rand_state_init(atoi(getenv("LM_SAVE_SEED")));
    if (!savefile_save(savepath)) { printf("SETUPFAIL save\n"); return 1; }
    printf("SAVED %s mode=%s class=%s clevel=%d hp=%d depth=%d torch=1 corridor=%d..%d,%d player=(%d,%d) monster=%s(%d,%d)\n",
           savepath, mode, player->class->name, player->lev, player->chp, player->depth,
           CORR_X0, CORR_X1, CORR_Y, player->grid.x, player->grid.y,
           race, ant_x, CORR_Y);
    printf("MAP The saved level: @ = the player, %c = the monster\n", mon ? (char)mon->race->d_char : '?');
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

const char *suite_name = "native-c/lightmap-644-savegen";
struct test tests[] = {{"save_written", scenario_save}, {NULL, NULL}};
