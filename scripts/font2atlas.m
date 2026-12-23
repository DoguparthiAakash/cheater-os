/* Build-host tool: rasterise ASCII glyphs from a TrueType/OpenType font into
 * the compact C coverage atlas consumed by cgfx (build/graphics/velocity_font.c).
 *
 * Uses CoreText/CoreGraphics (AppKit platform frameworks) at build time only;
 * the resulting static C tables are compiled into freestanding Cheater OS
 * binaries. The default font is the bundled SIL OFL 1.1 Inter.
 *
 * Usage: font2atlas <font.ttf> <out.c>
 */
#import <Foundation/Foundation.h>
#import <CoreText/CoreText.h>
#import <CoreGraphics/CoreGraphics.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

typedef struct {
    int advance;
    int left;
    int top;
    int w;
    int h;
    int offset;
} Glyph;

typedef struct {
    int size;
    int line_height;
    int baseline;
    unsigned char *pixels;
    size_t pixel_len;
    size_t pixel_cap;
    Glyph glyphs[95];
} Atlas;

static void
die(const char *msg)
{
    fprintf(stderr, "font2atlas: %s\n", msg);
    exit(1);
}

static void
push_byte(Atlas *a, unsigned char v)
{
    if (a->pixel_len == a->pixel_cap) {
        size_t nc = a->pixel_cap ? a->pixel_cap * 2 : 4096;
        unsigned char *np = realloc(a->pixels, nc);
        if (!np) {
            die("out of memory");
        }
        a->pixels = np;
        a->pixel_cap = nc;
    }
    a->pixels[a->pixel_len++] = v;
}

static void
build_atlas(CTFontRef font, Atlas *a, int px_size, int line_h, int baseline)
{
    const int pen = 8;
    const int W = 96;
    const int H = line_h;
    unsigned char *buf = calloc((size_t)W * (size_t)H * 4, 1);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    if (!buf || !cs) {
        die("cannot allocate raster surface");
    }
    CGContextRef ctx = CGBitmapContextCreate(
        buf, W, H, 8, W * 4, cs,
        kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    if (!ctx) {
        die("cannot create bitmap context");
    }
    CGContextSetAllowsAntialiasing(ctx, true);
    CGContextSetShouldAntialias(ctx, true);
    CGContextSetAllowsFontSmoothing(ctx, false);
    CGContextSetShouldSmoothFonts(ctx, false);
    CGContextSetShouldSubpixelPositionFonts(ctx, false);
    CGContextSetShouldSubpixelQuantizeFonts(ctx, false);
    CGContextSetRGBFillColor(ctx, 1.0, 1.0, 1.0, 1.0);

    memset(a, 0, sizeof(*a));
    a->size = px_size;
    a->line_height = line_h;
    a->baseline = baseline;

    for (int code = 32; code <= 126; code++) {
        UniChar uni = (UniChar)code;
        CGGlyph glyph = 0;
        if (!CTFontGetGlyphsForCharacters(font, &uni, &glyph, 1)) {
            die("font has no glyph for an ASCII character");
        }
        CGSize adv = CGSizeZero;
        CTFontGetAdvancesForGlyphs(font, kCTFontOrientationHorizontal,
                                   &glyph, &adv, 1);
        int advance = (int)lround(adv.width);
        if (advance < 1) {
            advance = 1;
        }

        memset(buf, 0, (size_t)W * (size_t)H * 4);
        CGPoint pos = CGPointMake(pen, line_h - baseline);
        CTFontDrawGlyphs(font, &glyph, &pos, 1, ctx);
        CGContextFlush(ctx);

        int x0 = W, y0 = H, x1 = -1, y1 = -1;
        for (int y = 0; y < H; y++) {
            const unsigned char *row = buf + (size_t)y * W * 4;
            for (int x = 0; x < W; x++) {
                if (row[x * 4] != 0) {
                    if (x < x0) x0 = x;
                    if (x > x1) x1 = x;
                    if (y < y0) y0 = y;
                    if (y > y1) y1 = y;
                }
            }
        }

        Glyph *g = &a->glyphs[code - 32];
        g->advance = advance;
        if (x1 < x0) {
            g->left = 0;
            g->top = 0;
            g->w = 0;
            g->h = 0;
            g->offset = (int)a->pixel_len;
            continue;
        }
        if (a->pixel_len > 65535) {
            die("atlas exceeds 16-bit pixel offset range");
        }
        g->left = x0 - pen;
        g->top = y0;
        g->w = x1 - x0 + 1;
        g->h = y1 - y0 + 1;
        g->offset = (int)a->pixel_len;
        for (int y = y0; y <= y1; y++) {
            const unsigned char *row = buf + (size_t)y * W * 4;
            for (int x = x0; x <= x1; x++) {
                push_byte(a, row[x * 4]);
            }
        }
    }

    CGContextRelease(ctx);
    CGColorSpaceRelease(cs);
    free(buf);
}

static void
emit_bytes(FILE *out, const char *name, const unsigned char *data, size_t n)
{
    fprintf(out, "static const unsigned char %s[%zu] = {\n", name, n ? n : 1);
    if (n == 0) {
        fprintf(out, "    0\n");
    } else {
        for (size_t i = 0; i < n; i++) {
            if (i % 16 == 0) {
                fprintf(out, "    ");
            }
            fprintf(out, "%u%s", data[i], i + 1 == n ? "" : ",");
            if (i % 16 == 15 || i + 1 == n) {
                fprintf(out, "\n");
            } else {
                fprintf(out, " ");
            }
        }
    }
    fprintf(out, "};\n\n");
}

int
main(int argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr, "usage: %s <font.ttf> <out.c>\n", argv[0]);
        return 2;
    }
    @autoreleasepool {
        NSString *path = [NSString stringWithUTF8String:argv[1]];
        NSURL *url = [NSURL fileURLWithPath:path];
        CFArrayRef descs = CTFontManagerCreateFontDescriptorsFromURL(
            (__bridge CFURLRef)url);
        if (!descs || CFArrayGetCount(descs) == 0) {
            die("cannot load font descriptors from the input file");
        }
        CTFontDescriptorRef desc =
            (CTFontDescriptorRef)CFArrayGetValueAtIndex(descs, 0);

        Atlas a1, a2;
        CTFontRef f1 = CTFontCreateWithFontDescriptor(desc, 13.0, NULL);
        CTFontRef f2 = CTFontCreateWithFontDescriptor(desc, 26.0, NULL);
        if (!f1 || !f2) {
            die("cannot create CoreText font instances");
        }
        build_atlas(f1, &a1, 13, 16, 13);
        build_atlas(f2, &a2, 26, 32, 26);

        FILE *out = fopen(argv[2], "w");
        if (!out) {
            die("cannot open output file");
        }
        fprintf(out,
                "/* Generated by scripts/font2atlas.m from assets/fonts/Inter.ttf.\n"
                " * Inter is Copyright (c) The Inter Project Authors, SIL OFL 1.1\n"
                " * (see assets/fonts/OFL-Inter.txt). Do not edit by hand; rebuild\n"
                " * with scripts/build-graphics.sh. */\n"
                "#include \"font_atlas.h\"\n\n");
        emit_bytes(out, "ui16_px", a1.pixels, a1.pixel_len);
        emit_bytes(out, "ui32_px", a2.pixels, a2.pixel_len);

        const char *names[2] = { "ui16", "ui32" };
        Atlas *ats[2] = { &a1, &a2 };
        for (int k = 0; k < 2; k++) {
            Atlas *a = ats[k];
            fprintf(out, "static const cgfx_glyph %s_glyphs[95] = {\n", names[k]);
            for (int i = 0; i < 95; i++) {
                Glyph *g = &a->glyphs[i];
                fprintf(out, "    {%d, %d, %d, %d, %d, %d},\n",
                        g->advance, g->left, g->top, g->w, g->h, g->offset);
            }
            fprintf(out, "};\n\n");
        }
        fprintf(out,
                "const cgfx_font_atlas cgfx_ui_fonts[2] = {\n"
                "    {16, 13, 95, ui16_glyphs, ui16_px},\n"
                "    {32, 26, 95, ui32_glyphs, ui32_px}\n"
                "};\n");
        fclose(out);

        printf("font2atlas: %s -> %s (16px atlas %zu bytes, 32px atlas %zu bytes)\n",
               argv[1], argv[2], a1.pixel_len, a2.pixel_len);
        printf("font2atlas: Inter ascent=%.2f descent=%.2f leading=%.2f\n",
               CTFontGetAscent(f1), CTFontGetDescent(f1), CTFontGetLeading(f1));

        CFRelease(f1);
        CFRelease(f2);
        CFRelease(descs);
        free(a1.pixels);
        free(a2.pixels);
    }
    return 0;
}
