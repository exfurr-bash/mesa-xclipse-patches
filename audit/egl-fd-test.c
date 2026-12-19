#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <xcb/xcb.h>
#include <xcb/dri3.h>

#define DRM_FORMAT_INVALID 0

typedef struct { int unused; } _EGLDisplay;
typedef struct { int unused; } _EGLContext;
typedef struct { int unused; } _EGLImage;

struct dri_image { int unused; };

struct dri2_egl_image {
    _EGLImage base;
    struct dri_image *dri_image;
};

struct dri2_egl_display {
    xcb_connection_t *conn;
    void *dri_screen_render_gpu;
};

static struct dri2_egl_display display;
static struct dri_image image;

enum {
    SUCCESS, REJECTED, ALLOC_FAIL, BAD_FORMAT, NO_REPLY
};

static int mode, error_code, fd_count, imports;
static int fds[4], closed[4];

static void prepare_fds(int count)
{
    fd_count = count;

    for (int i = 0; i < count; i++) {
        fds[i] = open("/dev/null", O_RDONLY | O_CLOEXEC);
        assert(fds[i] >= 0);
        closed[i] = 0;
    }
}

static int mock_close(int fd)
{
    for (int i = 0; i < fd_count; i++) {
        if (fds[i] == fd) {
            assert(closed[i] == 0);
            assert(close(fd) == 0);
            closed[i]++;
            return 0;
        }
    }

    abort();
}

static struct dri2_egl_display *
dri2_egl_display(_EGLDisplay *d)
{
    return &display;
}

static void _eglInitImage(_EGLImage *i, _EGLDisplay *d) {}

static void _eglError(int error, const char *msg)
{
    error_code = error;
}

static unsigned dri2_fourcc_for_depth(
    struct dri2_egl_display *d, unsigned depth)
{
    return mode == BAD_FORMAT ? DRM_FORMAT_INVALID : 1;
}

static void *mock_malloc(size_t n)
{
    return mode == ALLOC_FAIL ? NULL : malloc(n);
}

static xcb_dri3_buffer_from_pixmap_cookie_t
single_request(xcb_connection_t *c, xcb_drawable_t d)
{
    return (xcb_dri3_buffer_from_pixmap_cookie_t){0};
}

static xcb_dri3_buffers_from_pixmap_cookie_t
multi_request(xcb_connection_t *c, xcb_drawable_t d)
{
    return (xcb_dri3_buffers_from_pixmap_cookie_t){0};
}

static xcb_dri3_buffer_from_pixmap_reply_t *
single_reply(xcb_connection_t *c,
             xcb_dri3_buffer_from_pixmap_cookie_t k,
             xcb_generic_error_t **e)
{
    if (mode == NO_REPLY) return NULL;

    prepare_fds(1);

    xcb_dri3_buffer_from_pixmap_reply_t *r =
        calloc(1, sizeof(*r));

    assert(r);
    r->nfd = 1;
    return r;
}

static xcb_dri3_buffers_from_pixmap_reply_t *
multi_reply(xcb_connection_t *c,
            xcb_dri3_buffers_from_pixmap_cookie_t k,
            xcb_generic_error_t **e)
{
    if (mode == NO_REPLY) return NULL;

    prepare_fds(3);

    xcb_dri3_buffers_from_pixmap_reply_t *r =
        calloc(1, sizeof(*r));

    assert(r);
    r->nfd = 3;
    return r;
}

static int *mock_fds(void *c, void *reply)
{
    return fds;
}

static struct dri_image *mock_import(
    void *c, void *reply, unsigned fourcc,
    void *screen, void *priv)
{
    imports++;

    /* Simula a propriedade dos FDs pelo loader. */
    for (int i = 0; i < fd_count; i++)
        mock_close(fds[i]);

    return mode == REJECTED ? NULL : &image;
}

#define malloc mock_malloc
#define close mock_close
#define xcb_dri3_buffer_from_pixmap single_request
#define xcb_dri3_buffers_from_pixmap multi_request
#define xcb_dri3_buffer_from_pixmap_reply single_reply
#define xcb_dri3_buffers_from_pixmap_reply multi_reply
#define xcb_dri3_buffer_from_pixmap_reply_fds mock_fds
#define xcb_dri3_buffers_from_pixmap_reply_fds mock_fds
#define loader_dri3_create_image mock_import
#define loader_dri3_create_image_from_buffers mock_import

#include "image-under-test.h"

typedef _EGLImage *(*create_fn)(
    _EGLDisplay *, _EGLContext *,
    EGLClientBuffer, const EGLint *);

static void test(create_fn fn, const char *name,
                 int scenario, int expected_error)
{
    mode = scenario;
    fd_count = imports = error_code = 0;

    _EGLDisplay d = {0};
    _EGLImage *result = fn(&d, NULL, NULL, NULL);

    assert((result != NULL) == (mode == SUCCESS));
    assert(error_code == expected_error);

    assert(imports ==
           (mode == SUCCESS || mode == REJECTED));

    for (int i = 0; i < fd_count; i++) {
        assert(closed[i] == 1);

        errno = 0;
        assert(fcntl(fds[i], F_GETFD) == -1);
        assert(errno == EBADF);
    }

    free(result);

    printf("PASS: %s (%d FDs closed)\n", name, fd_count);
}

int main(void)
{
    create_fn single = dri3_create_image_khr_pixmap;
    create_fn multi = dri3_create_image_khr_pixmap_from_buffers;

    test(single, "Single-plane success", SUCCESS, 0);
    test(single, "Single-plane rejected", REJECTED, EGL_BAD_ATTRIBUTE);
    test(single, "Single-plane allocation", ALLOC_FAIL, EGL_BAD_ALLOC);
    test(single, "Single-plane format", BAD_FORMAT, EGL_BAD_PARAMETER);
    test(single, "Single-plane no reply", NO_REPLY, EGL_BAD_ALLOC);

    test(multi, "Multi-plane success", SUCCESS, 0);
    test(multi, "Multi-plane rejected", REJECTED, EGL_BAD_ATTRIBUTE);
    test(multi, "Multi-plane allocation", ALLOC_FAIL, EGL_BAD_ALLOC);
    test(multi, "Multi-plane format", BAD_FORMAT, EGL_BAD_PARAMETER);
    test(multi, "Multi-plane no reply", NO_REPLY, EGL_BAD_ATTRIBUTE);

    puts("PASS: 10 FD ownership scenarios");
    return 0;
}
