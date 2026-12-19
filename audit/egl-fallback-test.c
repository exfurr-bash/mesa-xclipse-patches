#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <xcb/xcb.h>
#include <xcb/dri3.h>
#include <xcb/present.h>
#include <xcb/xfixes.h>

#define DRM_NODE_RENDER 2

struct dri2_egl_display {
    xcb_connection_t *conn;
    xcb_screen_t *screen;
    int fd_render_gpu, fd_display_gpu;
    char *driver_name, *device_name;
};

static struct {
    int server_fd, local_fd, node_type, version;
    int missing, dead, disconnect_after;
    int no_env, no_reply, no_driver;
    int opens, closes, queries;
} cfg;

static void reset(void) {
    memset(&cfg, 0, sizeof(cfg));
    cfg.server_fd = -1;
    cfg.local_fd = 41;
    cfg.node_type = DRM_NODE_RENDER;
    cfg.version = 5;
}

static int mock_server_open(
    xcb_connection_t *c, xcb_window_t root, uint32_t provider
) {
    return cfg.server_fd;
}

static int mock_connection_error(xcb_connection_t *c) {
    return cfg.dead || (cfg.disconnect_after && cfg.queries);
}

static const xcb_query_extension_reply_t *mock_extension(
    xcb_connection_t *c, xcb_extension_t *ext
) {
    static const xcb_query_extension_reply_t yes = {.present = 1};
    static const xcb_query_extension_reply_t no = {.present = 0};

    int id = ext == &xcb_dri3_id ? 1 :
             ext == &xcb_present_id ? 2 : 3;

    if (cfg.missing == -id) return NULL;
    return cfg.missing == id ? &no : &yes;
}

static xcb_xfixes_query_version_cookie_t mock_query(
    xcb_connection_t *c, uint32_t major, uint32_t minor
) {
    cfg.queries++;
    return (xcb_xfixes_query_version_cookie_t){.sequence = 1};
}

static xcb_xfixes_query_version_reply_t *mock_reply(
    xcb_connection_t *c,
    xcb_xfixes_query_version_cookie_t cookie,
    xcb_generic_error_t **error
) {
    if (cfg.no_reply) return NULL;

    xcb_xfixes_query_version_reply_t *r = calloc(1, sizeof(*r));
    assert(r);
    r->major_version = cfg.version;
    return r;
}

static const char *mock_getenv(const char *name) {
    assert(!strcmp(name, "MESA_XCLIPSE_DRM_DEVICE"));
    return cfg.no_env ? NULL : "/dev/mock-render";
}

static int mock_open(const char *path, int flags) {
    assert(!strcmp(path, "/dev/mock-render"));
    assert(flags == (O_RDWR | O_CLOEXEC));
    cfg.opens++;
    return cfg.local_fd;
}

static int mock_close(int fd) {
    assert(fd == 41 || fd == 42);
    cfg.closes++;
    return 0;
}

static int mock_node_type(int fd) {
    return cfg.node_type;
}

static void mock_preferred_fd(int *render, int *display) {
    *display = *render;
}

static char *mock_driver(int fd) {
    return cfg.no_driver ? NULL : strdup("radeonsi");
}

static char *mock_device_name(int fd) {
    return strdup("/dev/mock-render");
}

#define x11_dri3_open mock_server_open
#define xcb_connection_has_error mock_connection_error
#define xcb_get_extension_data mock_extension
#define xcb_xfixes_query_version mock_query
#define xcb_xfixes_query_version_reply mock_reply
#define getenv mock_getenv
#define open mock_open
#define close mock_close
#define drmGetNodeTypeFromFd mock_node_type
#define loader_get_user_preferred_fd mock_preferred_fd
#define loader_get_driver_for_fd mock_driver
#define drmGetRenderDeviceNameFromFd mock_device_name
#define _eglLog(...) ((void)0)
#define HAVE_WAYLAND_PLATFORM 1

#ifndef __ANDROID__
#define __ANDROID__ 1
#endif

#include "fallback-under-test.h"

static void check(const char *name, bool swrast,
                  int fd, int opens, int closes, int queries) {
    xcb_screen_t screen = {0};

    struct dri2_egl_display d = {
        .screen = &screen,
        .fd_render_gpu = -1,
        .fd_display_gpu = -1
    };

    assert(dri3_x11_connect(&d, swrast) == (fd >= 0));
    assert(d.fd_render_gpu == fd);
    assert(cfg.opens == opens);
    assert(cfg.closes == closes);
    assert(cfg.queries == queries);

    free(d.driver_name);
    free(d.device_name);

    printf("PASS: %s\n", name);
    reset();
}

int main(void) {
    reset();

    check("Valid local render node", false, 41, 1, 0, 1);

    cfg.server_fd = 42;
    check("Server FD preferred", false, 42, 0, 0, 0);

    check("Software rendering skips fallback", true, -1, 0, 0, 0);

    cfg.no_env = 1;
    check("Missing environment variable", false, -1, 0, 0, 0);

    cfg.missing = 1;
    check("Missing DRI3", false, -1, 0, 0, 0);

    cfg.missing = 2;
    check("Missing Present", false, -1, 0, 0, 0);

    cfg.missing = 3;
    check("Missing XFixes", false, -1, 0, 0, 0);

    cfg.missing = -3;
    check("Null extension reply", false, -1, 0, 0, 0);

    cfg.no_reply = 1;
    check("Null XFixes version reply", false, -1, 0, 0, 1);

    cfg.version = 1;
    check("Unsupported XFixes version", false, -1, 0, 0, 1);

    cfg.dead = 1;
    check("Broken X11 connection", false, -1, 0, 0, 0);

    cfg.disconnect_after = 1;
    check("Connection lost after negotiation", false, -1, 0, 0, 1);

    cfg.local_fd = -1;
    check("Local open failure", false, -1, 1, 0, 1);

    cfg.node_type = 0;
    check("Invalid node rejected and closed", false, -1, 1, 1, 1);

    cfg.no_driver = 1;
    check("Driver lookup failure", false, -1, 1, 1, 1);

    puts("PASS: 15 EGL fallback scenarios");
    return 0;
}
