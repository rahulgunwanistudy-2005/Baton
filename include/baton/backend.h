/*
 * libbaton-backend: write a hot-swappable controller or driver.
 *
 * Fill in struct baton_backend and call baton_backend_main() from main(). A backend owns
 * no device and no path. It turns a request into a reply, and it can hand its state over.
 */
#ifndef BATON_BACKEND_H
#define BATON_BACKEND_H

#include <stddef.h>
#include <stdint.h>

struct baton_backend {
    void *self;
    uint32_t schema; /* version of the exported state layout */

    /* Turn one request into one reply. Returns the reply length, or a negative errno. */
    int (*handle)(void *self, const void *in, size_t len, void *out, size_t cap);
    /* Write the state. Returns its length, or a negative errno. */
    int (*export_state)(void *self, void *out, size_t cap);
    /* Adopt state from this or an older schema. Returns 0, or a negative errno. */
    int (*import_state)(void *self, uint32_t schema, const void *in, size_t len);
};

/* Serves requests until killed. Returns an exit status only on a setup error. */
int baton_backend_main(const struct baton_backend *backend);

#endif
