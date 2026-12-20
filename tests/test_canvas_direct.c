/* Regression: direct Canvas presentation must stay off once a GPU-owned
 * presenter is active.  A full-screen opaque Canvas at 2x is eligible, so only
 * the presenter policy can keep the screen-mirror expansion path. */
#define main display_serially_fixture_main
#include "test_display_serially.c"
#undef main

static const nj_surface *captured_hd;
static int captured_hd_count;

static void capture_hd(void *ud, const nj_surface *surface)
{
    (void)ud;
    captured_hd = surface;
    ++captured_hd_count;
}

static void present(nj_ref canvas)
{
    captured_hd = NULL;
    captured_hd_count = 0;
    (void)call(canvas, NJ_C_CANVAS, "repaint", "()V", NULL, NULL);
    frame();
}

int main(void)
{
#if !NJ_PRESENT_CANVAS_DIRECT
    puts("canvas_direct: direct Canvas presentation compiled out");
    return 0;
#else
    fixture f;
    nj_ref c;
    nj_surface *screen;
    nj_render_mirror *mirror;
    const nj_surface *screen_frame;

    if (!begin_render(&f, "direct Canvas present policy", 2, 1)) return 1;
    CHECK(f.vm->render_quality.scale == 2);
    CHECK(f.vm->render_quality.ssaa == 1);
    f.port.display_hd = capture_hd;
    f.port.hd_present_any_surface = 1;
    f.port.hd_present_gpu = 0;

    screen = nj_midp_screen(f.vm);
    mirror = nj_midp_hd_target(f.vm, screen);
    CHECK(screen && mirror && mirror->target);
    if (!screen || !mirror || !mirror->target) { end(&f); return 1; }
    screen_frame = mirror->target;

    c = canvas(0);
    frame(); /* consume the initial setCurrent repaint */

    /* Baseline: a CPU-owned presenter may receive the Canvas companion. */
    present(c);
    CHECK(captured_hd_count == 1);
    CHECK(captured_hd && captured_hd != screen_frame);

    /* A GPU-owned presenter must fall back to the screen mirror. */
    f.port.hd_present_gpu = 1;
    present(c);
    CHECK(captured_hd_count == 1);
    CHECK(captured_hd == screen_frame);

    /* The documented port contract also disables direct presentation. */
    f.port.hd_present_gpu = 0;
    f.port.hd_present_any_surface = 0;
    present(c);
    CHECK(captured_hd_count == 1);
    CHECK(captured_hd == screen_frame);

    end(&f);
    printf("canvas_direct: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
#endif
}
