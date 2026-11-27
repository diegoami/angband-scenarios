/* Scenario saveplay for issue #663 (killspeed-663).
 *
 * Loads the staged savefile through the production loader and replays
 * the tracking: the borg observes the wild dog with real
 * production borg_update() passes - the arrival pass creates the kill
 * record (borg_update_kill_new), a later pass refreshes it
 * (borg_update_kill_old).  The tracked speed (kill->speed) is the
 * energy input for the danger math and the kill->speed > BI_SPEED
 * retreat and chooser gates; the engine grants a hasted monster +10
 * and takes 2 x effect level from a slowed one before giving energy.
 * The corrected tracker records the observed net speed; the original
 * tracked the base mspeed in every timed case.
 */
#include "unit-test.h"
#include "test-utils.h"
#include "cave.h"
#include "game-world.h"
#include "init.h"
#include "message.h"
#include "mon-make.h"
#include "mon-msg.h"
#include "mon-spell.h"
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
#include "ui-game.h"
#include "ui-term.h"
#include "ui-prefs.h"
#include "savefile.h"
#include "borg/borg-cave.h"
#include "borg/borg-cave-util.h"
#include "borg/borg-cave-view.h"
#include "borg/borg-danger.h"
#include "borg/borg-flow-stairs.h"
#include "borg/borg-flow-kill.h"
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
#define PLAYER_X 20
#define EYE_Y 12

static char savepath[1024];
static const char *mode;

static bool live_case(void)
{
    return prefix(mode, "live-");
}

static bool hunt_case(void)
{
    return prefix(mode, "hunt-");
}

/* Exploration knobs for the hunt modes; the defaults are the pinned
 * case (KS_RACE, KS_LEVEL, KS_DIST, KS_HP, KS_STAIR, KS_CLW, KS_PHASE,
 * KS_SEED). Leave them unset for the manifest run. */
static int hunt_env(const char *name, int def)
{
    const char *v = getenv(name);
    return v ? atoi(v) : def;
}
static const char *hunt_race(void)
{
    const char *v = getenv("KS_RACE");
    return v ? v : "giant spider";
}

static int monster_x(void)
{
    if (hunt_case()) return PLAYER_X + hunt_env("KS_DIST", 6);
    return PLAYER_X + (live_case() ? 1 : 3);
}

/* The engine's net speed: +10 hasted, -2 x Slow effect level slowed. */
static int expected_net_speed(struct monster *mon)
{
    int net = mon->mspeed;
    if (mon->m_timed[MON_TMD_FAST]) net += 10;
    if (mon->m_timed[MON_TMD_SLOW])
        net -= 2 * monster_effect_level(mon, MON_TMD_SLOW);
    return (net > 0) ? net : 0;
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
    /* Sanity: the loaded state. */
    if (!loc_eq(player->grid, loc(20, EYE_Y))) { printf("SETUPFAIL player=(%d,%d)\n", player->grid.x, player->grid.y); return 1; }
    if (player->depth != 5) { printf("SETUPFAIL depth=%d\n", player->depth); return 1; }
    struct monster *mon = square_monster(cave, loc(monster_x(), EYE_Y));
    if (!mon) { printf("SETUPFAIL no monster\n"); return 1; }
    if (!mflag_has(mon->mflag, MFLAG_VISIBLE)) { printf("SETUPFAIL monster not visible\n"); return 1; }
    printf("LOADED mode=%s mspeed=%d fast=%d slow=%d clevel=%d\n",
           mode, mon->mspeed,
           mon->m_timed[MON_TMD_FAST] ? 1 : 0,
           mon->m_timed[MON_TMD_SLOW] ? 1 : 0,
           player->lev);
    /* The borg's real activation path: the arrival update is the first
     * sighting (the new-record path). */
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
    borg_update();
    borg_update_entrypoint(true);
    return 0;
}

static void live_message(game_event_type type, game_event_data *data, void *user)
{
    const char *m = data->message.msg ? data->message.msg : message_str(0);
    if (!m || !*m) return;
    if (m[0] != '#' || strstr(m, "danger") || strstr(m, "Danger")
        || strstr(m, "attack")
        || strstr(m, "retreat") || strstr(m, "Retreat"))
        printf("MSG turn=%ld %s\n", (long)turn, m);
}

static int observe_pursuit(void)
{
    Rand_quick = false;
    Rand_state_init(663);
    cmd_init();
    textui_input_init();
    cmd_get_hook = textui_get_cmd;
    event_add_handler(EVENT_MESSAGE, live_message, NULL);
    player->upkeep->playing = true;
    int start_turn = turn;
    printf("INITIAL turn=%ld hp=%d danger=%d\n",
           (long)turn, player->chp, borg_danger(player->grid.y, player->grid.x, 1, true, false));
    int commands = 0;
    while (!player->is_dead && player->upkeep->playing && borg.status.active
           && turn < start_turn + 30 && commands++ < 500) {
        int previous_turn = turn;
        cmd_get_hook(CTX_GAME);
        run_game_loop();
        if (turn != previous_turn || player->is_dead) {
            struct monster *dog = cave_monster(cave, 1);
            printf("STEP turn=%ld player=%d,%d hp=%d monster=%d,%d monster_hp=%d\n",
                   (long)turn, player->grid.x, player->grid.y, player->chp,
                   dog && dog->race ? dog->grid.x : -1,
                   dog && dog->race ? dog->grid.y : -1, dog && dog->race ? dog->hp : -1);
            if (!dog || !dog->race) break;
        }
    }
    event_remove_handler(EVENT_MESSAGE, live_message, NULL);
    printf("OUTCOME died=%d hp=%d depth=%d position=%d,%d\n",
           player->is_dead, player->chp, player->depth, player->grid.x, player->grid.y);
    require(turn > start_turn);
    ok;
}

static int observe_shriek(void)
{
    struct monster *soldier = square_monster(cave, loc(monster_x(), EYE_Y));
    struct monster *caster = square_monster(cave, loc(25, EYE_Y));
    int k = borg_grids[EYE_Y][monster_x()].kill;
    require(soldier && caster && k > 0);
    require(mflag_has(caster->mflag, MFLAG_VISIBLE));
    require(rsf_has(caster->race->spell_flags, RSF_SHRIEK));
    require(borg_kills[k].speed == 110 && !soldier->m_timed[MON_TMD_FAST]);

    /* Select the stock caster's legal spell and let the engine resolve it. */
    event_add_handler(EVENT_MESSAGE, live_message, NULL);
    do_mon_spell(RSF_SHRIEK, caster, true);
    show_monster_messages();
    event_remove_handler(EVENT_MESSAGE, live_message, NULL);
    require(soldier->m_timed[MON_TMD_FAST]);
    borg_update();
    require(borg_grids[EYE_Y][monster_x()].kill == k);
    printf("SHRIEK tracked=%d net=%d danger=%d\n",
           borg_kills[k].speed, expected_net_speed(soldier),
           borg_danger(EYE_Y, monster_x(), 1, true, false));
    require(borg_kills[k].speed == expected_net_speed(soldier));
    ok;
}

/* The hunt: the real game loop until death, escape (a new level), the
 * monster's death or the turn bound.  Every game message is printed;
 * borg notes only where they name a fight-or-flee decision. */
static char hunt_last[256];
static void hunt_message(game_event_type type, game_event_data *data, void *user)
{
    const char *m = data->message.msg ? data->message.msg : message_str(0);
    if (!m || !*m) return;
    if (m[0] == '#' && !getenv("KS_ALLNOTES") && !strstr(m, "Flee") && !strstr(m, "Leaving")
        && !strstr(m, "Danger") && !strstr(m, "danger") && !strstr(m, "Escape")
        && !strstr(m, "stair") && !strstr(m, "Stair") && !strstr(m, "Taking")
        && !strstr(m, "Phase") && !strstr(m, "Teleport") && !strstr(m, "Healing")
        && !strstr(m, "Curing"))
        return;
    if (streq(m, hunt_last)) return;
    my_strcpy(hunt_last, m, sizeof(hunt_last));
    printf("MSG turn=%ld hp=%d %s\n", (long)turn, player->chp, m);
}

static int observe_hunt(void)
{
    struct monster *mon = square_monster(cave, loc(monster_x(), EYE_Y));
    int midx = mon ? mon->midx : 0, k = borg_grids[EYE_Y][monster_x()].kill;
    int start_depth = player->depth, cmds = 0;
    long start_turn = turn;
    printf("INITIAL turn=%ld hp=%d/%d clevel=%d race=%s tracked=%d net=%d danger=%d avoidance=%d\n",
           (long)turn, player->chp, player->mhp, player->lev, mon->race->name,
           k ? borg_kills[k].speed : -1, expected_net_speed(mon),
           borg_danger(player->grid.y, player->grid.x, 1, true, false),
           borg.avoidance);
    Rand_quick = false;
    Rand_state_init(hunt_env("KS_SEED", 663));
    (void)process_pref_file("pref.prf", false, false); /* digit keymaps: walking */
    cmd_init();
    textui_input_init();
    cmd_get_hook = textui_get_cmd;
    event_add_handler(EVENT_MESSAGE, hunt_message, NULL);
    player->upkeep->playing = true;
    while (!player->is_dead && player->upkeep->playing
           && player->depth == start_depth && turn < start_turn + 3000
           && cmds++ < 200000) {
        cmd_get_hook(CTX_GAME);
        run_game_loop();
        struct monster *m = cave_monster(cave, midx);
        if (!m || !m->race) break;
    }
    event_remove_handler(EVENT_MESSAGE, hunt_message, NULL);
    struct monster *m = cave_monster(cave, midx);
    int mon_alive = (player->depth == start_depth && m && m->race) ? 1 : 0;
    printf("STATE hunt turns=%ld died=%d killer=%s hp=%d depth=%d monster_alive=%d\n",
           (long)(turn - start_turn), player->is_dead ? 1 : 0,
           player->is_dead ? player->died_from : "-", player->chp,
           player->depth, mon_alive);
    printf("OUTCOME died=%d escaped=%d\n", player->is_dead ? 1 : 0,
           (!player->is_dead && player->depth != start_depth) ? 1 : 0);
    require(!player->is_dead);
    ok;
}

static int scenario_kill_speed(void *state)
{
    if (hunt_case()) return observe_hunt();
    if (live_case()) return observe_pursuit();
    if (streq(mode, "shriek")) return observe_shriek();
    struct monster *mon = square_monster(cave, loc(monster_x(), EYE_Y));
    if (!mon) { printf("SETUPFAIL monster gone\n"); return 1; }
    int passes = 1;

    /* The refresh path: the haste arrives after the first sighting. */
    if (streq(mode, "hasted-refresh")) {
        mon_inc_timed(mon, MON_TMD_FAST, 30, MON_TMD_FLG_NOMESSAGE | MON_TMD_FLG_NOFAIL);
        borg_update();
        passes = 2;
    }
    /* Off-screen: the eye leaves sight; the last observation must
     * persist (the borg cannot re-read a monster it cannot see). */
    if (streq(mode, "persists-offscreen")) {
        mflag_off(mon->mflag, MFLAG_VISIBLE);
        borg_update();
        passes = 2;
    }

    int k = borg_grids[EYE_Y][monster_x()].kill;
    if (k <= 0) { printf("SETUPFAIL kill_index\n"); return 1; }
    borg_kill *kill = &borg_kills[k];
    if (kill->r_idx != mon->race->ridx) { printf("SETUPFAIL race kill=%s\n", r_info[kill->r_idx].name); return 1; }

    /* The engine's net speed for the live monster, and the tracked
     * speed that feeds the danger and retreat comparisons. */
    int net = expected_net_speed(mon);
    printf("SPEED race=%s base=%d fast=%d slow=%d net=%d tracked=%d passes=%d\n",
           r_info[kill->r_idx].name, mon->mspeed,
           mon->m_timed[MON_TMD_FAST] ? 1 : 0,
           mon->m_timed[MON_TMD_SLOW] ? 1 : 0,
           net, kill->speed, passes);
    int danger = borg_danger(EYE_Y, monster_x(), 1, true, false);
    printf("STATE tracked=%d net=%d player=%d faster_than_me=%d\n",
           kill->speed, net, borg.trait[BI_SPEED],
           kill->speed > borg.trait[BI_SPEED] ? 1 : 0);
    printf("DANGER at_eye=%d tracked_speed=%d\n", danger, kill->speed);
    printf("OUTCOME tracked=%d net=%d\n", kill->speed, net);

    /* Corrected contract: the tracked speed is the observed net speed
     * (haste +10, Slow -2 x level), also when the effect started after
     * the first sighting, and also off-screen (last observation). */
    require(kill->speed == net);
    ok;
}

int teardown_tests(void *state)
{
    borg_update_entrypoint(false);
    textui_prefs_free();
    cleanup_angband(); term_nuke(&screen); angband_term[0] = NULL; return 0;
}

const char *suite_name = "native-c/killspeed-663-saveplay";
struct test tests[] = {{"tracked_speed_matches_observed_timed_state", scenario_kill_speed}, {NULL, NULL}};
