/*
 * nano_j2me - nj_bmp.c
 *
 * From-scratch BMP decoder for javax.microedition.lcdui.Image.
 *
 * Why this file exists
 * --------------------
 * MIDP does not mandate BMP, but corpus games shipped Windows artwork with a
 * .png or .bmp name and a "BM" header.  tests/games/歪歪隋唐英雄传_11206.jar's
 * /mt.png is a 1x1 24-bit BMP.  Before this decoder the runtime answered with
 * "this runtime has no BMP decoder", the MIDlet swallowed the exception and
 * painted a null Image.
 *
 * What is supported
 * -----------------
 *   - BITMAPCOREHEADER (12) and BITMAPINFOHEADER and later (40, 52, 56, 108,
 *     124), bottom-up and top-down.
 *   - Uncompressed 1, 4, 8, 16, 24 and 32 bpp; palette and BI_BITFIELDS masks
 *     (including the embedded masks of V4/V5 headers and BC_ALPHABITFIELDS).
 *   - RLE8 and RLE4, including absolute runs and deltas.
 *   - Mask-based alpha for 16/32-bit files.  A 32-bit BI_RGB file is opaque,
 *     as Windows draws it, rather than transparent because its unused high
 *     byte is zero.
 *
 * What is deliberately not
 * ------------------------
 *   - Colour profiles, gamma correction and embedded images (BMP V5 profiles
 *     are ignored).
 *   - Output is always NJ_PIXFMT_ARGB8888, stride == width, 0xAARRGGBB.
 *   - No input is trusted: every header, palette index, row offset, RLE count
 *     and delta is bounds-checked before it touches memory.
 */
#include "nj2me/nj_codec.h"

#include <string.h>

#if NJ_ENABLE_BMP

/*
 * Same canvas budget as PNG and GIF.  A BMP header can claim a bitmap larger
 * than the host can allocate; refuse that from the header, before creating
 * the image.
 */
#define BMP_MAX_PIXELS  ((nj_u8)4096u * 4096u)

#define BMP_PARSE_OK       0
#define BMP_PARSE_BAD       1
#define BMP_PARSE_TOO_BIG   2

typedef struct bmp_header {
    nj_u4 width;
    nj_u4 height;
    nj_u4 pixel_offset;
    nj_u4 palette_offset;
    nj_u4 palette_entries;
    nj_u4 entry_size;
    nj_u4 stride;          /* only for uncompressed */
    nj_u4 file_size;
    nj_u4 r_mask;
    nj_u4 g_mask;
    nj_u4 b_mask;
    nj_u4 a_mask;
    nj_u4 bpp;
    nj_u4 comp;
    int   top_down;
} bmp_header;

static nj_u4 bmp_u16(const nj_u1 *p)
{
    return (nj_u4)p[0] | ((nj_u4)p[1] << 8);
}

static nj_u4 bmp_u32(const nj_u1 *p)
{
    return (nj_u4)p[0] | ((nj_u4)p[1] << 8) |
           ((nj_u4)p[2] << 16) | ((nj_u4)p[3] << 24);
}

static int bmp_parse(const void *data, nj_u4 size, bmp_header *b)
{
    const nj_u1 *p = (const nj_u1 *)data;
    nj_u4 dib;
    nj_u4 planes;
    nj_u4 comp;
    nj_u4 clr_used = 0u;
    nj_u4 width;
    nj_u4 uh;
    nj_u4 height;
    nj_u4 pixel_offset;
    nj_u4 extra_masks = 0u;
    int top_down = 0;

    if (!p || size < 26u || p[0] != 'B' || p[1] != 'M') {
        return BMP_PARSE_BAD;
    }
    memset(b, 0, sizeof(*b));
    b->file_size = size;
    pixel_offset = bmp_u32(p + 10);
    dib = bmp_u32(p + 14);

    if (dib == 12u) {
        width = bmp_u16(p + 18);
        height = bmp_u16(p + 20);
        planes = bmp_u16(p + 22);
        b->bpp = bmp_u16(p + 24);
        comp = 0u;
        b->entry_size = 3u;
    } else if (dib >= 40u) {
        if (dib > size - 14u) {
            return BMP_PARSE_BAD;
        }
        width = bmp_u32(p + 18);
        uh = bmp_u32(p + 22);
        planes = bmp_u16(p + 26);
        b->bpp = bmp_u16(p + 28);
        comp = bmp_u32(p + 30);
        clr_used = bmp_u32(p + 46);
        b->entry_size = 4u;
        if (uh & 0x80000000u) {
            top_down = 1;
            height = (~uh) + 1u;
        } else {
            height = uh;
        }
    } else {
        return BMP_PARSE_BAD;
    }

    if (planes != 1u) {
        return BMP_PARSE_BAD;
    }
    if (width == 0u || width > 0x7FFFFFFFu ||
        height == 0u || height > 0x7FFFFFFFu) {
        return BMP_PARSE_BAD;
    }
    if ((nj_u8)width * (nj_u8)height > BMP_MAX_PIXELS) {
        return BMP_PARSE_TOO_BIG;
    }
    if (b->bpp != 1u && b->bpp != 4u && b->bpp != 8u &&
        b->bpp != 16u && b->bpp != 24u && b->bpp != 32u) {
        return BMP_PARSE_BAD;
    }
    if (comp == 1u) {
        if (b->bpp != 8u) {
            return BMP_PARSE_BAD;
        }
    } else if (comp == 2u) {
        if (b->bpp != 4u) {
            return BMP_PARSE_BAD;
        }
    } else if (comp == 3u || comp == 6u) {
        if (b->bpp != 16u && b->bpp != 32u) {
            return BMP_PARSE_BAD;
        }
    } else if (comp != 0u) {
        return BMP_PARSE_BAD;
    }

    /*
     * V4/V5 carry masks inside the DIB header.  A 40-byte header with
     * BI_BITFIELDS/BI_ALPHABITFIELDS carries them right after it, before the
     * palette.  Everything else gets the Windows defaults for BI_RGB.
     */
    if (dib >= 52u) {
        b->r_mask = bmp_u32(p + 14u + 40u);
        b->g_mask = bmp_u32(p + 14u + 44u);
        b->b_mask = bmp_u32(p + 14u + 48u);
        if (dib >= 56u) {
            b->a_mask = bmp_u32(p + 14u + 52u);
        }
    } else if (dib == 40u && (comp == 3u || comp == 6u)) {
        extra_masks = (comp == 6u) ? 16u : 12u;
        if ((nj_u8)14u + (nj_u8)dib + (nj_u8)extra_masks > (nj_u8)size) {
            return BMP_PARSE_BAD;
        }
        b->r_mask = bmp_u32(p + 14u + 40u);
        b->g_mask = bmp_u32(p + 14u + 44u);
        b->b_mask = bmp_u32(p + 14u + 48u);
        if (comp == 6u) {
            b->a_mask = bmp_u32(p + 14u + 52u);
        }
    }
    if (b->bpp == 16u || b->bpp == 32u) {
        if (b->r_mask == 0u && b->g_mask == 0u && b->b_mask == 0u &&
            comp == 0u) {
            if (b->bpp == 16u) {
                b->r_mask = 0x7C00u;
                b->g_mask = 0x03E0u;
                b->b_mask = 0x001Fu;
            } else {
                b->r_mask = 0x00FF0000u;
                b->g_mask = 0x0000FF00u;
                b->b_mask = 0x000000FFu;
            }
        }
        if (b->r_mask == 0u || b->g_mask == 0u || b->b_mask == 0u ||
            (comp == 6u && b->a_mask == 0u)) {
            return BMP_PARSE_BAD;
        }
    } else if (b->bpp == 24u) {
        b->r_mask = 0x00FF0000u;
        b->g_mask = 0x0000FF00u;
        b->b_mask = 0x000000FFu;
        b->a_mask = 0u;
    } else {
        b->a_mask = 0u;
    }

    b->width = width;
    b->height = height;
    b->comp = comp;
    b->top_down = top_down;
    b->pixel_offset = pixel_offset;
    b->palette_offset = 14u + dib + extra_masks;

    if (b->bpp <= 8u) {
        nj_u4 max_entries = 1u << b->bpp;
        nj_u4 entries = clr_used ? clr_used : max_entries;
        nj_u4 pal_bytes;

        if (entries > max_entries || entries > 256u) {
            return BMP_PARSE_BAD;
        }
        pal_bytes = entries * b->entry_size;
        if (b->palette_offset > size ||
            pal_bytes > size - b->palette_offset) {
            return BMP_PARSE_BAD;
        }
        if (pixel_offset < b->palette_offset + pal_bytes) {
            return BMP_PARSE_BAD;
        }
        b->palette_entries = entries;
    } else {
        if (pixel_offset < b->palette_offset) {
            return BMP_PARSE_BAD;
        }
        b->palette_entries = 0u;
    }
    if (pixel_offset >= size) {
        return BMP_PARSE_BAD;
    }

    if (comp == 0u || comp == 3u || comp == 6u) {
        nj_u8 stride = (((nj_u8)width * (nj_u8)b->bpp + 31u) / 32u) * 4u;
        nj_u8 need = stride * (nj_u8)height;

        if (stride > 0xFFFFFFFFu ||
            need > (nj_u8)(size - pixel_offset)) {
            return BMP_PARSE_BAD;
        }
        b->stride = (nj_u4)stride;
    }
    return BMP_PARSE_OK;
}

static nj_u4 bmp_field(nj_u4 v, nj_u4 mask)
{
    nj_u4 m = mask;
    nj_u4 val;
    unsigned shift = 0u;
    unsigned bits = 0u;

    if (mask == 0u) {
        return 0u;
    }
    while ((m & 1u) == 0u) {
        m >>= 1;
        shift++;
    }
    while ((m & 1u) != 0u) {
        m >>= 1;
        bits++;
    }
    val = (v & mask) >> shift;
    if (bits >= 8u) {
        return val >> (bits - 8u);
    }
    if (bits == 0u) {
        return 0u;
    }
    {
        nj_u4 maxv = (1u << bits) - 1u;
        return (val * 255u + maxv / 2u) / maxv;
    }
}

static nj_u4 bmp_pal_color(const nj_u1 *p, const bmp_header *b, nj_u4 idx)
{
    const nj_u1 *e = p + b->palette_offset + idx * b->entry_size;
    return 0xFF000000u | ((nj_u4)e[2] << 16) |
           ((nj_u4)e[1] << 8) | (nj_u4)e[0];
}

static void bmp_store(const bmp_header *b, nj_u4 *pixels,
                      nj_u4 x, nj_u4 fy, nj_u4 px)
{
    nj_u4 y = b->top_down ? fy : (b->height - 1u - fy);
    pixels[y * b->width + x] = px;
}

static int bmp_uncompressed(const nj_u1 *p, const bmp_header *b,
                            nj_u4 *pixels)
{
    nj_u4 y;

    for (y = 0u; y < b->height; y++) {
        nj_u4 src_row = b->top_down ? y : (b->height - 1u - y);
        const nj_u1 *row = p + b->pixel_offset +
                           (nj_u4)((nj_u8)src_row * (nj_u8)b->stride);
        nj_u4 *dst = pixels + (nj_u4)((nj_u8)y * (nj_u8)b->width);
        nj_u4 x;

        for (x = 0u; x < b->width; x++) {
            if (b->bpp <= 8u) {
                nj_u4 bit = x * b->bpp;
                nj_u1 byte = row[bit >> 3];
                nj_u4 idx = ((nj_u4)byte >>
                             (8u - b->bpp - (bit & 7u))) &
                            ((1u << b->bpp) - 1u);
                if (idx >= b->palette_entries) {
                    return 0;
                }
                dst[x] = bmp_pal_color(p, b, idx);
            } else if (b->bpp == 16u) {
                nj_u4 v = (nj_u4)row[x * 2u] |
                          ((nj_u4)row[x * 2u + 1u] << 8);
                nj_u4 px = 0xFF000000u |
                           (bmp_field(v, b->r_mask) << 16) |
                           (bmp_field(v, b->g_mask) << 8) |
                           bmp_field(v, b->b_mask);
                if (b->a_mask != 0u) {
                    px = (px & 0x00FFFFFFu) |
                         (bmp_field(v, b->a_mask) << 24);
                }
                dst[x] = px;
            } else if (b->bpp == 24u) {
                dst[x] = 0xFF000000u |
                         ((nj_u4)row[x * 3u + 2u] << 16) |
                         ((nj_u4)row[x * 3u + 1u] << 8) |
                         (nj_u4)row[x * 3u];
            } else {
                nj_u4 v = bmp_u32(row + x * 4u);
                nj_u4 px = 0xFF000000u |
                           (bmp_field(v, b->r_mask) << 16) |
                           (bmp_field(v, b->g_mask) << 8) |
                           bmp_field(v, b->b_mask);
                if (b->a_mask != 0u) {
                    px = (px & 0x00FFFFFFu) |
                         (bmp_field(v, b->a_mask) << 24);
                }
                dst[x] = px;
            }
        }
    }
    return 1;
}

static int bmp_rle(const nj_u1 *p, const bmp_header *b, nj_u4 *pixels)
{
    const nj_u1 *s = p + b->pixel_offset;
    nj_u4 limit = b->file_size - b->pixel_offset;
    nj_u4 pos = 0u;
    nj_u4 x = 0u;
    nj_u4 fy = 0u;

    while (pos < limit) {
        nj_u1 cnt;
        nj_u1 val;

        if (fy > b->height || limit - pos < 2u) {
            return 0;
        }
        cnt = s[pos++];
        val = s[pos++];
        if (cnt != 0u) {
            nj_u4 i;
            if (fy >= b->height || x > b->width ||
                (nj_u4)cnt > b->width - x) {
                return 0;
            }
            for (i = 0u; i < (nj_u4)cnt; i++) {
                nj_u4 idx = (b->bpp == 8u) ? (nj_u4)val :
                            (((i & 1u) == 0u) ?
                             ((nj_u4)val >> 4) :
                             ((nj_u4)val & 0x0Fu));
                if (idx >= b->palette_entries) {
                    return 0;
                }
                bmp_store(b, pixels, x + i, fy,
                          bmp_pal_color(p, b, idx));
            }
            x += (nj_u4)cnt;
        } else if (val == 0u) {
            x = 0u;
            fy++;
        } else if (val == 1u) {
            return 1;
        } else if (val == 2u) {
            nj_u4 dx;
            nj_u4 dy;
            if (limit - pos < 2u) {
                return 0;
            }
            dx = s[pos++];
            dy = s[pos++];
            if (x + dx > b->width || fy + dy > b->height) {
                return 0;
            }
            x += dx;
            fy += dy;
        } else {
            nj_u4 n = (nj_u4)val;
            nj_u4 i;
            if (fy >= b->height || x > b->width ||
                n > b->width - x) {
                return 0;
            }
            if (b->bpp == 8u) {
                if (limit - pos < n) {
                    return 0;
                }
                for (i = 0u; i < n; i++) {
                    nj_u4 idx = (nj_u4)s[pos + i];
                    if (idx >= b->palette_entries) {
                        return 0;
                    }
                    bmp_store(b, pixels, x + i, fy,
                              bmp_pal_color(p, b, idx));
                }
                pos += n;
                if ((n & 1u) != 0u) {
                    if (pos >= limit) {
                        return 0;
                    }
                    pos++;
                }
            } else {
                nj_u4 bytes = (n + 1u) / 2u;
                if (limit - pos < bytes) {
                    return 0;
                }
                for (i = 0u; i < n; i++) {
                    nj_u1 byte = s[pos + (i / 2u)];
                    nj_u4 idx = ((i & 1u) == 0u) ?
                                ((nj_u4)byte >> 4) :
                                ((nj_u4)byte & 0x0Fu);
                    if (idx >= b->palette_entries) {
                        return 0;
                    }
                    bmp_store(b, pixels, x + i, fy,
                              bmp_pal_color(p, b, idx));
                }
                pos += bytes;
                if ((bytes & 1u) != 0u) {
                    if (pos >= limit) {
                        return 0;
                    }
                    pos++;
                }
            }
            x += n;
        }
    }
    return 0;
}

static const char *bmp_parse_error(int r)
{
    if (r == BMP_PARSE_TOO_BIG) {
        return "BMP canvas larger than the 4096x4096 pixel limit";
    }
    return "malformed BMP";
}

static int bmp_accepts(const void *data, nj_u4 size)
{
    const nj_u1 *p = (const nj_u1 *)data;
    return data != NULL && size >= 2u && p[0] == 'B' && p[1] == 'M';
}

static nj_status bmp_info(const void *data, nj_u4 size, nj_image_info *out)
{
    bmp_header b;
    int r;

    if (!out) {
        return NJ_ERR_FORMAT;
    }
    r = bmp_parse(data, size, &b);
    if (r != BMP_PARSE_OK) {
        return NJ_ERR_FORMAT;
    }
    out->width = (int)b.width;
    out->height = (int)b.height;
    out->bits_per_pixel = (int)b.bpp;
    out->has_alpha = b.a_mask != 0u;
    out->format = NJ_CODEC_FMT_BMP;
    return NJ_OK;
}

static nj_image *bmp_decode_req(const nj_codec_req *req)
{
    bmp_header b;
    nj_image *img;
    nj_u4 i;
    nj_u4 count;
    int r;
    int ok;

    if (!req || !req->alloc || !req->dealloc) {
        return NULL;
    }
    r = bmp_parse(req->data, req->size, &b);
    if (r != BMP_PARSE_OK) {
        if (req->err) {
            *req->err = bmp_parse_error(r);
        }
        return NULL;
    }
    img = nj_codec_image_new(req, (int)b.width, (int)b.height,
                             NJ_PIXFMT_ARGB8888, b.a_mask != 0u);
    if (!img) {
        if (req->err) {
            *req->err = "out of memory decoding BMP";
        }
        return NULL;
    }
    count = (nj_u4)(b.width * b.height);
    for (i = 0u; i < count; i++) {
        img->pixels[i] = 0xFF000000u;
    }
    if (b.comp == 1u || b.comp == 2u) {
        ok = bmp_rle((const nj_u1 *)req->data, &b, img->pixels);
    } else {
        ok = bmp_uncompressed((const nj_u1 *)req->data, &b, img->pixels);
    }
    if (!ok) {
        req->dealloc(req->ud, img->pixels);
        req->dealloc(req->ud, img);
        if (req->err) {
            *req->err = "BMP pixel data is malformed";
        }
        return NULL;
    }
    return img;
}

static nj_image *bmp_decode(const nj_codec_req *req)
{
    return bmp_decode_req(req);
}

nj_image *nj_bmp_decode(const void *data, nj_u4 size,
                        void *(*alloc)(void *, nj_size), void *ud,
                        void (*dealloc)(void *, void *), const char **err)
{
    nj_codec_req req;

    if (!alloc || !dealloc) {
        if (err) {
            *err = "malformed BMP";
        }
        return NULL;
    }
    memset(&req, 0, sizeof(req));
    req.data = data;
    req.size = size;
    req.alloc = alloc;
    req.dealloc = dealloc;
    req.ud = ud;
    req.err = err;
    return bmp_decode_req(&req);
}

const nj_codec nj_codec_bmp_software = {
    "bmp-software",
    { NJ_CODEC_FMT_BMP, NJ_CODEC_CAN_ARGB8888, NJ_CODEC_SCALE_1,
      0u, 0, 0 },
    bmp_accepts, bmp_info, bmp_decode,
    NULL, NULL, NULL
};

#else /* !NJ_ENABLE_BMP */

nj_image *nj_bmp_decode(const void *data, nj_u4 size,
                        void *(*alloc)(void *, nj_size), void *ud,
                        void (*dealloc)(void *, void *), const char **err)
{
    (void)data; (void)size; (void)alloc; (void)ud; (void)dealloc;
    if (err != NULL) {
        *err = "BMP support not built";
    }
    return NULL;
}

const nj_codec nj_codec_bmp_software = {
    "bmp-software",
    { NJ_CODEC_FMT_BMP, NJ_CODEC_CAN_ARGB8888, NJ_CODEC_SCALE_1,
      0u, 0, 0 },
    NULL, NULL, NULL,
    NULL, NULL, NULL
};

#endif /* NJ_ENABLE_BMP */
