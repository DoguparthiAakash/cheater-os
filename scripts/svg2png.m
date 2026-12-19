/*
 * svg2png.m - rasterise the PureDarwin (Trenta) SVG icons for Velocity.
 *
 * Copyright (c) 2026 The Cheater OS Project
 * SPDX-License-Identifier: MPL-2.0 OR BSD-2-Clause
 *
 *   svg2png <in.svg> <out.png> <size>
 *
 * Velocity has no SVG decoder and no dynamic linker, so the icons are
 * rasterised once on the macOS build host through AppKit (NSImage reads SVG
 * through WebKit's image decoders) and the resulting RGBA PNGs are turned
 * into CRI images by scripts/mkassets.py.
 *
 * The SVG artwork itself comes from the PureDarwin project and the Trenta
 * icon set; see assets/puredarwin/ICON-CREDITS and TRENTA-LICENSE.
 */
#import <AppKit/AppKit.h>

int
main(int argc, char **argv)
{
    if (argc != 4) {
        fprintf(stderr, "usage: %s <in.svg> <out.png> <size>\n", argv[0]);
        return 2;
    }
    int size = atoi(argv[3]);
    if (size < 1 || size > 1024) {
        fprintf(stderr, "svg2png: size %d out of range (1..1024)\n", size);
        return 2;
    }
    int rc = 1;
    @autoreleasepool {
        NSString *inPath = [NSString stringWithUTF8String:argv[1]];
        NSString *outPath = [NSString stringWithUTF8String:argv[2]];
        NSImage *img = [[NSImage alloc] initWithContentsOfFile:inPath];
        if (img == nil) {
            fprintf(stderr, "svg2png: cannot load %s\n", argv[1]);
            return 1;
        }
        NSBitmapImageRep *rep =
            [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
                                                    pixelsWide:size
                                                    pixelsHigh:size
                                                 bitsPerSample:8
                                               samplesPerPixel:4
                                                      hasAlpha:YES
                                                      isPlanar:NO
                                                colorSpaceName:NSCalibratedRGBColorSpace
                                                   bytesPerRow:size * 4
                                                  bitsPerPixel:32];
        if (rep == nil) {
            fprintf(stderr, "svg2png: cannot allocate %dx%d bitmap\n", size, size);
            return 1;
        }
        NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
        [NSGraphicsContext saveGraphicsState];
        [NSGraphicsContext setCurrentContext:ctx];
        [[NSColor clearColor] set];
        NSRectFill(NSMakeRect(0, 0, size, size));
        [img drawInRect:NSMakeRect(0, 0, size, size)
               fromRect:NSZeroRect
              operation:NSCompositingOperationSourceOver
               fraction:1.0
         respectFlipped:YES
                  hints:@{ NSImageHintInterpolation: @(NSImageInterpolationHigh) }];
        [NSGraphicsContext restoreGraphicsState];
        NSData *png = [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
        if (png == nil || ![png writeToFile:outPath atomically:YES]) {
            fprintf(stderr, "svg2png: cannot write %s\n", argv[2]);
            return 1;
        }
        printf("svg2png: %s -> %s (%dx%d)\n", argv[1], argv[2], size, size);
        rc = 0;
    }
    return rc;
}
