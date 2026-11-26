/* Synthetic savefile player for diegoami/neo-angband-tracker#662
 * (killpower-662).  Excluded from the source fix; evidence tooling only.
 *
 * Loads the savefile written by savegen.c through the production loader
 * (savefile_load + on_new_level + the view/monster updates), activates
 * the borg, and runs its real per-turn observation passes
 * (borg_update()).  The save carries a floating eye one grid east whose
 * hp was set by the mode; the first pass creates the borg's kill record
 * (borg_update_kill_new) and the second refreshes it
 * (borg_update_kill_old) - both are the paths that rounded the true hp
 * through a percentage and back, scoring 1 hp as 0 tracked power on the
 * base commit.
 *
 * Modes (the save carries the matching hp):
 *  full  control: the eye at full health; both variants track it
 *        correctly and the raw logs are identical.
 *  one   the 1-hp boundary: the base tracks power 0 for a living
 *        monster (attack cap 0); the correction tracks 1 (cap 2).
 *  two   2 hp: the base tracks 1; the correction tracks 2 (cap 4).
 *  zero  control: exactly 0 hp while alive - the game kills only below
 *        0, so 0 is faithful and both variants agree (identical logs).
 *
 * Env: SCENARIO_PROFILE (user dir with borg.txt), SCENARIO_MODE
 *      (full|one|two|zero), SCENARIO_SAVE (savefile name inside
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
#include "player-spell.h"
#include "player-util.h"
#include "ui-input.h"
#include "ui-term.h"
#include "ui-prefs.h"

/* The production loader (declared here as in the other scenario
 * observers; the fixture target does not get savefile.h). */
bool savefile_load(const char *path, bool cheat_death);

#include "borg/borg-cave.h"
#include "borg/borg-cave-util.h"
#include "borg/borg-flow-kill.h"
#include "borg/borg-fight-attack.h"
#include "borg/borg-magic.h"
#include "borg/borg-think.h"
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
#define EYE_X 21
#define SHOOT_EYE_X 23
#define EYE_Y 12

static char savepath[1024];
static const char *mode;
static int eye_x;

static int mode_mage(const char *m)
{
    return streq(m, "shoot") || streq(m, "shoot-full");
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
    term_init(&screen, 198, 66, 256); Term_activate(&screen); angband_term[0] = &screen;
    textui_prefs_init();
    path_build(savepath, sizeof(savepath), ANGBAND_DIR_SAVE, savename);
    if (!savefile_load(savepath, false)) { printf("SETUPFAIL load\n"); return 1; }
    require(character_dungeon);
    /* Production post-load setup (the game's own sequence after loading). */
    on_new_level();
    player->upkeep->update |= PU_UPDATE_VIEW | PU_MONSTERS;
    update_stuff(player);
    /* Sanity: the loaded state. */
    eye_x = mode_mage(mode) ? SHOOT_EYE_X : EYE_X;
    if (!loc_eq(player->grid, loc(eye_x - 1, EYE_Y))) { printf("SETUPFAIL player=(%d,%d)\n", player->grid.x, player->grid.y); return 1; }
    if (player->depth != 5) { printf("SETUPFAIL depth=%d\n", player->depth); return 1; }
    struct monster *mon = square_monster(cave, loc(eye_x, EYE_Y));
    if (!mon) { printf("SETUPFAIL no eye\n"); return 1; }
    if (!mflag_has(mon->mflag, MFLAG_VISIBLE)) { printf("SETUPFAIL eye not visible\n"); return 1; }
    printf("LOADED mode=%s save=%s class=%s clevel=%d hp=%d/%d depth=%d player=(%d,%d)\n",
           mode, savename, player->class->name, player->lev, player->chp, player->mhp,
           player->depth, player->grid.x, player->grid.y);
    for (int i = 1; i < cave_monster_max(cave); i++) {
        struct monster *m = cave_monster(cave, i);
        if (!m->race) continue;
        printf("MON i=%d race=%s pos=(%d,%d) visible=%d aware=%d maxhp=%d hp=%d\n", i,
               m->race->name, m->grid.x, m->grid.y,
               mflag_has(m->mflag, MFLAG_VISIBLE) ? 1 : 0,
               mflag_has(m->mflag, MFLAG_AWARE) ? 1 : 0,
               m->maxhp, m->hp);
    }
    /* The borg's real activation path: borg_init reads borg.txt from the
     * user dir, and the first borg_update() is the arrival pass (new
     * level reset, then the map scan, the view and the monster
     * tracking). */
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

static int scenario_kill_power(void *state)
{
    struct monster *mon = square_monster(cave, loc(eye_x, EYE_Y));
    if (!mon) { printf("SETUPFAIL no eye\n"); return 1; }

    /* The second production pass: the record from the arrival pass is
     * refreshed through borg_update_kill_old. */
    borg_update();

    int k = borg_grids[EYE_Y][eye_x].kill;
    if (k <= 0) { printf("SETUPFAIL kill_index\n"); return 1; }
    borg_kill *kill = &borg_kills[k];
    if (kill->r_idx != mon->race->ridx) { printf("SETUPFAIL race kill=%s\n", r_info[kill->r_idx].name); return 1; }

    printf("KILLINFO k=%d race=%s maxhp=%d game_hp=%d borg_power=%d injury=%d attack_cap=%d\n",
           k, r_info[kill->r_idx].name, mon->maxhp, mon->hp,
           kill->power, kill->injury, kill->power * 2);

    if (mode_mage(mode)) {
        /* The decision case: the production attack chooser, acting mode.
         * The eye stands three grids east, out of melee reach; the only
         * way to act on it is the ranged attack.  On the base commit the
         * tracked power is 0, the damage cap is 0, and the chooser finds
         * nothing worth casting; with the correction the shot has a
         * price and the borg fires. */
        keycode_t keys[64];
        bool acted = borg_attack(false);
        int len = 0; keycode_t key;
        while ((key = borg_inkey(true)) != 0 && len < 64) keys[len++] = key;
        printf("DECISION acted=%d keys=%d sequence=", acted ? 1 : 0, len);
        for (int i = 0; i < len; ++i) {
            if (keys[i] == ESCAPE) printf("<Escape>");
            else if (keys[i] == '\n' || keys[i] == '\r') printf("<Enter>");
            else printf("%c", (char)keys[i]);
        }
        putchar('\n');
        int cast = 0;
        for (int i = 0; i < len; ++i)
            if (keys[i] == 'm')
                cast = 1;
        printf("STATE power_ok=%d borg_power=%d game_hp=%d acted=%d cast_spell=%d\n",
               (kill->power == mon->hp) ? 1 : 0, kill->power, mon->hp,
               acted ? 1 : 0, cast);
        printf("OUTCOME acted=%d cast_spell=%d\n", acted ? 1 : 0, cast);
        /* Corrected contract: the borg casts the killing shot it can
         * afford - on the base commit the shot is priced at zero
         * damage and never fires. */
        require(cast == 1);
        ok;
    }
    printf("MAP After the tracking passes: @ = the Borg, o = the floating eye\n");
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
    printf("STATE power_ok=%d borg_power=%d game_hp=%d\n",
           (kill->power == mon->hp) ? 1 : 0, kill->power, mon->hp);
    int power_ok = (kill->power == mon->hp) ? 1 : 0;
    printf("OUTCOME power_ok=%d borg_power=%d\n", power_ok, kill->power);
    /* Corrected contract: the tracked power equals the living monster's
     * true hp on both tracking paths. */
    require(power_ok == 1);
    ok;
}

int teardown_tests(void *state)
{
    borg_update_entrypoint(false);
    textui_prefs_free();
    cleanup_angband(); term_nuke(&screen); angband_term[0] = NULL; return 0;
}

const char *suite_name = "native-c/killpower-662-saveplay";
struct test tests[] = {{"kill_power_matches_hp", scenario_kill_power}, {NULL, NULL}};
