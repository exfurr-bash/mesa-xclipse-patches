#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <xcb/xfixes.h>
#include "x11_dri3.h"
static int scenario, queries;
static xcb_query_extension_reply_t ext;

const xcb_query_extension_reply_t *
__wrap_xcb_get_extension_data(xcb_connection_t *c, xcb_extension_t *e)
{
    assert(e == &xcb_xfixes_id);
    ext.present = scenario >= 2;
    return scenario == 0 ? NULL : &ext;
}
xcb_xfixes_query_version_cookie_t
__wrap_xcb_xfixes_query_version(xcb_connection_t *c, uint32_t major, uint32_t minor)
{
    queries++;
    return (xcb_xfixes_query_version_cookie_t){ .sequence = 77 };
}
xcb_xfixes_query_version_reply_t *
__wrap_xcb_xfixes_query_version_reply(xcb_connection_t *c,
        xcb_xfixes_query_version_cookie_t cookie, xcb_generic_error_t **error)
{
    assert(cookie.sequence == 77);
    if (scenario == 2) return NULL;
    xcb_xfixes_query_version_reply_t *r = calloc(1, sizeof(*r));
    r->major_version = scenario - 2;
    return r;
}
int main(void)
{
    for (scenario = 0; scenario <= 5; scenario++) {
        queries = 0;
        assert(x11_dri3_check_xfixes(NULL) == (scenario >= 4));
        assert(queries == (scenario >= 2));
    }
    puts("PASS: missing extension info, absent extension, lost reply, XFixes 1/2/3");
}
