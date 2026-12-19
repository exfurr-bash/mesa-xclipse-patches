// Submit a saved GLES readback to a private Weston using only wl_shm.
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>
#include "xdg-shell-client-protocol.h"
#include "presentation-time.h"

static struct wl_compositor *compositor;
static struct wl_shm *shm;
static struct xdg_wm_base *wm;
static struct wp_presentation *presentation;
static int configured, shown;

static void ping(void *data, struct xdg_wm_base *base, uint32_t serial)
{
    xdg_wm_base_pong(base, serial);
}
static const struct xdg_wm_base_listener wm_events = { .ping = ping };

static void global(void *data, struct wl_registry *reg, uint32_t name,
                   const char *interface, uint32_t version)
{
    if (!strcmp(interface, "wl_compositor"))
        compositor = wl_registry_bind(reg, name, &wl_compositor_interface, 1);
    if (!strcmp(interface, "wl_shm"))
        shm = wl_registry_bind(reg, name, &wl_shm_interface, 1);
    if (!strcmp(interface, "xdg_wm_base")) {
        wm = wl_registry_bind(reg, name, &xdg_wm_base_interface, 1);
        xdg_wm_base_add_listener(wm, &wm_events, NULL);
    }
    if (!strcmp(interface, "wp_presentation"))
        presentation = wl_registry_bind(reg, name, &wp_presentation_interface, 1);
}
static void removed(void *data, struct wl_registry *reg, uint32_t name) {}
static const struct wl_registry_listener globals = {global, removed};

static void configure(void *data, struct xdg_surface *surface, uint32_t serial)
{
    xdg_surface_ack_configure(surface, serial);
    configured = 1;
}
static const struct xdg_surface_listener surface_events = {configure};
static void resize(void *data, struct xdg_toplevel *top, int32_t w, int32_t h, struct wl_array *a) {}
static void closed(void *data, struct xdg_toplevel *top) { exit(1); }
static const struct xdg_toplevel_listener top_events = { .configure = resize, .close = closed };

static void output(void *data, struct wp_presentation_feedback *feedback, struct wl_output *out) {}
static void presented(void *data, struct wp_presentation_feedback *feedback,
                      uint32_t hi, uint32_t lo, uint32_t ns, uint32_t refresh,
                      uint32_t seq_hi, uint32_t seq_lo, uint32_t flags)
{
    shown = 1;
}
static void discarded(void *data, struct wp_presentation_feedback *feedback) { shown = -1; }
static const struct wp_presentation_feedback_listener events = {output, presented, discarded};

int main(int argc, char **argv)
{
    assert(argc == 2);
    enum { W = 64, H = 64, bytes = W * H * 4 };
    unsigned char rgba[bytes];
    FILE *f = fopen(argv[1], "rb");
    assert(f && fread(rgba, 1, bytes, f) == bytes && fgetc(f) == EOF);
    fclose(f);
    struct wl_display *d = wl_display_connect(NULL);
    assert(d);
    struct wl_registry *reg = wl_display_get_registry(d);
    wl_registry_add_listener(reg, &globals, NULL);
    assert(wl_display_roundtrip(d) >= 0 && compositor && shm && wm && presentation);
    struct wl_surface *s = wl_compositor_create_surface(compositor);
    struct xdg_surface *xdg = xdg_wm_base_get_xdg_surface(wm, s);
    xdg_surface_add_listener(xdg, &surface_events, NULL);
    struct xdg_toplevel *top = xdg_surface_get_toplevel(xdg);
    xdg_toplevel_add_listener(top, &top_events, NULL);
    wl_surface_commit(s);
    while (!configured) assert(wl_display_dispatch(d) >= 0);

    char path[] = "pixels.XXXXXX";
    int fd = mkstemp(path);
    assert(fd >= 0 && unlink(path) == 0 && ftruncate(fd, bytes) == 0);
    uint32_t *dst = mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    assert(dst != MAP_FAILED);
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            const unsigned char *p = rgba + ((H - 1 - y) * W + x) * 4;
            uint32_t rgb = (p[0] << 16) | (p[1] << 8) | p[2];
            assert(rgb == (y < 32 ? (x < 32 ? 0x0000ff : 0xffff00)
                                  : (x < 32 ? 0xff0000 : 0x00ff00)));
            dst[y * W + x] = 0xff000000u | rgb;
        }
    }
    struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, bytes);
    struct wl_buffer *buffer = wl_shm_pool_create_buffer(pool, 0, W, H, W * 4, WL_SHM_FORMAT_XRGB8888);
    wl_shm_pool_destroy(pool);
    close(fd);
    munmap(dst, bytes);
    struct wp_presentation_feedback *fb = wp_presentation_feedback(presentation, s);
    wp_presentation_feedback_add_listener(fb, &events, NULL);
    wl_surface_attach(s, buffer, 0, 0);
    wl_surface_damage(s, 0, 0, W, H);
    wl_surface_commit(s);
    while (!shown) assert(wl_display_dispatch(d) >= 0);
    wp_presentation_feedback_destroy(fb);
    wl_buffer_destroy(buffer);
    xdg_toplevel_destroy(top);
    xdg_surface_destroy(xdg);
    wl_surface_destroy(s);
    wp_presentation_destroy(presentation);
    xdg_wm_base_destroy(wm);
    wl_shm_destroy(shm);
    wl_compositor_destroy(compositor);
    wl_registry_destroy(reg);
    wl_display_disconnect(d);
    if (shown < 0) return 1;
    puts("PASS: Wayland wl_shm, 4096 input pixels checked, Weston reported presented");
    return 0;
}
