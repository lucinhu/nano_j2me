# ---- end to end: run a whole MIDlet and assert on what it rendered ----
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_play.c)
  nj_add_test(test_play tests/test_play.c ${NJ_FIXTURES}/gamedemo.jar)
  nj_add_test(test_fullscreen tests/test_fullscreen.c ${NJ_FIXTURES}/fsorder.jar)

  # Does input actually reach the game?  This is the only test that can tell a
  # MIDlet which responds to the keypad from one that is merely alive, and it
  # needs the keysdemo fixture because a real game animates on its own and
  # would make the comparison meaningless.
  if(NJ_JAVAC)
    add_test(NAME test_input_effect
      COMMAND ${CMAKE_COMMAND} -E env NJ_FRAMES=400 NJ_INKEY=150
              ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_input_effect.sh
              ${NJ_FIXTURES}/keysdemo.jar)
    set_tests_properties(test_input_effect PROPERTIES TIMEOUT 180)
    # Pointer input, from the same fixture: the script drives a press, two
    # drags and a release, and the check asserts that a drag reaches
    # pointerDragged rather than arriving as another pointerPressed - which is
    # what it did until the event kind stopped being tested for truthiness.
    add_test(NAME test_pointer
      COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_pointer.sh
              ${NJ_FIXTURES}/keysdemo.jar $<TARGET_FILE:nj2me-cli>)
    set_tests_properties(test_pointer PROPERTIES TIMEOUT 180)
    # ... and the third question, which neither of the two above can ask: not
    # "did a key arrive" but "did the RIGHT key arrive".  Every arrow and FIRE
    # press used to reach the MIDlet as the port's own enum number (UP = 13)
    # instead of the MIDP code (UP = -1), because nj_midp.h's MIDP macros
    # shared their names with the nj_port.h enum and shadowed it.  The fixture
    # prints the code it was handed, so this compares against Canvas's numbers.
    add_test(NAME test_key_codes
      COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_key_codes.sh
              ${NJ_FIXTURES}/keysdemo.jar)
    set_tests_properties(test_key_codes PROPERTIES TIMEOUT 180)
    # JSR 179: the location fixture drives the emulated provider and every
    # value class through real bytecode, and the check asserts the markers.
    add_test(NAME test_location
      COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_location.sh
              ${NJ_FIXTURES}/locationdemo.jar $<TARGET_FILE:nj2me-cli>)
    set_tests_properties(test_location PROPERTIES TIMEOUT 120)
    # Round 154: the remaining small Nokia UI families (Clipboard, global
    # indicators, tactile feedback, soft notifications, gestures) through real
    # bytecode; the fixture provokes two documented exceptions and catches them.
    add_test(NAME test_nokiaext
      COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_nokiaext.sh
              ${NJ_FIXTURES}/nokiaextdemo.jar $<TARGET_FILE:nj2me-cli>)
    set_tests_properties(test_nokiaext PROPERTIES TIMEOUT 120)
    add_test(NAME test_canvasitem
      COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_canvasitem.sh
              $<TARGET_FILE:nj2me-cli>)
    set_tests_properties(test_canvasitem PROPERTIES TIMEOUT 120)
    # Round 163: the Siemens mobile extended APIs (Layer/LayerManager/Sprite/
    # ExtendedImage/Light) and Connector.openInputStream("resource:...") -
    # real bytecode, sprite and layer pixels, and the JAR-own resource read.
    add_test(NAME test_siemens
      COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_siemens.sh
              $<TARGET_FILE:nj2me-cli>)
    set_tests_properties(test_siemens PROPERTIES TIMEOUT 120)
    # Round 170: the first sizeChanged() must be delivered while the MIDlet
    # thread is still inside setCurrent(), not lazily on the first paint after
    # an application-started thread has run - NeonRunner's boot renderer was
    # lost to that reordering and the title painted a null exception forever.
    add_test(NAME test_sizeorder
      COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_sizeorder.sh
              $<TARGET_FILE:nj2me-cli>)
    set_tests_properties(test_sizeorder PROPERTIES TIMEOUT 120)
    # Round 190: Nokia TextEditor (CanvasItem) overlay and content API.
    add_test(NAME test_texteditor
      COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_texteditor.sh
              $<TARGET_FILE:nj2me-cli>)
    set_tests_properties(test_texteditor PROPERTIES TIMEOUT 120)
    # Round 171: Class.forName() must initialise the class (JVMS 5.5).
    # GoldenSolitaire's resource manager depends on it to size its archive
    # tables before the first paint; without it every paint threw AIOOBE.
    add_test(NAME test_classinit
      COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_classinit.sh
              $<TARGET_FILE:nj2me-cli>
              ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/classinitdemo.jar)
    set_tests_properties(test_classinit PROPERTIES TIMEOUT 120)
    # Round 175: the Sprint PCS carrier wrappers used by the Pac-Man archive.
    add_test(NAME test_sprint
      COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_sprint.sh
              $<TARGET_FILE:nj2me-cli>)
    set_tests_properties(test_sprint PROPERTIES TIMEOUT 120)
  endif()
  set_tests_properties(test_play PROPERTIES TIMEOUT 120)
endif()
