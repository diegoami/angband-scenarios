#!/bin/sh
# Play a save headless in the real game under gdb with the Borg on and
# write gdb's output to a log; stops at the death or the Recall lift-off.
#
#   GAME=<build>/game trace.sh SAVE [GDB_SCRIPT] [LOG]
#
# GAME is a game directory with a Debug build of angband (borg and test
# frontend on).  GDB_SCRIPT defaults to trace-attack.gdb next to this file.
# BORG is the borg.txt to use, by default the one next to a run's save/
# directory (OUT/generated/borg.txt); without one the game stops on a
# "writing borg.txt" prompt that swallows the keys.
set -e
D=$(cd "$(dirname "$0")" && pwd)
SAVE=$(realpath "$1")
BORG=$(realpath "${BORG:-$(dirname "$SAVE")/../borg.txt}")
SCRIPT=$(realpath "${2:-$D/trace-attack.gdb}")
LOG=$(realpath -m "${3:-trace.log}")
GAME=${GAME:-$HOME/angband-vanilla/build/game}
T=$(mktemp -d /tmp/borg-trace.XXXX)
mkdir -p "$T/profile/save" "$T/scores" "$T/archive" "$T/panic"
cp "$SAVE" "$T/profile/save/"
cp "$BORG" "$T/profile/borg.txt"
# Keys: splash, pick the save, clear, Ctrl+Z, two -more-, confirm, z; then
# noop lines for the Borg's keypress polls (one stdin line per poll).
{ for k in space down enter C-[ C-[ C-z enter enter y z; do echo "key $k"; done
  yes noop | head -300000; } > "$T/keys.txt"
cd "$GAME"
setsid gdb -q -batch -x "$SCRIPT" --args ./angband -mtest -c \
  -duser="$T/profile" -dsave="$T/profile/save" -dscores="$T/scores" \
  -darchive="$T/archive" -dpanic="$T/panic" < "$T/keys.txt" > "$LOG" 2>&1 &
pid=$!
i=0
while [ $i -lt 240 ]; do
  sleep 0.5; i=$((i + 1))
  grep -q "Killed on level\|yanked" "$T/archive/borg-log.txt" 2>/dev/null && break
  kill -0 $pid 2>/dev/null || break   # the gdb script quit by itself
done
sleep 1
# Angband catches SIGTERM: kill the whole group.
kill -9 -- -$pid 2>/dev/null || true
grep "Killed on level" "$T/archive/borg-log.txt" 2>/dev/null || echo "no death recorded"
rm -rf "$T"
echo "trace: $LOG"
