#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>

#include <xcb/xcb.h>
#include <xcb/dri3.h>
#include <drm_fourcc.h>

struct dri_screen { int unused; };
struct dri_image { int unused; };

static struct dri_image image;

static int fds[8], closed[8];
static uint32_t strides[8], offsets[8];

static int count, imports;
static bool reject_import, missing_fds, truncated;

static int mock_close(int fd)
{
    for (int i = 0; i < count; i++) {
        if (fds[i] == fd) {
            assert(closed[i] == 0);
            assert(close(fd) == 0);
            closed[i]++;
            return 0;
        }
    }

    abort();
}

static int *mock_fds(void *c, void *reply)
{
    return missing_fds ? NULL : fds;
}

static uint32_t *mock_strides(void *reply)
{
    return strides;
}

static uint32_t *mock_offsets(void *reply)
{
    return offsets;
}

static struct dri_image *
dri2_from_dma_bufs(
    struct dri_screen *screen,
    int width, int height,
    unsigned fourcc, uint64_t modifier,
    int *incoming, int nfd,
    int *str, int *off,
    int color, int range, int hs, int vs,
    unsigned flags, unsigned *error,
    void *priv)
{
    imports++;

    assert(nfd == count);
    assert(nfd >= 1 && nfd <= 4);

    for (int i = 0; i < nfd; i++) {
        assert(incoming[i] == fds[i]);
        assert(fcntl(incoming[i], F_GETFD) >= 0);
        assert(closed[i] == 0);
    }

    return reject_import ? NULL : &image;
}

static struct dri_image *
dri2_from_planar(struct dri_image *img, int plane, void *priv)
{
    assert(img == &image);
    assert(plane == 0);
    return NULL;
}

static void dri2_destroy_image(struct dri_image *img)
{
    abort();
}

#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define close mock_close
#define xcb_dri3_buffer_from_pixmap_reply_fds mock_fds
#define xcb_dri3_buffers_from_pixmap_reply_fds mock_fds
#define xcb_dri3_buffers_from_pixmap_strides mock_strides
#define xcb_dri3_buffers_from_pixmap_offsets mock_offsets

#include "loader-under-test.h"

static void test(bool multi, int nfd, bool reject, bool missing)
{
    count = missing ? 0 : nfd;
    reject_import = reject;
    missing_fds = missing;
    imports = 0;

    for (int i = 0; i < count; i++) {
        fds[i] = open("/dev/null", O_RDONLY | O_CLOEXEC);
        assert(fds[i] >= 0);

        closed[i] = 0;
        strides[i] = 256;
        offsets[i] = 0;
    }

    struct dri_image *result;

    if (multi) {
        xcb_dri3_buffers_from_pixmap_reply_t reply = {0};

        reply.nfd = nfd;
        reply.width = 64;
        reply.height = 64;
        reply.length = 2 * nfd - truncated;
        reply.modifier = DRM_FORMAT_MOD_INVALID;

        result = loader_dri3_create_image_from_buffers(
            NULL, &reply, DRM_FORMAT_XRGB8888, NULL, NULL);
    } else {
        xcb_dri3_buffer_from_pixmap_reply_t reply = {0};

        reply.nfd = nfd;
        reply.width = 64;
        reply.height = 64;
        reply.stride = 256;

        result = loader_dri3_create_image(
            NULL, &reply, DRM_FORMAT_XRGB8888, NULL, NULL);
    }

    bool valid = !missing && !truncated &&
        (multi ? (nfd >= 1 && nfd <= 4) : nfd == 1);

    assert(imports == (int)valid);
    assert((result != NULL) == (valid && !reject));

    for (int i = 0; i < count; i++) {
        assert(closed[i] == 1);

        errno = 0;
        assert(fcntl(fds[i], F_GETFD) == -1);
        assert(errno == EBADF);
    }

    printf("PASS: %s nfd=%d reject=%d missing=%d "
           "imports=%d closed=%d\n",
           multi ? "multi" : "single",
           nfd, reject, missing, imports, count);
}

int main(void)
{
    for (int n = 0; n <= 5; n++) {
        test(false, n, false, false);
        test(true, n, false, false);
    }

    test(false, 1, true, false);

    for (int n = 1; n <= 4; n++)
        test(true, n, true, false);

    test(false, 1, false, true);
    test(true, 3, false, true);

    truncated = true;
    for (int n = 1; n <= 4; n++)
        test(true, n, false, false);

    puts("PASS: 23 DRI3 FD validation scenarios");
    return 0;
}
