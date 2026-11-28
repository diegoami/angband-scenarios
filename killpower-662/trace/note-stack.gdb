# Print the call stack each time the borg writes one of these notes.
set pagination off
set breakpoint pending on
set print thread-events off
set print frame-arguments scalars
break borg_note if $_regex(what, "# (Boosting bravery .3.|Performing attack|Reading Scroll of Word of Recall)")
commands
  silent
  printf "\n=== NOTE: %s\n", what
  backtrace 8
  continue
end
run
