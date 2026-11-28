# angband master c14fa18b0 and 574b618c3).
# angband master c14fa18b0 and 574b618c3).
set pagination off
set breakpoint pending on
set print thread-events off
# 1: the damage cap in borg_launch_damage_one(), before it applies
dprintf borg-fight-attack.c:1145,"cap: %s dam=%d power=%d cap=%d typ=%d\n", r_info[kill->r_idx].name, dam, kill->power, kill->power * 2, typ
# 2: borg_launch_bolt_aux_hack() at its early return for 0 damage
dprintf borg-fight-attack.c:1302,"bolt: %s d=%d typ=%d\n", r_info[borg_kills[i].r_idx].name, d, typ
# 3: every attack type borg_attack() scores (only non-zero, plus missile and melee)
dprintf borg-fight-attack.c:5291,"candidate: attack=%d score=%d\n", g, n
condition 3 n != 0 || g == BF_SPELL_MAGIC_MISSILE || g == BF_THRUST
# 4: the best score, when borg_attack() gives up (nothing above 0)
dprintf borg-fight-attack.c:5302,"best: attack=%d score=%d (nothing worth doing if <= 0)\n", b_g, b_n
run
