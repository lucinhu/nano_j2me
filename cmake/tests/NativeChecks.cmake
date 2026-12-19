# ---------------------------------------------------------------------------
# An nj_value argument array must have room for every slot its descriptor names.
# vm_invoke copies m->arg_slots entries out of it and a long or double occupies
# two, so a one-entry array handed to a "(J)V" callee reads past the end.  That
# is what AddressSanitizer caught in Long.valueOf(String, int) - the read is
# usually harmless because the callee only looks at the first entry, so running
# the code does not find it.
# ---------------------------------------------------------------------------
add_test(NAME check_arg_slots
         COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_arg_slots.py)

# ---------------------------------------------------------------------------
# ... and the INDEX into those slots.
#
# check_arg_slots above verifies the array is big enough.  It says nothing about
# which entry a native reads: `args` points at raw operand slots, so in
# Math.max(long, long) the second argument is at index 2, not 1.  Reading it
# from 1 splices the first argument's high half onto the second's low half -
# Math.max(0L, 60L) returned 0, and Thread.sleep(Math.max(0 - elapsed, 60L))
# became a 4,400-year sleep that froze a whole game.  No C-level test can see
# it, because nj_call() packs one value per slot and therefore agrees with the
# wrong index; the check has to read the source.
# ---------------------------------------------------------------------------
add_test(NAME check_wide_args
         COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_wide_args.py)
