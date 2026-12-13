/* SPDX-License-Identifier: GPL-3.0-or-later */
#import <AppKit/AppKit.h>

/* Only examine the game window on the disposable CI desktop. The title bar
 * and window shadow can make a completely blank client area look nonuniform. */
int main(int argc, char **argv)
{
    @autoreleasepool {
        if (argc == 2) {
            NSArray *windows = CFBridgingRelease(CGWindowListCopyWindowInfo(
                kCGWindowListOptionOnScreenOnly, kCGNullWindowID));
            for (NSDictionary *window in windows) {
                if ([window[(id)kCGWindowOwnerPID] intValue] == atoi(argv[1]) &&
                    [window[(id)kCGWindowBounds][@"Width"] intValue] >= 600) {
                    printf("%d\n", [window[(id)kCGWindowNumber] intValue]);
                    return 0;
                }
            }
            return 2;
        }
        NSBitmapImageRep *image = [NSBitmapImageRep imageRepWithData:
            [NSData dataWithContentsOfFile:@"window.png"]];
        int w = (int)image.pixelsWide, h = (int)image.pixelsHigh;
        if (w < 600 || h < 300) return 3;
        int bins[4096] = {0}, count = 0, peak = 0, colors = 0;
        for (int y = h / 6; y < 5 * h / 6; y += 5) {
            for (int x = w / 6; x < 5 * w / 6; x += 5) {
                NSColor *c = [[image colorAtX:x y:y] colorUsingColorSpace:NSColorSpace.sRGBColorSpace];
                int index = (int)(15 * c.redComponent) * 256 +
                            (int)(15 * c.greenComponent) * 16 + (int)(15 * c.blueComponent);
                if (index < 0 || index >= 4096) continue;
                if (!bins[index]) colors++;
                if (++bins[index] > peak) peak = bins[index];
                count++;
            }
        }
        if (!count) return 3;
        printf("Window %dx%d, %d samples, %d colors, largest color share %.2f%%\n",
               w, h, count, colors, 100.0 * peak / count);
        return colors < 20 || peak > count * 0.97;
    }
}
