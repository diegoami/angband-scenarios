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
#include "player-timed.h"
#include "ui-game.h"
#include "ui-input.h"
#include "ui-term.h"
#include "ui-prefs.h"

/* The production loader (declared here as in the other scenario
 * observers; the fixture target does not get savefile.h). */
bool savefile_load(const char *path, bool cheat_death);

#include "borg/borg-cave.h"
#include "borg/borg-cave-util.h"
#include "borg/borg-danger.h"
#include "borg/borg-flow-kill.h"
#include "borg/borg-fight-attack.h"
#include "borg/borg-magic.h"
#include "borg/borg-think-dungeon-util.h"
#include "borg/borg-flow.h"
#include "borg/borg-flow-stairs.h"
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
static int eye_y = EYE_Y;

static int mode_mage(const char *m)
{
    return streq(m, "shoot") || streq(m, "shoot-full") || streq(m, "shoot-hp0")
        || strstr(m, "dragon");
}

static int mode_live(void)
{
    return streq(mode, "live-cross") || streq(mode, "live-cross-full")
        || streq(mode, "live-cross-hp0") || streq(mode, "play-cross");
}

static int mode_cross(void)
{
    return streq(mode, "cross") || streq(mode, "cross-full") || mode_live();
}

/* The borg's notes since the message count was taken: borg_note() puts
 * them in the game's message buffer, so this is the borg's own account
 * of what it decided ("# Flowing toward ...", "# Fleeing ..."). */
static void print_notes(int before)
{
    int added = messages_num() - before;
    for (int i = added - 1; i >= 0; --i) {
        const char *m = message_str(i);
        if (m && m[0] == '#')
            printf("NOTE %s\n", m);
    }
}

/* Danger as the borg prices it: the whole grid, and the eye's share,
 * on the borg's grid and the next grid east of it. */
static void print_danger(const char *tag, int k)
{
    int x = borg.c.x, y = borg.c.y;
    printf("DANGER %s at=(%d,%d) avoidance=%d here=%d eye_here=%d east=%d eye_east=%d\n",
           tag, x, y, borg.avoidance,
           borg_danger(y, x, 1, true, false),
           borg_danger_one_kill(y, x, 1, k, true, false),
           borg_danger(y, x + 1, 1, true, false),
           borg_danger_one_kill(y, x + 1, 1, k, true, false));
}

/* Live play: the game's messages as they happen, repeats folded. */
static char live_last[256];
static void live_message(game_event_type type, game_event_data *data, void *user)
{
    const char *m = data->message.msg ? data->message.msg : message_str(0);
    if (!m || !*m) return;
    if (streq(m, live_last)) return;
    my_strcpy(live_last, m, sizeof(live_last));
    printf("MSG turn=%ld x=%d hp=%d %s\n", (long)turn, player->grid.x,
           player->chp, m);
}

/* What the health bar shows a player, in hit points: the game draws
 * one star per tenth, at least one, rounded up (ui-display.c). */
static int bar_power(const struct monster *mon)
{
    int pct, stars;
    if (!mon->maxhp) return 0;
    pct = 100L * mon->hp / mon->maxhp;
    stars = (pct < 10) ? 1 : (pct < 90) ? (pct / 10 + 1) : 10;
    return (mon->maxhp * stars * 10) / 100;
}
static int power_ok(const borg_kill *kill, const struct monster *mon)
{
    return kill->power == bar_power(mon) && kill->power >= mon->hp;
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
    if (mode_cross()) {
        eye_x = 16; eye_y = 13;
    } else {
        eye_x = mode_mage(mode) ? SHOOT_EYE_X : EYE_X;
        eye_y = EYE_Y;
    }
    int player_x = 0;
    if (mode_cross())
        player_x = 10;
    else
        player_x = mode_mage(mode) ? eye_x - 3 : eye_x - 1;
    if (!loc_eq(player->grid, loc(player_x, EYE_Y))) { printf("SETUPFAIL player=(%d,%d)\n", player->grid.x, player->grid.y); return 1; }
    if (player->depth != 5) { printf("SETUPFAIL depth=%d\n", player->depth); return 1; }
    printf("MONLIST n=%d\n", cave_monster_max(cave));
    for (int i = 1; i < cave_monster_max(cave); i++) {
        struct monster *m = cave_monster(cave, i);
        if (!m->race) continue;
        printf("MONLIST i=%d race=%s pos=(%d,%d) hp=%d visible=%d\n", i,
               m->race->name, m->grid.x, m->grid.y, m->hp,
               mflag_has(m->mflag, MFLAG_VISIBLE) ? 1 : 0);
    }
    struct monster *mon = square_monster(cave, loc(eye_x, eye_y));
    if (!mon) { printf("SETUPFAIL no eye at (%d,%d)\n", eye_x, eye_y); return 1; }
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

/* Move the player one grid with the production updates, so the game's
 * view, light and monster visibility follow the move. */
static void step_dir(int key)
{
    struct loc d = ddgrid[key - '0'];
    struct loc to = loc(player->grid.x + d.x, player->grid.y + d.y);
    square_set_mon(cave, player->grid, 0);
    player_place(cave, player, to);
    player->upkeep->update |= PU_UPDATE_VIEW | PU_MONSTERS;
    update_stuff(player);
}

static int scenario_kill_power(void *state)
{
    struct monster *mon = square_monster(cave, loc(eye_x, eye_y));
    if (!mon) { printf("SETUPFAIL no eye\n"); return 1; }

    /* The second production pass: the record from the arrival pass is
     * refreshed through borg_update_kill_old. */
    borg_update();

    int k = borg_grids[eye_y][eye_x].kill;
    if (k <= 0) { printf("SETUPFAIL kill_index\n"); return 1; }
    borg_kill *kill = &borg_kills[k];
    if (kill->r_idx != mon->race->ridx) { printf("SETUPFAIL race kill=%s\n", r_info[kill->r_idx].name); return 1; }

    printf("KILLINFO k=%d race=%s maxhp=%d game_hp=%d borg_power=%d injury=%d attack_cap=%d\n",
           k, r_info[kill->r_idx].name, mon->maxhp, mon->hp,
           kill->power, kill->injury, kill->power * 2);

    if (mode_live()) {
        /* The crossing in the real game loop: nothing staged after
         * load.  The borg runs the way autoplay runs it - the game's
         * own command loop with the borg feeding keys through
         * inkey_hack - so the eye takes its turns and gazes at
         * whatever stands next to it. */
        int cmds = 0, cast = 0, para = 0, last_x = -1, last_hp = -1, last_para = -1;
        (void)process_pref_file("pref.prf", false, false); /* digit keymaps: walking */
        cmd_init();
        textui_input_init();
        cmd_get_hook = textui_get_cmd;
        event_add_handler(EVENT_MESSAGE, live_message, NULL);
        player->upkeep->playing = true;
        /* KP_SEED reproduces the seed sweep; leave it unset for the
         * manifest run. */
        Rand_state_init(getenv("KP_SEED") ? atoi(getenv("KP_SEED")) : 4);
        while (!player->is_dead && player->upkeep->playing && player->depth == 5
               && turn < 20000 && cmds < 20000 && mon->race && mon->hp >= 0) {
            cmd_get_hook(CTX_GAME);
            run_game_loop();
            ++cmds;
            if (player->timed[TMD_PARALYZED]) para = 1;
            if (player->grid.x != last_x || player->chp != last_hp
                || player->timed[TMD_PARALYZED] != last_para) {
                printf("LIVE cmd=%d turn=%ld x=%d y=%d hp=%d paralyzed=%d eye_hp=%d\n",
                       cmds, (long)turn, player->grid.x, player->grid.y,
                       player->chp, player->timed[TMD_PARALYZED],
                       square_monster(cave, loc(eye_x, eye_y)) ? mon->hp : -1);
                last_x = player->grid.x; last_hp = player->chp;
                last_para = player->timed[TMD_PARALYZED];
            }
        }
        struct monster *eye = square_monster(cave, loc(eye_x, eye_y));
        cast = (eye == NULL);
        printf("STATE live cmds=%d died=%d killer=%s hp=%d x=%d depth=%d eye_alive=%d\n",
               cmds, player->is_dead ? 1 : 0,
               player->is_dead ? player->died_from : "-", player->chp,
               player->grid.x, player->depth, eye ? 1 : 0);
        printf("OUTCOME died=%d paralyzed=%d eye_killed=%d\n",
               player->is_dead ? 1 : 0, para, cast);
        require(!player->is_dead);
        ok;
    }

    if (mode_cross()) {
        /* The corridor crossing: the recorded situation.  Real
         * per-turn decisions: notice, think, drain the keys; execute
         * only pure movement (the eye takes no turn here - live-cross
         * is the version where it does); a cast ends the run.  On the base commit the wounded eye beside the path
         * is priced at zero, so the borg walks past it into gaze range
         * without firing; with the correction the shot is affordable
         * and the borg casts first. */
        int cast = 0, crossed = 0;
        for (int turn = 1; turn <= 10 && !cast; ++turn) {
            borg_flush();
            memset(&borg.goal, 0, sizeof(borg.goal));
            player->upkeep->new_spells = 0;
            borg_notice(true);
            print_danger("before", k);
            int before = messages_num();
            bool flowed = borg_think();
            print_notes(before);
            keycode_t keys[16];
            int n = 0; keycode_t key;
            while ((key = borg_inkey(true)) != 0 && n < 16) keys[n++] = key;
            printf("TURN %d x=%d flowed=%d keys=%d sequence=", turn,
                   player->grid.x, flowed ? 1 : 0, n);
            for (int i = 0; i < n; ++i) {
                if (keys[i] == ESCAPE) printf("<Escape>");
                else printf("%c", (char)keys[i]);
            }
            putchar('\n');
            for (int i = 0; i < n; ++i)
                if (keys[i] == 'm') cast = 1;
            if (cast) break;
            int moved = 0;
            for (int i = 0; i < n; ++i) {
                keycode_t k = keys[i];
                if (k >= '1' && k <= '9' && k != '5') {
                    step_dir((int)k);
                    moved = 1;
                    break;
                }
            }
            if (!moved) break;
            borg_update();
            if (player->grid.x >= 15) crossed = 1;
        }
        printf("MAP The crossing: @ = the borg, e = the eye pocket, > = the staircase\n");
        for (int y = 10; y <= 14; ++y) {
            char row[64]; int x;
            for (x = 8; x <= 24 && x < 63; ++x) {
                struct loc grid = loc(x, y);
                wchar_t c = f_info[square(cave, grid)->feat].d_char;
                struct monster *m = square_monster(cave, grid);
                if (m) c = m->race->d_char;
                if (loc_eq(grid, player->grid)) c = L'@';
                row[x - 8] = (c > 31 && c < 127) ? (char)c : '?';
            }
            row[x - 8] = 0;
            printf("MAPROW %s\n", row);
        }
        printf("MAPEND\n");
        printf("STATE crossed=%d cast=%d x=%d eye_hp=%d\n",
               crossed, cast, player->grid.x, mon->hp);
        printf("OUTCOME crossed=%d cast=%d x=%d\n", crossed, cast, player->grid.x);
        /* Corrected contract: the borg casts the killing shot before
         * crossing the eye's grid - on the base commit the shot is
         * priced at zero damage and she walks past instead. */
        require(cast == 1);
        ok;
    }

    if (mode_mage(mode)) {
        /* The decision case: the production attack chooser, acting mode.
         * The eye stands three grids east, out of melee reach; the only
         * way to act on it is the ranged attack.  On the base commit the
         * tracked power is 0, the damage cap is 0, and the chooser finds
         * nothing worth casting; with the correction the shot has a
         * price and the borg fires. */
        printf("STATE2 mana=%d study=%d scary=%d kill_when=%d dist=%d power=%d awake=%d book=%d\n",
               player->csp, borg.trait[BI_ISSTUDY] ? 1 : 0,
               borg.mon.scary ? 1 : 0, borg_timer(kill->when),
               distance(borg.c, kill->pos), kill->power, kill->awake,
               borg.book_idx[0]);
        print_danger("shoot", k);
        /* The sleeping-monster test in the bolt scorer compares the
         * danger on the monster's own grid with half the avoidance. */
        printf("SLEEPCHECK race=%s maxhp=%d game_hp=%d game_sleep=%d borg_awake=%d power=%d danger_at_monster=%d half_avoidance=%d\n",
               r_info[kill->r_idx].name, mon->maxhp, mon->hp,
               mon->m_timed[MON_TMD_SLEEP], kill->awake ? 1 : 0, kill->power,
               borg_danger_one_kill(kill->pos.y, kill->pos.x, 1, k, true, false),
               borg.avoidance / 2);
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
        printf("STATE power_ok=%d borg_power=%d bar_power=%d game_hp=%d acted=%d cast_spell=%d\n",
               power_ok(kill, mon), kill->power, bar_power(mon), mon->hp,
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
    printf("STATE power_ok=%d borg_power=%d bar_power=%d game_hp=%d\n",
           power_ok(kill, mon), kill->power, bar_power(mon), mon->hp);
    printf("OUTCOME power_ok=%d borg_power=%d\n", power_ok(kill, mon), kill->power);
    /* Corrected contract: on both tracking paths the tracked power is
     * what the health bar shows, and never below the true hp. */
    require(power_ok(kill, mon) == 1);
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
