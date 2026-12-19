// Small EGL window test for a private software-only Wayland or X11 session.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <wayland-client.h>
#include <wayland-egl.h>
#include "xdg-shell-client-protocol.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d %s failed (EGL 0x%x)\n", \
    __FILE__, __LINE__, #x, eglGetError()); exit(1); } } while (0)

static struct wl_compositor *compositor;
static struct xdg_wm_base *wm;
static int configured;
static void ping(void *p, struct xdg_wm_base *w, uint32_t id) {
    xdg_wm_base_pong(w, id);
}
static const struct xdg_wm_base_listener wm_listener = { .ping = ping };
static void global(void *p, struct wl_registry *r, uint32_t n, const char *i, uint32_t v) {
    if (!strcmp(i, "wl_compositor"))
        compositor = wl_registry_bind(r, n, &wl_compositor_interface, 1);
    if (!strcmp(i, "xdg_wm_base")) {
        wm = wl_registry_bind(r, n, &xdg_wm_base_interface, 1);
        xdg_wm_base_add_listener(wm, &wm_listener, NULL);
    }
}
static void removed(void *p, struct wl_registry *r, uint32_t n) {}
static const struct wl_registry_listener globals = {global, removed};
static void configure(void *p, struct xdg_surface *s, uint32_t id) {
    xdg_surface_ack_configure(s, id);
    configured = 1;
}
static const struct xdg_surface_listener surface_listener = {configure};
static void resize(void *p, struct xdg_toplevel *t, int32_t w, int32_t h, struct wl_array *a) {}
static void closed(void *p, struct xdg_toplevel *t) { exit(1); }
static const struct xdg_toplevel_listener top_listener = { .configure = resize, .close = closed };

int main(int argc, char **argv) {
    CHECK(argc == 2);
    int x11 = !strcmp(argv[1], "x11");
    CHECK(x11 || !strcmp(argv[1], "wayland"));
    Display *x = x11 ? XOpenDisplay(NULL) : NULL;
    struct wl_display *wl = x11 ? NULL : wl_display_connect(NULL);
    CHECK(x || wl);
    EGLDisplay d = eglGetPlatformDisplay(x11 ? EGL_PLATFORM_X11_KHR : EGL_PLATFORM_WAYLAND_KHR,
                                         x11 ? (void *)x : (void *)wl, NULL);
    EGLint major, minor, count, id;
    CHECK(d && eglInitialize(d, &major, &minor));
    CHECK(eglBindAPI(EGL_OPENGL_ES_API));
    const EGLint attrs[] = {EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE};
    EGLConfig cfg;
    CHECK(eglChooseConfig(d, attrs, &cfg, 1, &count) && count == 1);
    CHECK(eglGetConfigAttrib(d, cfg, EGL_NATIVE_VISUAL_ID, &id));
    Window win = 0;
    Colormap map = 0;
    struct wl_registry *r = NULL;
    struct wl_surface *s = NULL;
    struct xdg_surface *xdg = NULL;
    struct xdg_toplevel *top = NULL;
    struct wl_egl_window *ew = NULL;
    if (x11) {
        XVisualInfo q = {.visualid = id};
        int n;
        XVisualInfo *vi = XGetVisualInfo(x, VisualIDMask, &q, &n);
        CHECK(vi && n);
        Window root = RootWindow(x, vi->screen);
        map = XCreateColormap(x, root, vi->visual, AllocNone);
        XSetWindowAttributes a = {.colormap = map, .border_pixel = 0};
        win = XCreateWindow(x, root, 0, 0, 96, 64, 0, vi->depth, InputOutput, vi->visual,
                            CWColormap | CWBorderPixel, &a);
        XFree(vi);
        XMapWindow(x, win);
        XSync(x, False);
    } else {
        r = wl_display_get_registry(wl);
        wl_registry_add_listener(r, &globals, NULL);
        CHECK(wl_display_roundtrip(wl) >= 0 && compositor && wm);
        s = wl_compositor_create_surface(compositor);
        xdg = xdg_wm_base_get_xdg_surface(wm, s);
        xdg_surface_add_listener(xdg, &surface_listener, NULL);
        top = xdg_surface_get_toplevel(xdg);
        xdg_toplevel_add_listener(top, &top_listener, NULL);
        wl_surface_commit(s);
        while (!configured) CHECK(wl_display_dispatch(wl) >= 0);
        ew = wl_egl_window_create(s, 96, 64);
        CHECK(ew);
    }
    EGLSurface surf = eglCreatePlatformWindowSurface(d, cfg, x11 ? (void *)&win : (void *)ew, NULL);
    CHECK(surf);
    const EGLint ctxattrs[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
    EGLContext ctx = eglCreateContext(d, cfg, EGL_NO_CONTEXT, ctxattrs);
    CHECK(ctx && eglMakeCurrent(d, surf, surf, ctx));
    const char *renderer = (const char *)glGetString(GL_RENDERER);
    CHECK(renderer && strstr(renderer, "softpipe"));
    printf("%s EGL %d.%d visual=0x%x renderer=%s\n", argv[1], major, minor, id, renderer);
    if (getenv("AUDIT_CHECK_ERROR")) {
        glClear(GL_COLOR_BUFFER_BIT);
        CHECK(eglSwapBuffers(d, surf));
        CHECK(wl_display_roundtrip(wl) >= 0);
        CHECK(wl && setenv("AUDIT_FAIL_SHM", "1", 1) == 0);
        wl_egl_window_resize(ew, 100, 70, 0, 0);
        eglGetError();
        CHECK(!eglSwapBuffers(d, surf));
        CHECK(eglGetError() == EGL_BAD_ALLOC);
        CHECK(unsetenv("AUDIT_FAIL_SHM") == 0);
        wl_egl_window_resize(ew, 96, 64, 0, 0);
        puts("PASS: simulated Wayland SHM failure -> EGL_BAD_ALLOC");
    }
    for (int i = 0; i < 6; i++) {
        if (i == 3) {
            if (x11) { XResizeWindow(x, win, 120, 80); XSync(x, False); }
            else wl_egl_window_resize(ew, 120, 80, 0, 0);
        }
        glClearColor(i % 2, 1 - i % 2, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        unsigned char rgba[4] = {0};
        glReadPixels(2, 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        CHECK(glGetError() == GL_NO_ERROR);
        CHECK(rgba[0] == 255 * (i % 2) && rgba[1] == 255 * (1 - i % 2) && !rgba[2] && rgba[3] == 255);
        CHECK(eglSwapBuffers(d, surf));
        if (wl) CHECK(wl_display_roundtrip(wl) >= 0);
        else XSync(x, False);
    }
    EGLint w, h;
    CHECK(eglQuerySurface(d, surf, EGL_WIDTH, &w) && eglQuerySurface(d, surf, EGL_HEIGHT, &h));
    CHECK(w == 120 && h == 80);
    CHECK(eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT));
    CHECK(eglDestroySurface(d, surf) && eglDestroyContext(d, ctx) && eglTerminate(d));
    if (x11) {
        XDestroyWindow(x, win);
        XFreeColormap(x, map);
        XCloseDisplay(x);
    } else {
        wl_egl_window_destroy(ew);
        xdg_toplevel_destroy(top);
        xdg_surface_destroy(xdg);
        wl_surface_destroy(s);
        xdg_wm_base_destroy(wm);
        wl_compositor_destroy(compositor);
        wl_registry_destroy(r);
        wl_display_disconnect(wl);
    }
    puts("PASS: 6 readbacks, 6 swaps, resize 96x64 -> 120x80");
}
