#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define W 64
#define H 64

int main(int argc, char **argv)
{
    assert(argc == 2);

    unsigned char rgba[W * H * 4];

    FILE *f = fopen(argv[1], "rb");
    assert(f);
    assert(fread(rgba, 1, sizeof(rgba), f) == sizeof(rgba));
    assert(fgetc(f) == EOF);
    fclose(f);

    Display *d = XOpenDisplay(NULL);
    assert(d);

    int s = DefaultScreen(d);
    Visual *v = DefaultVisual(d, s);
    int depth = DefaultDepth(d, s);

    printf("X11 depth: %d\n", depth);

    assert(v->class == TrueColor);
    assert(v->red_mask == 0xff0000);
    assert(v->green_mask == 0x00ff00);
    assert(v->blue_mask == 0x0000ff);

    Window win = XCreateSimpleWindow(
        d, RootWindow(d, s),
        0, 0, W, H, 0, 0, 0);

    XStoreName(d, win, "Test4 Copy Presentation");
    XMapRaised(d, win);
    XSync(d, False);

    GC gc = XCreateGC(d, win, 0, NULL);

    XImage *img = XCreateImage(
        d, v, depth, ZPixmap,
        0, NULL, W, H, 32, 0);

    assert(img);

    img->data = calloc(H, img->bytes_per_line);
    assert(img->data);

    printf("XImage stride: %d\n", img->bytes_per_line);
    printf("Bits per pixel: %d\n", img->bits_per_pixel);

    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            size_t i = ((H - 1 - y) * W + x) * 4;

            unsigned long pixel =
                ((unsigned long)rgba[i] << 16) |
                ((unsigned long)rgba[i + 1] << 8) |
                rgba[i + 2];

            XPutPixel(img, x, y, pixel);
        }
    }

    XPutImage(d, win, gc, img, 0, 0, 0, 0, W, H);
    XSync(d, False);

    XImage *result = XGetImage(
        d, win, 0, 0, W, H, AllPlanes, ZPixmap);

    assert(result);

    unsigned passed = 0;

    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            unsigned long expected =
                y < 32
                ? (x < 32 ? 0x0000ff : 0xffff00)
                : (x < 32 ? 0xff0000 : 0x00ff00);

            unsigned long actual =
                XGetPixel(result, x, y) & 0xffffff;

            if (actual == expected)
                passed++;
        }
    }

    printf("Pixels verified: %u/%d\n", passed, W * H);

    XDestroyImage(result);
    XDestroyImage(img);
    XFreeGC(d, gc);
    XDestroyWindow(d, win);
    XCloseDisplay(d);

    puts(passed == W * H ? "PASS" : "FAIL");

    return passed == W * H ? 0 : 1;
}
