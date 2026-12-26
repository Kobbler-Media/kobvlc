#include <stdio.h>
#include <string.h>
#include <stdint.h>

typedef struct ASurfaceControl ASurfaceControl;
typedef struct ASurfaceTransaction ASurfaceTransaction;
struct AHardwareBuffer;
enum { ASURFACE_TRANSACTION_VISIBILITY_HIDE = 0 };

struct asurface_control_api
{
    struct {
        void (*release)(ASurfaceControl *);
    } ASurfaceControl;
    struct {
        ASurfaceTransaction *(*create)(void);
        void (*delete)(ASurfaceTransaction *);
        void (*apply)(ASurfaceTransaction *);
        void (*setVisibility)(ASurfaceTransaction *, ASurfaceControl *, int8_t);
        void (*reparent)(ASurfaceTransaction *, ASurfaceControl *, ASurfaceControl *);
    } ASurfaceTransaction;
};

#include "asc_layer.h"

static struct { int visible, attached, pending_visible, pending_attached, held, open; } layer;
static int out_of_memory;
static int txn;

static ASurfaceTransaction *create(void)
{
    if (out_of_memory)
        return NULL;
    layer.open++;
    return (ASurfaceTransaction *)&txn;
}
static void delete(ASurfaceTransaction *t) { (void)t; layer.open--; }
static void apply(ASurfaceTransaction *t)
{
    (void)t;
    layer.visible = layer.pending_visible;
    layer.attached = layer.pending_attached;
}
static void set_visibility(ASurfaceTransaction *t, ASurfaceControl *sc, int8_t v)
{
    (void)t; (void)sc;
    layer.pending_visible = v;
}
static void reparent(ASurfaceTransaction *t, ASurfaceControl *sc, ASurfaceControl *parent)
{
    (void)t; (void)sc;
    layer.pending_attached = parent != NULL;
}
static void release(ASurfaceControl *sc) { (void)sc; layer.held--; }

static int check(const char *name, int ok)
{
    printf("%-4s %s\n", ok ? "ok" : "FAIL", name);
    return !ok;
}

int main(void)
{
    static const struct asurface_control_api api = {
        .ASurfaceControl = { .release = release },
        .ASurfaceTransaction = {
            .create = create, .delete = delete, .apply = apply,
            .setVisibility = set_visibility, .reparent = reparent,
        },
    };
    int failures = 0;

    for (out_of_memory = 0; out_of_memory < 2; out_of_memory++)
    {
        memset(&layer, 0, sizeof(layer));
        layer.visible = layer.attached = layer.pending_visible = layer.pending_attached = layer.held = 1;
        asc_layer_Remove(&api, (ASurfaceControl *)&layer);
        if (!out_of_memory)
        {
            failures += check("a closed display's layer leaves the screen", !layer.visible);
            failures += check("and its parent, so that nothing keeps its buffers", !layer.attached);
        }
        failures += check(out_of_memory ? "given up without a transaction too" : "and is given up",
                          layer.held == 0 && layer.open == 0);
    }
    return failures != 0;
}
