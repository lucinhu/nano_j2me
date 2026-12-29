/* A batch shares one immutable appearance and one screen-space cut.
 * Both CPUs visit commands in submission order, writing disjoint rows.
 * A per-triangle cut would race on overlapping geometry. */
enum { M3G_BATCH_SIZE = 32 };
typedef struct {
    float xy[6], st[6], inv[3];
    double depth[3];
    nj_u4 rgb[3], rgb2[3];
} m3g_command;

typedef struct {
    m3g_sw *sw;
    int textured, twosided, cut;
    nj_u4 count, drawn[2];
    m3g_command commands[M3G_BATCH_SIZE];
} m3g_batch;

/* Small primitives spend more time setting up planes than shading. A
 * two-band split can still pay if most setups run on just one worker.
 * For these batches try the centre of their bounds, so two rows of
 * primitives can split at the gap even with asymmetric centroids. */
static int sw_batch_split_small(m3g_batch *b, float low, float high)
{
    int cut = (int)(low + (high - low) * 0.5f + 0.5f);
    nj_u4 above = 0, below = 0;
    for (nj_u4 i = 0; i < b->count; ++i) {
        const float *xy = b->commands[i].xy;
        if (xy[1] < cut && xy[3] < cut && xy[5] < cut) ++above;
        if (xy[1] >= cut && xy[3] >= cut && xy[5] >= cut) ++below;
    }
    if (4 * above < b->count || 4 * below < b->count ||
        4 * (above + below) < 3 * b->count) return 0;
    b->cut = cut;
    return 1;
}

static void sw_batch_work(void *context, nj_u4 part)
{
    m3g_batch *b = (m3g_batch *)context;
    nj_u4 mask = 0;
    for (nj_u4 i = 0; i < b->count; ++i) {
        const m3g_command *c = &b->commands[i];
        /* The batch was already culled. Skip the other band's geometry
         * before entering the large triangle setup and double checks. */
        float cut = (float)b->cut;
        if (part ? (c->xy[1] < cut && c->xy[3] < cut && c->xy[5] < cut)
                 : (c->xy[1] >= cut && c->xy[3] >= cut && c->xy[5] >= cut))
            continue;
        if (sw_tri_band(b->sw, c->xy, c->inv, c->depth, c->st, b->textured,
                        c->rgb, c->rgb2, b->twosided, (int)part, b->cut))
            mask |= (nj_u4)1 << i;
    }
    b->drawn[part] = mask;
}

static nj_u4 sw_batch_flush(nj_vm *vm, m3g_batch *b)
{
    nj_u4 drawn = 0;
    if (b->count < 4) {
        /* Tiny tails and individual large triangles keep the existing
         * area threshold and per-triangle load split. */
        for (nj_u4 i = 0; i < b->count; ++i) {
            const m3g_command *c = &b->commands[i];
            drawn += sw_tri(vm, b->sw, c->xy, c->inv, c->depth, c->st, b->textured,
                            c->rgb, c->rgb2, b->twosided);
        }
    } else {
        /* Follow the geometry, not the centre of the display. A mesh
         * can occupy just a few rows near the top of the viewport. */
        float total = 0.0f, weights = 0.0f, work = 0.0f;
        int top = b->sw->vy, bottom = top + b->sw->vh;
        int left = b->sw->vx, right = left + b->sw->vw;
        float low = (float)bottom, high = (float)top;
        for (nj_u4 i = 0; i < b->count; ++i) {
            const float *xy = b->commands[i].xy;
            /* Estimate the covered pixels by the smaller of triangle
             * area and clipped box. Long diagonal edges and off-screen
             * triangles otherwise dominate the split. */
            float area = (xy[2]-xy[0])*(xy[5]-xy[1]) -
                         (xy[4]-xy[0])*(xy[3]-xy[1]);
            float tri = 0.5f * fabsf(area);
            float lx = sw_coord_max((float)left,
                sw_coord_min(sw_coord_min(xy[0], xy[2]), xy[4]));
            float hx = sw_coord_min((float)right,
                sw_coord_max(sw_coord_max(xy[0], xy[2]), xy[4]));
            float ly = sw_coord_max((float)top,
                sw_coord_min(sw_coord_min(xy[1], xy[3]), xy[5]));
            float hy = sw_coord_min((float)bottom,
                sw_coord_max(sw_coord_max(xy[1], xy[3]), xy[5]));
            if (hx > lx && hy > ly) {
                float box = (hx-lx)*(hy-ly);
                float visible = tri < box ? tri : box;
                /* Balance the rows the rasterizer visits, including a
                 * fixed setup cost for each nonempty primitive. */
                float weight = visible + 72.0f;
                work += visible;
                total += (ly + hy) * (0.5f * weight);
                weights += weight;
                low = sw_coord_min(low, ly);
                high = sw_coord_max(high, hy);
            }
        }
        /* Medium batches also pay for a handoff if each worker gets
         * enough rows. For thin strips prefer to separate whole primitives
         * instead of repeating the setup on both CPUs. */
        int split = work >= 8192.0f || (work >= 2304.0f && high - low >= 16.0f);
        if (split) {
            float mean = total / weights + 0.5f;
            b->cut = mean >= (float)bottom ? bottom : (int)mean;
        } else if (b->count >= 16 && work >= 400.0f) {
            split = sw_batch_split_small(b, low, high);
        }
        if (split) {
            vm->port->parallel_for(vm->port->ud, sw_batch_work, b, 2u);
            /* A triangle spanning both halves still counts only once. */
            nj_u4 mask = b->drawn[0] | b->drawn[1];
            while (mask) { ++drawn; mask &= mask - 1u; }
        } else {
            /* Not enough work to pay for a cross-core handoff. Run serially,
             * but through sw_tri so an individually large triangle still
             * keeps its own per-triangle decision. */
            for (nj_u4 i = 0; i < b->count; ++i) {
                const m3g_command *c = &b->commands[i];
                drawn += sw_tri(vm, b->sw, c->xy, c->inv, c->depth, c->st, b->textured,
                                c->rgb, c->rgb2, b->twosided);
            }
        }
    }
    b->count = 0;
    return drawn;
}
