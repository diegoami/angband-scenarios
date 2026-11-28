# Stop where the borg weighs Magic Missile against the floating eye and
# show the variables with gdb's own commands (print, info args/locals).
# The echo lines only say where gdb stopped.
set pagination off
set breakpoint pending on
set print thread-events off
set confirm off

# 1: the damage cap in borg_launch_damage_one(), Magic Missile (dam 7)
# against the floating eye
break borg-fight-attack.c:1145 if $_streq(r_info[kill->r_idx].name, "floating eye") && dam == 7
run
echo \n----- at the cap (borg-fight-attack.c:1145)\n
echo turn = 
output turn
echo \n
echo player->grid = 
output player->grid
echo \n
echo r_info[kill->r_idx].name = 
output r_info[kill->r_idx].name
echo \n
echo kill->power = 
output kill->power
echo \n
echo cave_monster(cave, kill->m_idx)->hp = 
output cave_monster(cave, kill->m_idx)->hp
echo \n
echo dam = 
output dam
echo \n
echo kill->power * 2 = 
output kill->power * 2
echo \n
print *kill
backtrace 6
info args
info locals

# 2: step over the cap
echo \n----- next, next\n
next
next
echo dam = 
output dam
echo \n

# 3: run to the end of borg_launch_damage_one()
echo \n----- finish\n
finish

# 4: the bolt's d <= 0 test in borg_launch_bolt_aux_hack()
delete
break borg-fight-attack.c:1302
continue
echo \n----- at borg-fight-attack.c:1302\n
echo d = 
output d
echo \n
info args

# 5: borg_attack() at its b_n <= 0 test, for up to 10 decisions
delete
break borg-fight-attack.c:5302
set $step = 0
while $step < 10
  continue
  set $step = $step + 1
  echo \n----- borg_attack() at borg-fight-attack.c:5302\n
  echo step = 
  output $step
  echo \n
  echo turn = 
  output turn
  echo \n
  echo player->grid = 
  output player->grid
  echo \n
  echo borg_kills[1].power = 
  output borg_kills[1].power
  echo \n
  echo b_g = 
  output b_g
  echo \n
  echo b_n = 
  output b_n
  echo \n
end
kill
quit
