# JSR 256 end to end: SensorManager -> SensorInfo -> SensorConnection ->
# getData() and a DataListener.  The listener is the half no other test can
# reach, because dataReceived() is driven by the frame pump.  The headless
# port's synthetic accelerometer makes the numbers assertable.
if(EXISTS ${NJ_FIXTURES}/sensordemo.jar)
  add_test(NAME check_sensor
           COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_sensor.sh
                   $<TARGET_FILE:nj2me-cli> ${NJ_FIXTURES}/sensordemo.jar)
  set_tests_properties(check_sensor PROPERTIES TIMEOUT 120)
endif()

# javax.bluetooth end to end, on the headless port's fake radio: the local
# device, an inquiry whose devices arrive through the frame pump, a service
# search, an RFCOMM server accepted and echoed, and an L2CAP server.  The
# fake is opt-in (NJ_HEADLESS_BT=1 inside the script) so the radio-less
# answer tests/test_wireless.c pins down stays the default.
if(EXISTS ${NJ_FIXTURES}/btdemo.jar)
  add_test(NAME check_bt
           COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_bt.sh
                   $<TARGET_FILE:nj2me-cli> ${NJ_FIXTURES}/btdemo.jar)
  set_tests_properties(check_bt PROPERTIES TIMEOUT 180)
endif()

# SocketConnection's negative half: the headless port has no socket stack, so
# every socket:// open must come back as a ConnectionNotFoundException that
# names the build rather than the server.  The positive half needs a live
# server and is run on a device (see tools/check_socket.sh).
if(EXISTS ${NJ_FIXTURES}/socketdemo.jar)
  add_test(NAME check_socket
           COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_socket.sh
                   $<TARGET_FILE:nj2me-cli> ${NJ_FIXTURES}/socketdemo.jar)
  set_tests_properties(check_socket PROPERTIES TIMEOUT 120)
endif()

# What the PORT observed, not what the VM counted: threads, GC, audio and
# file activity on one machine-readable line.  Skipped without a fixture.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_late_display.sh)
  add_test(NAME check_late_display
           COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_late_display.sh
                   $<TARGET_FILE:nj2me-cli> ${NJ_FIXTURES}/latedemo.jar)
  set_tests_properties(check_late_display PROPERTIES TIMEOUT 120)
endif()

# Same-scene pixel comparison against the reference emulator.  Only
# registered when the reference is present (it is a local tool, not part of
# the tree), and it skips when python3 has no PIL.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/.local-tools/run-freej2me-headless.sh)
  add_test(NAME check_reference_frame
           COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/compare_reference_frame.sh
                   $<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/games/三国杀单机战功修改版_4143.jar
                   ${CMAKE_CURRENT_SOURCE_DIR}/.local-tools/run-freej2me-headless.sh
                   300 240 320 12)
  set_tests_properties(check_reference_frame PROPERTIES TIMEOUT 200
                       SKIP_RETURN_CODE 77)
  add_test(NAME check_reference_frame_mario
           COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/compare_reference_frame.sh
                   $<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/games/超级马里奥_10283.jar
                   ${CMAKE_CURRENT_SOURCE_DIR}/.local-tools/run-freej2me-headless.sh
                   300 240 320 12)
  set_tests_properties(check_reference_frame_mario PROPERTIES TIMEOUT 200
                       SKIP_RETURN_CODE 77)
  add_test(NAME check_reference_frame_kof
           COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/compare_reference_frame.sh
                   $<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/games/拳皇98终极之战_7534.jar
                   ${CMAKE_CURRENT_SOURCE_DIR}/.local-tools/run-freej2me-headless.sh
                   300 240 320 8)
  set_tests_properties(check_reference_frame_kof PROPERTIES TIMEOUT 200
                       SKIP_RETURN_CODE 77)
endif()

# The titles that found the round 33-37 compatibility fixes: a leaked
# thread slot, Canvas methods declared instance instead of static, and the
# M3G spot light that lost its cone angle.  Cheap replay, real games.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_compat_fixes.sh)
  add_test(NAME check_compat_fixes
           COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_compat_fixes.sh
                   $<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/games)
  set_tests_properties(check_compat_fixes PROPERTIES TIMEOUT 200
                       SKIP_RETURN_CODE 77)
endif()

# 街头霸王2冠军典藏版_1812: answering the sound prompt starts a loader whose
# state machine lives in paint() and sleeps between asset reads.  The frame
# pump used to run a second frame on top of that paint, the title's loader
# advanced twice, skipped the step that fills its sample table and threw
# NullPointerException, which the title swallows in an empty catch loop.
# See docs/notes/2026-10-27-street-fighter-loader-hang.md.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_sf2_loader.sh)
  add_test(NAME check_sf2_loader
           COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_sf2_loader.sh
                   $<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/games)
  set_tests_properties(check_sf2_loader PROPERTIES TIMEOUT 200
                       SKIP_RETURN_CODE 77)
endif()

# 纽约人生_1339: a title that blocks inside paint() while its loader reads.
# The pump's nested frame may run (input, scheduler, present), but it must
# not paint again - and it must not be refused whole either, because
# run_frame_hook() counts pumped frames, so refusals spent the run budget
# and the title presented one picture.  See
# docs/notes/2026-10-27-paint-pump.md and tools/check_sf2_loader.sh.
# Save-state slots: one snapshot per slot, resumable by name, overwritable,
# deletable; the SDL2 hotkeys write the same files (see docs/SAVE_SLOTS.md).
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_save_slots.sh)
  add_test(NAME check_save_slots
           COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_save_slots.sh
                   $<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/loopdemo.jar)
  set_tests_properties(check_save_slots PROPERTIES TIMEOUT 180
                       SKIP_RETURN_CODE 77)
endif()

if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_paint_pump.sh)
  add_test(NAME check_paint_pump
           COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_paint_pump.sh
                   $<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tests/games)
  set_tests_properties(check_paint_pump PROPERTIES TIMEOUT 120
                       SKIP_RETURN_CODE 77)
endif()

# The synthetic GameCanvas test always runs. A local JAR can also exercise
# the complete loader, dialogue and scrolling sequence without bundling it.
set(NJ_ROBINSON_JAR "" CACHE FILEPATH "Optional local Robinson 702 JAR for the map regression")
if(NJ_ROBINSON_JAR AND TARGET nj2me-cli)
  if(NOT NJ_PYTHON OR NOT EXISTS "${NJ_ROBINSON_JAR}")
    message(FATAL_ERROR "check_robinson_map needs Python 3 and a readable NJ_ROBINSON_JAR")
  endif()
  add_test(NAME check_robinson_map
           COMMAND "${NJ_PYTHON}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_robinson_map.py"
                   $<TARGET_FILE:nj2me-cli> "${NJ_ROBINSON_JAR}")
  set_tests_properties(check_robinson_map PROPERTIES TIMEOUT 180)
endif()

# A title whose constructor outlasts the frame budget - both Need for Speed
# titles sleep through a splash screen in <init>.  That is the run ending on
# purpose and it has to say so: it used to report "cannot instantiate",
# which reads as a missing class and sent a reader looking for one.
if(EXISTS ${NJ_FIXTURES}/blockdemo.jar)
  if(NJ_JAVAC)
  add_test(NAME check_readutf
           COMMAND ${CMAKE_COMMAND} -E env
                   NJ_BIN=$<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_readutf.sh
                   ${NJ_FIXTURES}/utfdemo.jar)
  # Java encoding names are case-insensitive; the table in nj_lib_string.c was
  # matched with strcmp, which made getBytes("utf-8") an
  # UnsupportedEncodingException - 疯狂战机_2013 dies there on every run and 48
  # of the collected titles carry a non-canonical spelling of the name.
  add_test(NAME check_encoding_names
           COMMAND ${CMAKE_COMMAND} -E env
                   NJ_BIN=$<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_encoding_names.sh
                   ${NJ_FIXTURES}/encdemo.jar)
  # --device / --prop: the runtime can be told which handset a title is on,
  # because a title branches on microedition.platform and on the vendor's IMEI
  # spellings, and takes an unfinished path when it gets an answer it does not
  # know.  1945空战英雄_6105 will not start at all unless the platform begins
  # with "Nokia", and runs when told it is one.
  add_test(NAME check_device_props
           COMMAND ${CMAKE_COMMAND} -E env
                   NJ_BIN=$<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_device_props.sh
                   ${NJ_FIXTURES}/devicedemo.jar)
  # JSR 75's connection security types, checked through the interpreter:
  # `http://` must NOT be an HttpsConnection, `https://` must be (and an
  # HttpConnection through its super), and getSecurityInfo() answers
  # IOException because the port's HTTP hook does not expose a TLS session.
  # 急速公路狂飙－新年版_84 evaluates `c instanceof HttpsConnection` on every
  # request; without the class the interpreter raised NoClassDefFoundError
  # inside a working connection.  The script builds its own fixture, so it
  # needs only a JDK.
  add_test(NAME check_https_types
           COMMAND ${CMAKE_COMMAND} -E env
                   NJ_BIN=$<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_https_types.sh)
  set_tests_properties(check_https_types PROPERTIES TIMEOUT 180
                       SKIP_RETURN_CODE 77)
  # JSR 135 TempoControl / RateControl on a MIDI Player, through the
  # interpreter: the control exists, setTempo/setRate report what they set,
  # getControls() has no NULL, and the Player's duration follows the tempo.
  # 速度与激情6_9 gets this control, null-checks it and catches exceptions,
  # so an absent control only meant its music ran at the file's own tempo.
  add_test(NAME check_tempo_control
           COMMAND ${CMAKE_COMMAND} -E env
                   NJ_BIN=$<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_tempo_control.sh)
  set_tests_properties(check_tempo_control PROPERTIES TIMEOUT 180
                       SKIP_RETURN_CODE 77)
  # JSR 75's PIM half through the interpreter: the contact list opens empty,
  # no field is supported, items() is a real empty Enumeration, a list type
  # with no store raises PIMException and an unknown mode IllegalArgumentException.
  # 3D孤胆枪手2010_4634 walks the contact list and used to die on the class.
  add_test(NAME check_pim
           COMMAND ${CMAKE_COMMAND} -E env
                   NJ_BIN=$<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_pim.sh)
  set_tests_properties(check_pim PROPERTIES TIMEOUT 180
                       SKIP_RETURN_CODE 77)
  # Samsung's SM/SMS through the interpreter: the value object keeps what a
  # title sets, isSupported() is false and send() raises the IOException the
  # SDK declares.  Three corpus titles call exactly this subset.
  add_test(NAME check_samsung_sms
           COMMAND ${CMAKE_COMMAND} -E env
                   NJ_BIN=$<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_samsung_sms.sh)
  set_tests_properties(check_samsung_sms PROPERTIES TIMEOUT 180
                       SKIP_RETURN_CODE 77)
  # A MIDlet constructor is entered from C, and it may park on another thread:
  # 毁灭战士3_10598 starts a loader and waits for it while it builds the level,
  # and the C caller has to keep the VM running so the loader finishes rather
  # than report a timeout.  check_wait_pump.sh runs the fixture whose
  # constructor waits and asserts that it starts and paints.
  add_test(NAME check_wait_pump
           COMMAND ${CMAKE_COMMAND} -E env
                   NJ_BIN=$<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_wait_pump.sh
                   ${NJ_FIXTURES}/waitdemo.jar)
  # synchronized must mean mutual exclusion: a cooperative quantum boundary
  # inside a critical section used to let a second thread in (LockDemo
  # printed overlap=true).  check_lockdemo.sh asserts it never does.
  add_test(NAME check_lockdemo
           COMMAND ${CMAKE_COMMAND} -E env
                   NJ_BIN=$<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_lockdemo.sh
                   ${NJ_FIXTURES}/lockdemo.jar)
  set_tests_properties(check_lockdemo PROPERTIES TIMEOUT 180
                       SKIP_RETURN_CODE 77)
  # The video path is Java as well as C: Manager.createPlayer(..., "video/3gpp"),
  # realize/prefetch, VideoControl.initDisplayMode(USE_DIRECT_VIDEO, canvas)
  # and the frame-boundary overlay.  check_movie_decode.sh asserts the movie
  # was parsed and the Player started, so a decoder or VideoControl
  # regression fails here instead of only in a corpus sweep.
  add_test(NAME check_movie_decode
           COMMAND ${CMAKE_COMMAND} -E env
                   NJ_BIN=$<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_movie_decode.sh
                   ${NJ_FIXTURES}/moviedemo.jar)
  set_tests_properties(check_movie_decode PROPERTIES TIMEOUT 120
                       SKIP_RETURN_CODE 77)
  # The Nokia multipoint-touch listener must see every finger with its own
  # id while the MIDP Canvas pointer API stays on the first finger down.
  # check_multitouch.sh drives two fingers through the key script and
  # asserts both the listener callbacks and the Canvas ownership.
  add_test(NAME check_multitouch
           COMMAND ${CMAKE_COMMAND} -E env
                   NJ_BIN=$<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_multitouch.sh
                   ${NJ_FIXTURES}/multitouchdemo.jar)
  set_tests_properties(check_multitouch PROPERTIES TIMEOUT 120
                       SKIP_RETURN_CODE 77)
  # The same fixture paints one coloured dot per active pointer, so a frame
  # dump proves the fingers arrive with independent coordinates and not as
  # one merged pointer.
  add_test(NAME check_multitouch_draw
           COMMAND ${CMAKE_COMMAND} -E env
                   NJ_BIN=$<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_multitouch_draw.sh
                   ${NJ_FIXTURES}/multitouchdemo.jar)
  set_tests_properties(check_multitouch_draw PROPERTIES TIMEOUT 120
                       SKIP_RETURN_CODE 77)
  # A java.util.Timer task runs on a thread that reaches it through a native,
  # so a task that parks leaves a native frame at the top of that thread's
  # stack.  Running it from the scheduler fed that frame to the interpreter
  # and five collected titles died with VerifyError "code runs past the end
  # of the method" at nj2me/util/TimerThread.pump pc=0.
  add_test(NAME check_timer_wait
           COMMAND ${CMAKE_COMMAND} -E env
                   NJ_BIN=$<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_timer_wait.sh
                   ${NJ_FIXTURES}/timerdemo.jar)
  # JVMS 5.4.3.2 resolves a Fieldref by name and descriptor through the class
  # and its superclasses; static-ness is a property of the field that wins.
  # Resolving the instance variant first linked 疯狂农场2_2375's static Vector
  # to its superclass's instance field of the same name, and the static access
  # then read and wrote nothing at all.  check_field_shadow.sh runs the
  # fixture that hides an instance field behind a static one.
  add_test(NAME check_field_shadow
           COMMAND ${CMAKE_COMMAND} -E env
                   NJ_BIN=$<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_field_shadow.sh
                   ${NJ_FIXTURES}/fielddemo.jar)
  # The SDL2 port grew an F5 snapshot key, but a headless test cannot press a
  # key: the runner's --save-state/--load-state flags reach the same
  # nj_vm_save_file()/nj_vm_load_file() calls.  tests/savestate/run.sh runs
  # the SDL2 port twice under the dummy video and audio drivers and asserts
  # the second process RESUMED the MIDlet - fielddemo prints its startApp
  # banner exactly once, so a restart would print a second one.  It also
  # checks that a file which is not a snapshot is refused without costing the
  # caller the run.
  if(SDL2_FOUND)
      add_test(NAME check_sdl2_savestate
               COMMAND ${CMAKE_COMMAND} -E env
                       NJ_BIN=$<TARGET_FILE:nj2me-cli>
                       ${CMAKE_CURRENT_SOURCE_DIR}/tests/savestate/run.sh
                       ${NJ_FIXTURES}/fielddemo.jar)
      set_tests_properties(check_sdl2_savestate PROPERTIES TIMEOUT 120)
  endif()
  # The desktop client is a window, but everything it does before a game
  # starts is C: open a launcher, scan the games directory, paint a frame and
  # answer --print-library.  Under SDL's dummy driver that runs without a
  # display, and --client <jar> --run-frames N walks the launcher -> game ->
  # exit seam.  Real clicks and drops are covered by test_port_drop.c and
  # test_client_ui.c and were checked by hand with a display.
  if(SDL2_FOUND AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_sdl2_client.sh)
      add_test(NAME check_sdl2_client
               COMMAND ${CMAKE_COMMAND} -E env
                       NJ_BIN=$<TARGET_FILE:nj2me-cli>
                       ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_sdl2_client.sh
                       ${CMAKE_CURRENT_SOURCE_DIR}/tests/games
                       ${NJ_FIXTURES}/alphademo.jar)
      set_tests_properties(check_sdl2_client PROPERTIES TIMEOUT 120
                           SKIP_RETURN_CODE 77)
  endif()
  # JVMS 5.5 step 4: a static field with a ConstantValue attribute takes its
  # value before <clinit> runs, and javac leaves such a field out of <clinit>
  # entirely.  20 static fields across 11 collected titles are read by a
  # getstatic and assigned nowhere else.  The fixture also pins the float and
  # double cases, where the field has to receive the constant's bytes rather
  # than a converted number.
  # MIDP 2.0, Graphics.translate(): "Operations on the coordinate system,
  # such as translate(), do not modify the clip."  Dragging the clip along
  # with the origin wiped out every tile of 帝国时代3-亚洲王朝_6288's campaign
  # map, which is drawn by translating the origin by the camera offset and
  # then blitting at map coordinates.
  add_test(NAME check_clip_translate
           COMMAND ${CMAKE_COMMAND} -E env
                   NJ_BIN=$<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_clip_translate.sh
                   ${NJ_FIXTURES}/clipdemo.jar)
  # CLDC declares toString()/equals()/hashCode() on every wrapper class.  A
  # missing override resolves up to java.lang.Object, so a title that builds
  # a path or a Hashtable key from a boxed value keeps running with the wrong
  # answer: 模拟人生2_10762 asked its JAR for
  # "global_data/java.lang.Integer@c1803e7" and went black.
  add_test(NAME check_boxing
           COMMAND ${CMAKE_COMMAND} -E env
                   NJ_BIN=$<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_boxing.sh
                   ${NJ_FIXTURES}/boxdemo.jar)
  # MIDP paints on request: repaint() with no arguments must request the
  # whole canvas, and the runner must not paint again in a frame the
  # application has already painted.  仙魔飞行棋_417 keeps its paint state in
  # mobile/k.f and clears it right after serviceRepaints(), so the second
  # paint found f == 0 and left a black map for the whole run.
  add_test(NAME check_repaint
           COMMAND ${CMAKE_COMMAND} -E env
                   NJ_BIN=$<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_repaint.sh
                   ${NJ_FIXTURES}/repaintdemo.jar)
  # A game thread that polls the clock with Thread.yield() (`while (deadline >
  # now) yield();`, which 傲世三国志－群雄争霸_5633 ships) must not stay runnable
  # for the whole wait and split the frame's quanta with the painter: at 8x
  # that cost 24.3 ms/frame where the drawing was 6.1 ms.  After
  # NJ_YIELD_SPIN_LIMIT yields in one frame the runtime parks the spinner, and
  # this test requires the loop to keep painting at a bounded spin rate.
  add_test(NAME check_yield_pace
           COMMAND ${CMAKE_COMMAND} -E env
                   NJ_BIN=$<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_yield_pace.sh
                   ${NJ_FIXTURES}/yielddemo.jar)
  # The HD present path may hand the presenter the Canvas' companion instead
  # of the screen mirror, and may skip frames it believes unchanged.  Both
  # are only safe while the picture follows paint(): FlashDemo repaints a
  # full-screen opaque Canvas every 100 ms, and three dumps 10 frames apart
  # have to differ and show the moving bar.
  add_test(NAME check_present_liveness
           COMMAND ${CMAKE_COMMAND} -E env
                   NJ_BIN=$<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_present_liveness.sh
                   ${NJ_FIXTURES}/flashdemo.jar)
  # A title may keep the Graphics paint() handed it and draw through it from
  # its own thread (out of spec, and 合金弹头2013BT版_678 does it with the
  # scenery behind the character).  Whatever is in the canvas buffer when the
  # frame ends has to be what the screen shows, so the buffer is copied at
  # the frame boundary, not at the end of paint().
  add_test(NAME check_savedgfx
           COMMAND ${CMAKE_COMMAND} -E env
                   NJ_BIN=$<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_savedgfx.sh
                   ${NJ_FIXTURES}/savedgfx.jar)
  # A GameCanvas that draws whole frames into its own buffer and calls
  # flushGraphics() has presented that frame: the runner must not paint the
  # same buffer again in the same frame.  The buffer is not double buffered,
  # so a second paint copies whatever is there at that moment, and a title
  # halfway through the next frame shows up torn - the block shaped flicker a
  # player reported for 鲁宾逊漂流记汉化版_702, whose game canvas flushes once
  # per pass of its own loop.  tests/flushdemo pins it down: the worker paints
  # the top quarter of the frame, sleeps across a frame boundary, finishes,
  # and flushes, so a runtime that paints by itself presents a frame holding
  # both colours.
  add_test(NAME check_flushdemo
           COMMAND ${CMAKE_COMMAND} -E env
                   NJ_BIN=$<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_flushdemo.sh
                   ${NJ_FIXTURES}/flushdemo.jar)
  add_test(NAME check_constant_value
           COMMAND ${CMAKE_COMMAND} -E env
                   NJ_BIN=$<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_constant_value.sh
                   ${NJ_FIXTURES}/cvdemo.jar)
  # The threaded (computed-goto) interpreter is a SECOND implementation of all
  # 256 opcodes, and nothing in a default build compiles it - so it rots
  # silently.  It did: a converted handler's DISPATCH() fetches the next
  # opcode, but the table sent unconverted opcodes to L_slow, which fetched a
  # second time, so every converted-to-unconverted transition lost one byte.
  # keysdemo (invokespecial, then aload_0) surfaced it as
  # "VerifyError: receiver is not an object reference".  The default build
  # never ran it because the dispatch default was nested inside
  # `#ifndef NJ_PIXFMT`: CMake defines a pixel format and got the switch,
  # while a hand build got the threaded interpreter.
  # tools/check_threaded_dispatch.sh builds BOTH interpreters from source,
  # requires equal bytecode counts on the fixture, and probes nj_config.h so
  # the default stays the portable switch with or without NJ_PIXFMT.
  add_test(NAME check_threaded_dispatch
           COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_threaded_dispatch.sh
                   ${NJ_FIXTURES}/keysdemo.jar)
  # Cutting one video codec must actually cut it: NJ_ENABLE_H263=0 and
  # NJ_ENABLE_M4V=0 used to leave ~23 KB of decoded tables in the object file
  # because only the provider table was guarded.  The check compiles each
  # unit with the switch on and off and reads the object size.
  add_test(NAME check_codec_trim
           COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_codec_trim.sh
                   ${CMAKE_C_COMPILER})
  set_tests_properties(check_threaded_dispatch PROPERTIES TIMEOUT 300)
  # The benchmark cannot see a wrong superinstruction: its branches are on
  # constants, so a fused branch that tested an uninitialized operand still
  # printed the expected `BENCH sum` (2026-10-22).  This compiles a digest
  # MIDlet whose methods exercise each fused family, hashes every result into
  # six per-category digests and compares them with the same code on a
  # desktop JVM - values against a JVM, not counts against a constant.
  add_test(NAME check_superinstr_digest
           COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_superinstr_digest.sh
                   $<TARGET_FILE:nj2me-cli>)
  set_tests_properties(check_superinstr_digest PROPERTIES TIMEOUT 300)
  if(NJ_PYTHON)
    add_test(NAME check_random_dispatch_java
      COMMAND ${NJ_PYTHON} ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_random_dispatch.py
              $<TARGET_FILE:nj2me-cli>)
    set_tests_properties(check_random_dispatch_java PROPERTIES TIMEOUT 90 SKIP_RETURN_CODE 77)
  endif()
  # A mutable Image is white and fully opaque (MIDP 2.0).  A Java int[] starts
  # zeroed - transparent black - so a title that builds its scenery off-screen
  # blended its sprites against black and let the untouched pixels see
  # through: 合金弹头2013BT版_678's scenery read as flickering patches.
  add_test(NAME check_alphademo
           COMMAND ${CMAKE_COMMAND} -E env
                   NJ_BIN=$<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_alphademo.sh
                   ${NJ_FIXTURES}/alphademo.jar)
  # An array the runtime created has no class, and the empty string has no
  # characters.  String.getBytes() hands out a byte[] that was never given a
  # class, and a title calls methods on it: the UC browser title killed the
  # emulator with SIGSEGV while it was building the message "X does not
  # implement Y" from that missing class.  The empty string is stored as a
  # NULL payload, and the C standard does not allow a NULL pointer to reach
  # memcmp even for a length of zero.
  add_test(NAME check_arrcls
           COMMAND ${CMAKE_COMMAND} -E env
                   NJ_BIN=$<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_arrcls.sh
                   ${NJ_FIXTURES}/arrcls.jar)
  # Displayable.getKeyChar() - the character of the key that was pressed.
  # The runtime had no getKeyChar() at all, so a Canvas that draws its own
  # editor (and asks for the character in keyPressed()) got a
  # NoSuchMethodError on the first key press and lost the input.
  add_test(NAME check_keychar
           COMMAND ${CMAKE_COMMAND} -E env
                   NJ_BIN=$<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_keychar.sh
                   ${NJ_FIXTURES}/keychardemo.jar)
  # The Nokia UI API is the vendor surface the corpus leans on hardest:
  # 83 titles reference FullCanvas, 74 DirectGraphics, 73 DirectUtils, 14
  # Sound and 10 DeviceControl.  A vendor class that is missing is caught by
  # the title and worked around, but a vendor METHOD that is missing is a
  # NoSuchMethodError in the middle of a frame - which is what the audit of
  # the javadoc turned up (thirteen of them, one per family).
  add_test(NAME check_nokiademo
           COMMAND ${CMAKE_COMMAND} -E env
                   NJ_BIN=$<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_nokiademo.sh
                   ${NJ_FIXTURES}/nokiademo.jar)
  add_test(NAME check_corpus_size_retry
           COMMAND ${CMAKE_COMMAND} -E env
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_corpus_size_retry.sh
                   ${NJ_FIXTURES}/sizedemo.jar)
  set_tests_properties(check_corpus_size_retry PROPERTIES TIMEOUT 300)
  add_test(NAME check_flat_wording
           COMMAND ${CMAKE_COMMAND} -E env
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_flat_wording.sh
                   ${NJ_FIXTURES}/flatdemo.jar)
  set_tests_properties(check_flat_wording PROPERTIES TIMEOUT 300)
  # The container probe against the .m3g files real games ship.  Skips when
  # the corpus is absent (tests/games/ is gitignored), which is why it is
  # registered unconditionally: a clone without games still has to configure.
  add_test(NAME check_m3g_reals
           COMMAND ${CMAKE_COMMAND} -E env
                   NJ_M3G_PROBE=$<TARGET_FILE:nj_m3g_probe>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_m3g_reals.sh)
  set_tests_properties(check_m3g_reals PROPERTIES TIMEOUT 900)
  add_test(NAME check_hang_teardown
           COMMAND ${CMAKE_COMMAND} -E env
                   NJ_BIN=$<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_hang_teardown.sh
                   ${NJ_FIXTURES}/hangdemo.jar)
  set_tests_properties(check_hang_teardown PROPERTIES TIMEOUT 120)

  add_test(NAME check_stack_trace
           COMMAND ${CMAKE_COMMAND} -E env
                   NJ_BIN=$<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_stack_trace.sh
                   ${NJ_FIXTURES}/excdemo.jar)
  set_tests_properties(check_stack_trace PROPERTIES TIMEOUT 120)

  # A title that throws from paint() on every frame must still stop at the
  # frame budget; the budget used to be compared against frames painted.
  add_test(NAME check_paint_budget
           COMMAND ${CMAKE_COMMAND} -E env
                   NJ_BIN=$<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_paint_budget.sh
                   ${NJ_FIXTURES}/paintthrow.jar)
  set_tests_properties(check_paint_budget PROPERTIES TIMEOUT 120)
endif()

add_test(NAME check_splash_budget
           COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_splash_budget.sh
                   $<TARGET_FILE:nj2me-cli> ${NJ_FIXTURES}/blockdemo.jar)
  set_tests_properties(check_splash_budget PROPERTIES TIMEOUT 120)
endif()

# Both of these drive generated JARs, and nj_add_test() deliberately keeps
# nj_fixtures out of a plain build (see the comment there).  Register them
# only when the fixture is actually on disk: on a fresh clone without
# `--target fixtures` they would otherwise fail with "no fixture at ...",
# which reads as a runtime defect when nothing was ever run.  A test that
# did not run must not look like a test that failed.
if(EXISTS ${NJ_FIXTURES}/gamedemo.jar)
  add_test(NAME test_observed_ports
           COMMAND ${CMAKE_COMMAND} -E env NJ_BIN=$<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_observed.sh
                   ${NJ_FIXTURES}/gamedemo.jar)
  set_tests_properties(test_observed_ports PROPERTIES TIMEOUT 120)
endif()
if(EXISTS ${NJ_FIXTURES}/loopdemo.jar)
  # A MIDlet that runs its own frame loop inside startApp() must still
  # present frames; 仙剑奇侠传完美版 does exactly that.
  add_test(NAME test_loop_frames
           COMMAND ${CMAKE_COMMAND} -E env NJ_BIN=$<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_loopdemo.sh
                   ${NJ_FIXTURES}/loopdemo.jar)
  set_tests_properties(test_loop_frames PROPERTIES TIMEOUT 120)
  # A manual snapshot must also work on that shape: --save-state starts the
  # MIDlet as a VM thread so the scheduler parks it at a frame boundary and
  # nj_vm_can_save() has a representable point to snapshot (before that the
  # synchronous startApp() spent the whole budget inside one C call).
  add_test(NAME check_state_loop
           COMMAND ${CMAKE_COMMAND} -E env NJ_BIN=$<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_state_loop.sh
                   ${NJ_FIXTURES}/loopdemo.jar)
  set_tests_properties(check_state_loop PROPERTIES TIMEOUT 120)
  # --stats-every prints the counter line every N frames so a long run can be
  # watched for heap growth instead of only reading the final counters.
  add_test(NAME check_stats_every
           COMMAND ${CMAKE_COMMAND} -E env
                   NJ_BIN=$<TARGET_FILE:nj2me-cli>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_stats_every.sh
                   ${NJ_FIXTURES}/loopdemo.jar)
  set_tests_properties(check_stats_every PROPERTIES TIMEOUT 120)
endif()
nj_add_test(test_directgraphics tests/test_directgraphics.c)
nj_add_test(test_directgraphics_bytes tests/test_directgraphics_bytes.c --bounded)
nj_add_test(test_directgraphics_shapes tests/test_directgraphics_shapes.c)
nj_add_test(test_directutils tests/test_directutils.c)
nj_add_test(test_image_decode tests/test_image_decode.c)
nj_add_test(test_clip tests/test_clip.c)
nj_add_test(test_blocked_init tests/test_blocked_init.c ${NJ_FIXTURES})
# A quit request is an end, not a failed construction: closing the port's
# window while a MIDlet is still in its constructor (Doom 3 runs the whole
# game there) must report the stop, not a java/lang/InternalError.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_quit_stop.c")
  nj_add_test(test_quit_stop tests/test_quit_stop.c ${NJ_FIXTURES})
else()
  message(WARNING "tests/test_quit_stop.c is absent; skipping test_quit_stop")
endif()
nj_add_test(test_vm        tests/test_vm.c
            ${NJ_FIXTURES}/hello.jar HelloWorld "wideargs ok")
if(EXISTS ${NJ_FIXTURES}/fullcndemo.jar
   AND EXISTS ${NJ_FIXTURES}/fullcanvas_only.jar)
  # A MIDlet JAR may carry its own FullCanvas extending FullCn.  Replacing the
  # built-in FullCanvas (rather than adding a duplicate class) is what makes
  # 3DFerrari's `checkcast FullCn` succeed; a JAR without FullCn must keep the
  # built-in Nokia class.
  add_test(NAME test_fullcanvas_override
           COMMAND test_vm ${NJ_FIXTURES}/fullcndemo.jar FullCanvasDemo "OVERRIDE-OK")
  add_test(NAME test_fullcanvas_builtin
           COMMAND test_vm ${NJ_FIXTURES}/fullcanvas_only.jar BuiltinProbe "BUILTIN-OK")
  set_tests_properties(test_fullcanvas_override test_fullcanvas_builtin
    PROPERTIES WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endif()
nj_add_test(test_cp_cache tests/test_cp_cache.c)

# A malformed class file must come back as a Java exception - never as a
# crash and never as a hang.  The fixture is checked in (tests/fixtures/ is
# generated, so it is force-added) and tools/make_fuzz_fixture.sh rebuilds
# it byte-for-byte; see tests/test_class_hardening.c for the mechanisms.
if(EXISTS ${NJ_FIXTURES}/hardening_malformed.jar)
  nj_add_test(test_class_hardening tests/test_class_hardening.c
              ${NJ_FIXTURES}/hardening_malformed.jar)
endif()

# The JIT engine seam: the null engine must be observationally identical to
# the interpreter, and an installed engine must actually be entered.  The test
# self-skips when NJ_ENABLE_ENGINE=0, so both configurations stay green.
if(EXISTS ${NJ_FIXTURES}/bench.jar)
  nj_add_test(test_engine tests/test_engine.c ${NJ_FIXTURES}/bench.jar)
endif()
