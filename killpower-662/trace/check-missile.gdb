# Stop at each step of the explanation and check it against the running
# game: the eye's power 0 caps Magic Missile to 0, the bolt returns 0,
# and borg_attack() finds nothing worth doing.
set pagination off
set breakpoint pending on
set print thread-events off
set confirm off

# Step 1: the cap in borg_launch_damage_one(), for Magic Missile (7 damage
# for a level-1 mage) against the floating eye.
break borg-fight-attack.c:1145 if $_streq(r_info[kill->r_idx].name, "floating eye") && dam == 7
run
printf "\n=== 1. stopped at the cap: game turn %d, player at (%d,%d)\n", turn, player->grid.x, player->grid.y
backtrace 6
printf "monster: %s, borg kill index %d, borg power %d, true hp in the game %d\n", r_info[kill->r_idx].name, i, kill->power, cave_monster(cave, kill->m_idx)->hp
printf "dam before the cap: %d, cap = power * 2 = %d\n", dam, kill->power * 2

# Step 2: step over the cap.
next
next
printf "\n=== 2. after the cap: dam = %d\n", dam

# Step 3: let the function return.
finish
printf "\n=== 3. borg_launch_damage_one() returned (see 'Value returned' above)\n"

# Step 4: the bolt's early return for 0 damage.
delete
break borg-fight-attack.c:1302
continue
printf "\n=== 4. bolt scorer: d = %d for %s -> returns before any danger bonus\n", d, r_info[borg_kills[i].r_idx].name

# Step 5: borg_attack() deciding (it gives up when the best score is <= 0).
delete
break borg-fight-attack.c:5302
continue
printf "\n=== 5. borg_attack(): best attack %d, best score %d -> returns false, no attack\n", b_g, b_n

# Then the next borg_attack() calls, up to 10 in all, one line each.
set $step = 1
while $step < 10
  continue
  set $step = $step + 1
  printf "=== step %d: game turn %d, mage at (%d,%d), eye power %d, best attack %d, best score %d\n", $step, turn, player->grid.x, player->grid.y, borg_kills[1].power, b_g, b_n
end
kill
quit
