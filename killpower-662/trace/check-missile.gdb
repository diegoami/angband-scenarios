# gdb session for the killpower-662 play-cross save: breakpoints in
# borg-fight-attack.c, variables printed with gdb's own commands.
set pagination off
set breakpoint pending on
set print thread-events off
set confirm off

break borg-fight-attack.c:1145 if $_streq(r_info[kill->r_idx].name, "floating eye") && dam == 7
run
echo \n----- borg-fight-attack.c:1145\n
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

echo \n----- next\n
next
next
echo dam = 
output dam
echo \n

echo \n----- finish\n
finish

delete
break borg-fight-attack.c:1302
continue
echo \n----- borg-fight-attack.c:1302\n
echo d = 
output d
echo \n
info args

delete
break borg-fight-attack.c:5302
set $step = 0
while $step < 10
  continue
  set $step = $step + 1
  echo \n----- borg-fight-attack.c:5302\n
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
