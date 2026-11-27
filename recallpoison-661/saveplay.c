/* Scenario saveplay for issue #661 (recallpoison-661).
 *
 * Loads the staged savefile through the production loader and replays
 * the decision the recorded death turned on: a poisoned borg fleeing
 * the level with a Recall already counting down, on a quiet square.
 * While fleeing, borg_caution() skips the standing heal cascade and
 * reaches the rest-for-Recall branch - on the original commit that
 * branch never compares the pending poison damage (one point per world
 * turn, the timer decaying by adj_con_fix(CON) + 1 per turn, lift-off
 * after player->word_recall turns) with the current HP, so the borg
 * rests ('R 500') and the poison kills it before lift-off.  The
 * corrected borg refuses the rest and spends the turn curing ('q') or
 * moving on.
 *
 * The fleeing goal is staged after the arrival update: the arrival
 * pass is the game's new-level reset and wipes goal flags.
 */
#include "unit-test.h"
#include "test-utils.h"
#include "cave.h"
#include "game-world.h"
#include "init.h"
#include "message.h"
#include "monster.h"
#include "mon-move.h"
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
#include "ui-game.h"
#include "ui-input.h"
#include "ui-menu.h"
#include "ui-term.h"
#include "ui-prefs.h"
#include "savefile.h"
#include "borg/borg-cave.h"
#include "borg/borg-cave-util.h"
#include "borg/borg-cave-view.h"
#include "borg/borg-caution.h"
#include "borg/borg-flow-stairs.h"
#include "borg/borg-init.h"
#include "borg/borg-inventory.h"
#include "borg/borg-io.h"
#include "borg/borg-item.h"
#include "borg/borg-think.h"
#include "borg/borg-trait.h"
#include "borg/borg-update.h"
#include "borg/borg.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static term screen;
static char savepath[1024];
static const char *mode;

/* Move the player one grid with the production updates, so the game's
 * view and monster visibility follow the move (the way the borg's
 * queued movement executes in play). */
static void step_dir(int key)
{
    struct loc d = ddgrid[key - '0'];
    struct loc to = loc(player->grid.x + d.x, player->grid.y + d.y);
    square_set_mon(cave, player->grid, 0);
    player_place(cave, player, to);
    player->upkeep->update |= PU_UPDATE_VIEW | PU_MONSTERS;
    update_stuff(player);
}

/* Live play: print the game's messages as they happen (the message
 * buffer wraps long before Recall lifts off).  The borg's own notes
 * ("# ...") are kept only where they name the decision; consecutive
 * repeats are folded. */
static char live_last[256];
static void live_message(game_event_type type, game_event_data *data, void *user)
{
    /* borg_note() stores its note and signals with no text. */
    const char *m = data->message.msg ? data->message.msg : message_str(0);
    if (!m || !*m) return;
    if (m[0] == '#' && !strstr(m, "Resting for Recall") && !strstr(m, "Curing")
        && !strstr(m, "Fleeing (") && !strstr(m, "Healing"))
        return;
    if (streq(m, live_last)) return;
    my_strcpy(live_last, m, sizeof(live_last));
    printf("MSG turn=%ld hp=%d %s\n", (long)turn, player->chp, m);
}

static int mode_live(void)
{
    return streq(mode, "live-cure") || streq(mode, "live-survivable");
}

static int mode_lethal(void)
{
    return streq(mode, "lethal-cure") || streq(mode, "lethal-no-cure")
        || streq(mode, "hunted") || streq(mode, "boundary");
}
static int mode_cure_expected(void)
{
    return streq(mode, "lethal-cure") || streq(mode, "boundary")
        || streq(mode, "survivable") || streq(mode, "unpoisoned");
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
    /* Production post-load setup (the game's own sequence). */
    on_new_level();
    player->upkeep->update |= PU_UPDATE_VIEW | PU_MONSTERS;
    update_stuff(player);
    /* Sanity: the loaded state is the staged one. */
    if (player->depth != 5) { printf("SETUPFAIL depth=%d\n", player->depth); return 1; }
    if (!loc_eq(player->grid, loc(20, 12))) { printf("SETUPFAIL player=(%d,%d)\n", player->grid.x, player->grid.y); return 1; }
    if (player->word_recall != 100) { printf("SETUPFAIL recall=%d\n", player->word_recall); return 1; }
    struct monster *hunter = square_monster(cave, loc(27, 12));
    if (streq(mode, "hunted")) {
        if (!hunter || !strstr(hunter->race->name, "hill giant")) { printf("SETUPFAIL hunter\n"); return 1; }
        if (!mflag_has(hunter->mflag, MFLAG_VISIBLE)) { printf("SETUPFAIL hunter visible\n"); return 1; }
    } else if (hunter) { printf("SETUPFAIL stray hunter\n"); return 1; }
    if (mode_live()) {
        struct monster *naga = square_monster(cave, loc(36, 12));
        if (!naga || !streq(naga->race->name, "red naga")) { printf("SETUPFAIL naga\n"); return 1; }
    }
    printf("LOADED mode=%s hp=%d/%d poison=%d recall=%d depth=%d\n",
           mode, player->chp, player->mhp, player->timed[TMD_POISONED],
           player->word_recall, player->depth);
    /* The borg's real activation path. */
    borg_rand_local = 1000; borg_init();
    if (borg_init_failure || borg_cfg[BORG_CHEAT_DEATH] || OPT(player, cheat_live)) { printf("SETUPFAIL borg\n"); return 1; }
    borg.c = player->grid;
    borg.status.active = true;
    borg.ready_morgoth = 0;
    borg.time.level = borg.time.town = borg.time.now;
    borg_do_spell = true;
    borg_equipment(); borg_inventory(); borg_notice(true);
    borg_alloc_detection();
    borg.avoidance = player->chp;
    /* The arrival pass (new-level reset); it populates
     * borg.goal.recalling from player->word_recall. */
    borg_update();
    borg_update_entrypoint(true);
    return 0;
}

static int scenario_recall_wait(void *state)
{
    keycode_t keys[64];
    if (!borg.goal.recalling) { printf("SETUPFAIL recalling=%d\n", borg.goal.recalling); return 1; }

    if (mode_live()) {
        /* The live game: nothing staged after load.  The borg runs
         * the way autoplay runs it - the game's own command loop
         * (play_game: cmd_get_hook, then run_game_loop) with the borg
         * feeding the keys through inkey_hack.  Poison, regeneration
         * and the Recall countdown follow the engine's world ticks. */
        int start_depth = player->depth, cmds = 0;
        int last_hp = -1, last_pois = -1, last_rec = -1;
        (void)process_pref_file("pref.prf", false, false); /* digit keymaps: walking */
        cmd_init();             /* the key-to-command table */
        textui_input_init();    /* the input hooks */
        cmd_get_hook = textui_get_cmd;
        event_add_handler(EVENT_MESSAGE, live_message, NULL);
        player->upkeep->playing = true;
        Rand_state_init(6611);
        while (!player->is_dead && player->upkeep->playing
               && player->depth == start_depth && turn < 3000 && cmds < 100000) {
            cmd_get_hook(CTX_GAME);
            run_game_loop();
            ++cmds;
            if (player->chp != last_hp
                || player->timed[TMD_POISONED] != last_pois
                || player->word_recall / 10 != last_rec) {
                printf("LIVE cmd=%d turn=%ld hp=%d poison=%d recall=%d fleeing=%d scary=%d\n",
                       cmds, (long)turn, player->chp,
                       player->timed[TMD_POISONED], player->word_recall,
                       borg.goal.fleeing ? 1 : 0, borg.mon.scary ? 1 : 0);
                last_hp = player->chp;
                last_pois = player->timed[TMD_POISONED];
                last_rec = player->word_recall / 10;
            }
        }
        printf("STATE live cmds=%d died=%d killer=%s hp=%d poison=%d recall=%d depth=%d\n",
               cmds, player->is_dead ? 1 : 0,
               player->is_dead ? player->died_from : "-", player->chp,
               player->timed[TMD_POISONED], player->word_recall,
               player->depth);
        printf("OUTCOME died=%d lifted=%d\n", player->is_dead ? 1 : 0,
               (!player->is_dead && player->depth != start_depth) ? 1 : 0);
        /* Corrected contract: with a cure in the pack, the poison in
         * its veins must not kill it during the Recall wait. */
        require(!player->is_dead);
        ok;
    }

    /* The recorded situation: the borg is fleeing the level and waiting
     * for the Recall it started.  While fleeing, borg_caution skips the
     * standing heal cascade and reaches the rest-for-Recall branch -
     * exactly the path the recorded death took.  (The arrival update
     * resets the fleeing goal, so it is staged here, after that pass.)
     * The paranoia roll inside the heal cascade is pinned by seeding. */
    borg.goal.fleeing = true;
    Rand_state_init(6611);

    if (streq(mode, "hunted")) {
        /* Phase 1: the hill giant is in the corridor.  Its boulder
         * prices danger at range, so the caution call is a suppressed
         * flee decision on both builds - no rest, no cure mid-fight. */
        bool acted1 = borg_caution();
        int len1 = 0; keycode_t k1;
        printf("HUNTDECISION caution=%d keys=", acted1 ? 1 : 0);
        while ((k1 = borg_inkey(true)) != 0 && len1 < 64) {
            if (k1 == KC_ENTER) printf("<Enter>");
            else printf("%c", (char)k1);
            keys[len1 < 64 ? len1 : 63] = k1;
            ++len1;
        }
        putchar('\n');
        printf("HUNTSTATE fleeing=%d recall=%d\n",
               borg.goal.fleeing ? 1 : 0, player->word_recall);
        require(len1 == 0 || keys[0] != 'R');
        /* The borg rounds the corner: the walls break the line of
         * sight, the giant's record goes stale, and the square goes
         * quiet - the moment the recorded death lived in. */
        struct monster *hunter = square_monster(cave, loc(27, 12));
        if (hunter) mflag_off(hunter->mflag, MFLAG_VISIBLE);
        borg_update();

        /* The hunted hunt, executed: real per-turn decisions with the
         * world following.  The borg is still fleeing, the poison is
         * still in its veins, and the recorded death lived exactly
         * here: the base borg keeps resting into the poison (every
         * rest is a tick) while the fixed borg cures first.  The
         * contract: with a lethal poison active, the borg must never
         * rest, and with the cure it carries it must live. */
        int poisoned_rests = 0, cured_turn = -1, turns_run = 0;
        for (int t = 1; t <= 400 && !player->is_dead; ++t) {
            process_player();                    /* recovery / regen */
            if (player->is_dead) break;
            borg_flush();
            borg_notice(true);
            bool acted2 = borg_think();
            keycode_t keys2[16];
            int n2 = 0; keycode_t k2;
            while ((k2 = borg_inkey(true)) != 0 && n2 < 16) keys2[n2++] = k2;
            int rested2 = (n2 == 5 && keys2[0] == 'R');
            int quaffed = (n2 >= 2 && keys2[0] == 'q');
            int poison2 = player->timed[TMD_POISONED];
            if (poison2 && rested2) ++poisoned_rests;
            if (poison2 && quaffed && cured_turn < 0) cured_turn = t;
            printf("TURN %d hp=%d poison=%d recall=%d acted=%d rested=%d quaffed=%d\n",
                   t, player->chp, poison2, player->word_recall,
                   acted2 ? 1 : 0, rested2, quaffed);
            /* Execute what it queued, the way the game would. */
            if (rested2) {
                /* The real rest breaks on the first poison tick: one
                 * turn of standing still. */
            } else if (quaffed) {
                for (int i = 0; i < z_info->pack_size; ++i)
                    if (all_letters_nohjkl[i] == (char)keys2[1]) {
                        struct object *obj = player->upkeep->inven[i];
                        if (obj && obj->number > 0) {
                            /* The cure the borg queued: Neutralize
                             * Poison clears the poison and does NOT
                             * heal - exactly its effect line. */
                            if (strstr(obj->kind->name, "Poison"))
                                player_clear_timed(player, TMD_POISONED,
                                                   false, false);
                            obj->number--;
                        }
                        break;
                    }
            } else {
                for (int i = 0; i < n2; ++i) {
                    keycode_t k3 = keys2[i];
                    if (k3 >= '1' && k3 <= '9' && k3 != '5') {
                        struct loc d = ddgrid[k3 - '0'];
                        struct loc to = loc(player->grid.x + d.x,
                                            player->grid.y + d.y);
                        /* Never step into an occupied grid: the real
                         * game would melee; the fixture skips it. */
                        if (!square_monster(cave, to)) step_dir((int)k3);
                        break;
                    }
                }
            }
            if (player->is_dead) break;
            /* The engine's per-turn sequence. */
            process_monsters(0);
            reset_monsters();
            if (!(t % 10)) process_world(cave);
            player->energy += turn_energy(player->state.speed);
            turns_run = t;
        }
        printf("STATE hunted turns=%d died=%d poisoned_rests=%d cured_turn=%d hp=%d poison=%d recall=%d\n",
               turns_run, player->is_dead ? 1 : 0, poisoned_rests,
               cured_turn, player->chp, player->timed[TMD_POISONED],
               player->word_recall);
        printf("OUTCOME died=%d poisoned_rests=%d cured=%d\n",
               player->is_dead ? 1 : 0, poisoned_rests,
               cured_turn > 0 ? 1 : 0);
        /* Corrected contract: with a lethal poison active the borg
         * must never rest into it, and with the cure it carries it
         * must live. */
        require(poisoned_rests == 0);
        if (!streq(mode, "lethal-no-cure"))
            require(player->is_dead == 0);
        ok;
    }

    /* The production decision under examination (the quiet modes). */
    bool acted = borg_caution();
    int len = 0; keycode_t key;
    printf("DECISION caution=%d keys=", acted ? 1 : 0);
    while ((key = borg_inkey(true)) != 0 && len < 64) {
        if (key == KC_ENTER) printf("<Enter>");
        else printf("%c", (char)key);
        keys[len++] = key;
    }
    putchar('\n');

    int rested = (len == 5 && keys[0] == 'R');
    int cured  = (len >= 2 && keys[0] == 'q');
    int poison = player->timed[TMD_POISONED];
    int word   = player->word_recall;
    int decr   = adj_con_fix[player->state.stat_ind[STAT_CON]] + 1;
    int turns  = (poison + decr - 1) / decr;
    int pending = (turns < word) ? turns : word;
    printf("STATE hp=%d poison=%d recall=%d decr=%d pending=%d rested=%d cured=%d\n",
           borg.trait[BI_CURHP], poison, word, decr, pending, rested, cured);
    printf("OUTCOME rested=%d cured=%d\n", rested, cured);

    if (mode_lethal()) {
        /* The pending poison reaches the current HP before lift-off:
         * resting is death; the borg must cure when it can and must
         * never rest here. */
        require(pending >= borg.trait[BI_CURHP]);
        require(rested == 0);
        if (!streq(mode, "lethal-no-cure"))
            require(cured == 1);
    } else {
        /* Controls: the poison cannot kill before lift-off (or there
         * is none) - resting for Recall is the right decision. */
        require(rested == 1);
        require(mode_cure_expected());
    }
    ok;
}

int teardown_tests(void *state)
{
    borg_update_entrypoint(false);
    textui_prefs_free();
    cleanup_angband(); term_nuke(&screen); angband_term[0] = NULL; return 0;
}

const char *suite_name = "native-c/recallpoison-661-saveplay";
struct test tests[] = {{"recall_wait_respects_pending_poison", scenario_recall_wait}, {NULL, NULL}};
