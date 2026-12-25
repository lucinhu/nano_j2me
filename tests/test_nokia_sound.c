/*
 * Nokia Sound frequency conversion and SoundListener callback arguments.
 * The listener must receive the Sound that changed and its new state; games
 * use both to select the channel that finished or stopped playing.
 */
#include <stdio.h>
#include <string.h>

#include "nj2me/nj.h"
#include "nj2me/nj_port_headless.h"

#include "nj_internal.h"
#include "nj_midp.h"

static int g_pass;
static int g_fail;

#define OK(cond, msg)                                                          \
    do {                                                                       \
        if (cond) {                                                            \
            g_pass++;                                                          \
        } else {                                                               \
            g_fail++;                                                          \
            printf("FAIL %d: %s\n", __LINE__, (msg));                          \
        }                                                                      \
    } while (0)

static nj_s4 const_of(nj_vm *vm, const char *name)
{
    nj_field *f = nj_field_lookup(vm, "com/nokia/mid/sound/Sound", name, "I", 1);

    return f ? nj_field_read_int(vm, NULL, f) : -9999;
}

static nj_s4 note_of(nj_vm *vm, nj_s4 freq)
{
    nj_value arg;
    nj_value ret;

    arg.i = freq;
    ret.i = -1;
    if (nj_call_static(vm, "com/nokia/mid/sound/Sound", "convertFreqToNote",
                       "(I)I", &arg, &ret) != NJ_OK) {
        return -1;
    }
    return ret.i;
}

#define SOUND "com/nokia/mid/sound/Sound"
#define LISTENER "com/nokia/mid/sound/SoundListener"

static nj_s4 gain_of(nj_vm *vm, nj_ref sound)
{
    nj_value ret;

    ret.i = -1;
    if (nj_call(vm, sound, SOUND, "getGain", "()I", NULL, &ret) != NJ_OK) {
        return -1;
    }
    return ret.i;
}

/* Read the hidden Player's VolumeControl level.  This is a white-box check
 * for the 0..255 Nokia gain to 0..100 MIDP level conversion; the level itself
 * is the only observable result of setGain(). */
static nj_s4 player_level_of(nj_vm *vm, nj_ref sound)
{
    nj_field *fp;
    nj_ref p;
    nj_ref name;
    nj_ref ctl;
    nj_u4 mark;
    nj_value a[2];
    nj_value outv;
    nj_status st;

    if (!vm || !sound) {
        return -1000;
    }
    fp = nj_field_lookup(vm, SOUND, "_nj_player",
                         "Ljavax/microedition/media/Player;", 0);
    if (!fp) {
        return -1001;
    }
    p = nj_field_read_ref(vm, sound, fp);
    if (!p) {
        return -1002;
    }
    mark = nj_root_mark(vm);
    name = nj_root(vm, nj_string_new(vm, "VolumeControl"));
    if (!name) {
        nj_root_release(vm, mark);
        return -1003;
    }
    a[0].r = name;
    outv.r = NULL;
    st = nj_call(vm, p, "javax/microedition/media/Player", "getControl",
                 "(Ljava/lang/String;)Ljavax/microedition/media/Control;",
                 a, &outv);
    if (st != NJ_OK || !outv.r) {
        if (nj_has_exception(vm)) {
            nj_clear_exception(vm);
        }
        nj_root_release(vm, mark);
        return -1004;
    }
    ctl = nj_root(vm, outv.r);
    outv.i = -1;
    st = nj_call(vm, ctl, "javax/microedition/media/control/VolumeControl",
                 "getLevel", "()I", NULL, &outv);
    if (nj_has_exception(vm)) {
        nj_clear_exception(vm);
    }
    nj_root_release(vm, mark);
    return st == NJ_OK ? outv.i : -1005;
}

static nj_ref g_expected_sound;
static nj_s4 g_expected_event;
static int g_notifications;

NJ_NATIVE_FN(sound_changed)
{
    nj_ref sound = NJ_ARG_REF(args, 0);
    nj_value state;
    (void)th;
    (void)ret;
    g_notifications++;
    OK(sound == g_expected_sound, "callback receives the Sound whose state changed");
    OK(NJ_ARG_INT(args, 1) == g_expected_event, "callback receives the new state");
    /* Only dereference a valid Sound, so the old broken callback produces an
     * assertion failure rather than crashing this regression fixture. */
    if (sound == g_expected_sound) {
        nj_gc_collect(vm);
        OK(nj_call(vm, sound, SOUND, "getState", "()I", NULL, &state) == NJ_OK,
           "the callback Sound survives collection");
        OK(state.i == g_expected_event, "getState agrees with the callback event");
    }
    return NJ_OK;
}

static void test_sound_listener(nj_vm *vm)
{
    static const nj_builtin_method methods[] = {
        {"soundStateChanged", "(L" SOUND ";I)V", NJ_ACC_PUBLIC}
    };
    static const nj_builtin_class def = {
        "test/NokiaSoundListener", "java/lang/Object", NJ_ACC_PUBLIC,
        NULL, 0, methods, 1
    };
    nj_class *cls = nj_class_create_builtin(vm, &def);
    nj_u4 mark = nj_root_mark(vm);
    nj_ref sound, listener;
    nj_value a[3];

    OK(cls != NULL, "create the native listener fixture");
    if (!cls) return;
    cls->methods[0].native = sound_changed;
    sound = nj_root(vm, nj_object_new(vm, SOUND));
    listener = nj_root(vm, nj_object_new(vm, def.name));
    OK(sound != NULL && listener != NULL, "create Sound and listener");
    if (!sound || !listener) goto done;
    a[0].bits = a[1].bits = a[2].bits = 0;
    a[0].i = 440; a[1].j = 100;
    OK(nj_call(vm, sound, SOUND, "<init>", "(IJ)V", a, NULL) == NJ_OK,
       "initialize a stopped Sound");
    OK(gain_of(vm, sound) == 255, "a new Sound has the default gain 255");
    a[0].i = 37;
    OK(nj_call(vm, sound, SOUND, "setGain", "(I)V", a, NULL) == NJ_OK,
       "setGain stores a new level");
    OK(gain_of(vm, sound) == 37, "getGain reports the new level");
    a[0].i = 440; a[1].j = 100;
    OK(nj_call(vm, sound, SOUND, "init", "(IJ)V", a, NULL) == NJ_OK,
       "re-initializing a Sound succeeds");
    OK(gain_of(vm, sound) == 37, "init does not discard the gain");
    a[0].r = listener;
    OK(nj_call(vm, sound, SOUND, "setSoundListener", "(L" LISTENER ";)V", a, NULL) == NJ_OK,
       "register the listener");
    g_expected_sound = sound;
    g_notifications = 0;
    g_expected_event = 0; /* SOUND_PLAYING, Nokia's actual value */
    a[0].i = 1;
    OK(nj_call(vm, sound, SOUND, "play", "(I)V", a, NULL) == NJ_OK,
       "play invokes the listener");
    OK(g_notifications == 1, "play sends one notification");
    OK(player_level_of(vm, sound) == 14,
       "play applies gain 37 as VolumeControl level 14");
    a[0].i = 200;
    OK(nj_call(vm, sound, SOUND, "setGain", "(I)V", a, NULL) == NJ_OK,
       "setGain on a live Sound succeeds");
    OK(player_level_of(vm, sound) == 78,
       "setGain 200 maps to VolumeControl level 78");
    g_expected_event = 1; /* SOUND_STOPPED */
    OK(nj_call(vm, sound, SOUND, "stop", "()V", NULL, NULL) == NJ_OK,
       "stop invokes the listener");
    OK(g_notifications == 2, "stop sends one notification");
    g_expected_event = 0;
    OK(nj_call(vm, sound, SOUND, "resume", "()V", NULL, NULL) == NJ_OK,
       "resume invokes the listener");
    OK(g_notifications == 3, "resume sends one notification");
    OK(!nj_has_exception(vm), "notifications leave no exception pending");
    a[0].r = NULL;
    OK(nj_call(vm, sound, SOUND, "setSoundListener", "(L" LISTENER ";)V",
               a, NULL) == NJ_OK,
       "clear the notification listener");
    OK(nj_call(vm, sound, SOUND, "release", "()V", NULL, NULL) == NJ_OK,
       "release the playing Sound");
    g_expected_sound = NULL;
done:
    nj_root_release(vm, mark);
}

static void test_sound_unparseable_data(nj_vm *vm)
{
    nj_u4 mark = nj_root_mark(vm);
    nj_ref sound = nj_root(vm, nj_object_new(vm, SOUND));
    nj_ref bytes = nj_root(vm, nj_byte_array_new(vm, 16));
    nj_value a[2];
    nj_value ret;

    OK(sound && bytes, "create uninitialized Sound and bad payload");
    if (!sound || !bytes) {
        nj_root_release(vm, mark);
        return;
    }
    memset(nj_array_data(bytes), 'X', 16);
    a[0].r = bytes;
    a[1].i = 1;                         /* FORMAT_TONE */
    OK(nj_call(vm, sound, SOUND, "<init>", "([BI)V", a, NULL) == NJ_OK,
       "unparseable tone data does not throw from the constructor");
    OK(!nj_has_exception(vm), "unparseable data leaves no exception");
    ret.i = -1;
    {
        nj_status st = nj_call(vm, sound, SOUND, "getState", "()I", NULL, &ret);
        OK(st == NJ_OK && ret.i == 3,
           "unparseable tone data reports SOUND_UNINITIALIZED");
    }
    nj_root_release(vm, mark);
}

static void test_sound_tone_data(nj_vm *vm, nj_port *port)
{
    /* Rayman 3's first tone data: command length 2, ringing tone -> sound,
     * basic song with no title and one short pattern. */
    static const nj_u1 ott[] = {
        0x02, 0x4a, 0x3a, 0x40, 0x04, 0x00, 0x13, 0x18, 0xc5, 0x15,
        0xa1, 0x6a, 0x18, 0xa2, 0xc8, 0xd0, 0x9d, 0x00, 0x00
    };
    static const nj_builtin_method methods[] = {
        {"soundStateChanged", "(L" SOUND ";I)V", NJ_ACC_PUBLIC}
    };
    static const nj_builtin_class def = {
        "test/NokiaSoundDataListener", "java/lang/Object", NJ_ACC_PUBLIC,
        NULL, 0, methods, 1
    };
    nj_class *cls = nj_class_create_builtin(vm, &def);
    nj_u4 mark;
    nj_ref sound = NULL;
    nj_ref listener = NULL;
    nj_ref bytes = NULL;
    nj_value a[2];
    nj_value ret;
    long before;
    int i;
    int ended = 0;

    OK(cls != NULL, "create the tone-data listener fixture");
    if (!cls) {
        return;
    }
    cls->methods[0].native = sound_changed;
    mark = nj_root_mark(vm);
    sound = nj_root(vm, nj_object_new(vm, SOUND));
    listener = nj_root(vm, nj_object_new(vm, def.name));
    bytes = nj_root(vm, nj_byte_array_new(vm, (nj_u4)sizeof(ott)));
    OK(sound != NULL && listener != NULL && bytes != NULL,
       "create tone-data Sound, listener and payload");
    if (!sound || !listener || !bytes) {
        goto done;
    }
    memcpy(nj_array_data(bytes), ott, sizeof(ott));
    a[0].r = bytes;
    a[1].i = 1;                         /* FORMAT_TONE */
    OK(nj_call(vm, sound, SOUND, "<init>", "([BI)V", a, NULL) == NJ_OK,
       "initialize Sound from Rayman 3 tone data");
    a[0].r = listener;
    OK(nj_call(vm, sound, SOUND, "setSoundListener", "(L" LISTENER ";)V",
               a, NULL) == NJ_OK,
       "register the tone-data listener");
    g_expected_sound = sound;
    g_expected_event = 0;
    g_notifications = 0;
    before = nj_port_headless_pcm_frames(port);
    a[0].i = 1;
    OK(nj_call(vm, sound, SOUND, "play", "(I)V", a, NULL) == NJ_OK,
       "play tone data through a media Player");
    OK(g_notifications == 1, "tone-data play sends one notification");
    g_expected_event = 1;
    for (i = 0; i < 20000; i++) {
        nj_media_frame(vm);
        if (g_notifications >= 2) {
            ended = 1;
            break;
        }
        if (nj_has_exception(vm)) {
            break;
        }
    }
    OK(ended, "the tone data reaches endOfMedia");
    OK(g_notifications == 2,
       "natural completion reports STOPPED once without a duplicate");
    ret.i = -1;
    if (nj_call(vm, sound, SOUND, "getState", "()I", NULL, &ret) == NJ_OK) {
        OK(ret.i == 1, "the finished Sound reports STOPPED");
    }
    for (i = 0; i < 3; i++) {
        nj_media_frame(vm);
    }
    OK(g_notifications == 2, "later frames do not repeat the end callback");
    OK(nj_port_headless_pcm_frames(port) > before,
       "tone data renders PCM");
    OK(!nj_has_exception(vm), "tone-data playback leaves no exception");
done:
    if (nj_has_exception(vm)) {
        nj_clear_exception(vm);
    }
    if (sound) {
        a[0].r = NULL;
        (void)nj_call(vm, sound, SOUND, "setSoundListener",
                      "(L" LISTENER ";)V", a, NULL);
        (void)nj_call(vm, sound, SOUND, "release", "()V", NULL, NULL);
    }
    g_expected_sound = NULL;
    nj_root_release(vm, mark);
}

int main(void)
{
    nj_port port;
    nj_vm *vm;
    nj_class *cls;

    printf("== nano_j2me Nokia Sound.convertFreqToNote test ==\n");

    memset(&port, 0, sizeof(port));
    if (nj_port_headless(&port) != NJ_OK) {
        fprintf(stderr, "cannot start the headless port\n");
        return 2;
    }
    vm = nj_vm_create(&port, 2u * 1024u * 1024u);
    if (!vm) {
        fprintf(stderr, "cannot create the VM\n");
        nj_port_shutdown(&port);
        return 2;
    }

    cls = nj_class_resolve(vm, "com/nokia/mid/sound/Sound");
    OK(cls != NULL, "the Sound class comes from the Nokia extension");

    /* The state constants come from Nokia's own class library: a MIDlet that
     * compares getState() with SOUND_PLAYING must see the pair a handset gave. */
    OK(const_of(vm, "SOUND_PLAYING") == 0, "SOUND_PLAYING is 0");
    OK(const_of(vm, "SOUND_STOPPED") == 1, "SOUND_STOPPED is 1");
    OK(const_of(vm, "SOUND_UNINITIALIZED") == 3, "SOUND_UNINITIALIZED is 3");

    /* A4 is 440 Hz and MIDI 69; note 0 is 8.176 Hz, so 8.176 kHz is 120. */
    OK(note_of(vm, 440) == 69, "440 Hz is MIDI note 69");
    OK(note_of(vm, 880) == 81, "880 Hz is one octave up (81)");
    OK(note_of(vm, 8176) == 120, "8.176 kHz is MIDI note 120");
    OK(note_of(vm, 0) == 0, "zero frequency clamps to note 0");
    OK(note_of(vm, -5) == 0, "a negative frequency clamps to note 0");

    test_sound_listener(vm);
    test_sound_tone_data(vm, &port);
    test_sound_unparseable_data(vm);

    nj_vm_destroy(vm);
    nj_port_shutdown(&port);

    printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
