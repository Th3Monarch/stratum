/*
 * stratum-toplevel.c — minimal Wayland client for wlr-foreign-toplevel-management-unstable-v1.
 * Used by StratumOS taskbar & Alt+Tab to list/focus/minimize/close external labwc/XWayland/Wine windows.
 *
 * Commands:
 *   stratum-toplevel list
 *   stratum-toplevel activate <key>
 *   stratum-toplevel minimize <key>
 *   stratum-toplevel close <key>
 *   stratum-toplevel --help
 */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <wayland-client.h>
#include "wlr-foreign-toplevel-management-unstable-v1-client-protocol.h"

#define MAX_TOPLEVELS 64

typedef struct {
    struct zwlr_foreign_toplevel_handle_v1 *handle;
    char app_id[128];
    char title[256];
    int active;
    int minimized;
    int maximized;
    int closed;
    int idx;
} Toplevel;

typedef struct {
    struct zwlr_foreign_toplevel_manager_v1 *manager;
    struct wl_seat *seat;
    Toplevel items[MAX_TOPLEVELS];
    int count;
} App;

static void sanitize_field(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0) return;
    if (!src) { dst[0] = '\0'; return; }
    size_t j = 0;
    for (size_t i = 0; src[i] != '\0' && j + 1 < cap; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c == '\t' || c == '\n' || c == '\r') {
            dst[j++] = ' ';
        } else {
            dst[j++] = (char)c;
        }
    }
    dst[j] = '\0';
}

static int is_stratum_self(const Toplevel *t) {
    if (strcasecmp(t->app_id, "stratum") == 0) return 1;
    if (strcasecmp(t->title, "stratum") == 0) return 1;
    return 0;
}

static void make_key(const Toplevel *t, char *out, size_t cap) {
    snprintf(out, cap, "%d|%s|%s", t->idx, t->app_id, t->title);
}

static void handle_title(void *data, struct zwlr_foreign_toplevel_handle_v1 *h, const char *title) {
    (void)h;
    Toplevel *t = (Toplevel *)data;
    sanitize_field(t->title, sizeof(t->title), title);
}

static void handle_app_id(void *data, struct zwlr_foreign_toplevel_handle_v1 *h, const char *app_id) {
    (void)h;
    Toplevel *t = (Toplevel *)data;
    sanitize_field(t->app_id, sizeof(t->app_id), app_id);
}

static void handle_output_enter(void *data, struct zwlr_foreign_toplevel_handle_v1 *h, struct wl_output *o) {
    (void)data; (void)h; (void)o;
}

static void handle_output_leave(void *data, struct zwlr_foreign_toplevel_handle_v1 *h, struct wl_output *o) {
    (void)data; (void)h; (void)o;
}

static void handle_state(void *data, struct zwlr_foreign_toplevel_handle_v1 *h, struct wl_array *state) {
    (void)h;
    Toplevel *t = (Toplevel *)data;
    t->active = 0;
    t->minimized = 0;
    t->maximized = 0;
    uint32_t *st;
    wl_array_for_each(st, state) {
        if (*st == ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_ACTIVATED) t->active = 1;
        else if (*st == ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_MINIMIZED) t->minimized = 1;
        else if (*st == ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_MAXIMIZED) t->maximized = 1;
    }
}

static void handle_done(void *data, struct zwlr_foreign_toplevel_handle_v1 *h) {
    (void)data; (void)h;
}

static void handle_closed(void *data, struct zwlr_foreign_toplevel_handle_v1 *h) {
    (void)h;
    Toplevel *t = (Toplevel *)data;
    t->closed = 1;
}

static void handle_parent(void *data, struct zwlr_foreign_toplevel_handle_v1 *h, struct zwlr_foreign_toplevel_handle_v1 *parent) {
    (void)data; (void)h; (void)parent;
}

static const struct zwlr_foreign_toplevel_handle_v1_listener toplevel_listener = {
    .title = handle_title,
    .app_id = handle_app_id,
    .output_enter = handle_output_enter,
    .output_leave = handle_output_leave,
    .state = handle_state,
    .done = handle_done,
    .closed = handle_closed,
    .parent = handle_parent,
};

static void manager_toplevel(void *data, struct zwlr_foreign_toplevel_manager_v1 *mgr, struct zwlr_foreign_toplevel_handle_v1 *handle) {
    (void)mgr;
    App *app = (App *)data;
    if (app->count >= MAX_TOPLEVELS) {
        zwlr_foreign_toplevel_handle_v1_destroy(handle);
        return;
    }
    Toplevel *t = &app->items[app->count];
    memset(t, 0, sizeof(*t));
    t->handle = handle;
    t->idx = app->count;
    app->count++;
    zwlr_foreign_toplevel_handle_v1_add_listener(handle, &toplevel_listener, t);
}

static void manager_finished(void *data, struct zwlr_foreign_toplevel_manager_v1 *mgr) {
    (void)data; (void)mgr;
}

static const struct zwlr_foreign_toplevel_manager_v1_listener manager_listener = {
    .toplevel = manager_toplevel,
    .finished = manager_finished,
};

static void registry_global(void *data, struct wl_registry *reg, uint32_t name, const char *interface, uint32_t version) {
    App *app = (App *)data;
    if (strcmp(interface, zwlr_foreign_toplevel_manager_v1_interface.name) == 0 && !app->manager) {
        uint32_t v = version < 3 ? version : 3;
        app->manager = wl_registry_bind(reg, name, &zwlr_foreign_toplevel_manager_v1_interface, v);
        zwlr_foreign_toplevel_manager_v1_add_listener(app->manager, &manager_listener, app);
    } else if (strcmp(interface, wl_seat_interface.name) == 0 && !app->seat) {
        uint32_t v = version < 5 ? version : 5;
        app->seat = wl_registry_bind(reg, name, &wl_seat_interface, v);
    }
}

static void registry_remove(void *data, struct wl_registry *reg, uint32_t name) {
    (void)data; (void)reg; (void)name;
}

static const struct wl_registry_listener registry_listener = {
    .global = registry_global,
    .global_remove = registry_remove,
};

static Toplevel *find_target(App *app, const char *key) {
    char buf[416];
    char suffix[400];
    for (int i = 0; i < app->count; i++) {
        Toplevel *t = &app->items[i];
        if (t->closed || is_stratum_self(t)) continue;
        make_key(t, buf, sizeof(buf));
        if (strcmp(buf, key) == 0) return t;
    }
    const char *bar = strchr(key, '|');
    const char *want_suffix = bar ? bar + 1 : key;
    for (int i = 0; i < app->count; i++) {
        Toplevel *t = &app->items[i];
        if (t->closed || is_stratum_self(t)) continue;
        snprintf(suffix, sizeof(suffix), "%s|%s", t->app_id, t->title);
        if (strcmp(suffix, want_suffix) == 0) return t;
    }
    int idx = atoi(key);
    if (idx >= 0 && idx < app->count && !app->items[idx].closed && !is_stratum_self(&app->items[idx])) {
        return &app->items[idx];
    }
    return NULL;
}

int main(int argc, char **argv) {
    if (argc < 2 || strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0) {
        printf("usage: stratum-toplevel list | activate <key> | minimize <key> | close <key>\n");
        return 0;
    }
    const char *cmd = argv[1];
    int need_key = (strcmp(cmd, "activate") == 0 || strcmp(cmd, "minimize") == 0 || strcmp(cmd, "close") == 0);
    if (need_key && argc < 3) {
        fprintf(stderr, "stratum-toplevel: missing window key for '%s'\n", cmd);
        return 2;
    }

    struct wl_display *dpy = wl_display_connect(NULL);
    if (!dpy) {
        return 0;
    }

    App app;
    memset(&app, 0, sizeof(app));
    struct wl_registry *reg = wl_display_get_registry(dpy);
    wl_registry_add_listener(reg, &registry_listener, &app);
    wl_display_roundtrip(dpy);
    if (!app.manager) {
        wl_registry_destroy(reg);
        wl_display_disconnect(dpy);
        return 0;
    }
    wl_display_roundtrip(dpy);
    wl_display_roundtrip(dpy);

    if (strcmp(cmd, "list") == 0) {
        char key[416];
        for (int i = 0; i < app.count; i++) {
            Toplevel *t = &app.items[i];
            if (t->closed || is_stratum_self(t)) continue;
            make_key(t, key, sizeof(key));
            char flags[8];
            int fp = 0;
            if (t->active) flags[fp++] = 'A';
            if (t->minimized) flags[fp++] = 'M';
            if (t->maximized) flags[fp++] = 'X';
            flags[fp] = '\0';
            printf("%s\t%s\t%s\t%s\n", key, t->app_id, flags, t->title);
        }
    } else if (need_key) {
        Toplevel *t = find_target(&app, argv[2]);
        if (t) {
            if (strcmp(cmd, "activate") == 0) {
                if (t->minimized) zwlr_foreign_toplevel_handle_v1_unset_minimized(t->handle);
                if (app.seat) zwlr_foreign_toplevel_handle_v1_activate(t->handle, app.seat);
            } else if (strcmp(cmd, "minimize") == 0) {
                if (t->minimized) zwlr_foreign_toplevel_handle_v1_unset_minimized(t->handle);
                else zwlr_foreign_toplevel_handle_v1_set_minimized(t->handle);
            } else if (strcmp(cmd, "close") == 0) {
                zwlr_foreign_toplevel_handle_v1_close(t->handle);
            }
            wl_display_roundtrip(dpy);
        }
    }

    for (int i = 0; i < app.count; i++) {
        if (app.items[i].handle) zwlr_foreign_toplevel_handle_v1_destroy(app.items[i].handle);
    }
    if (app.manager) zwlr_foreign_toplevel_manager_v1_destroy(app.manager);
    if (app.seat) wl_seat_destroy(app.seat);
    wl_registry_destroy(reg);
    wl_display_disconnect(dpy);
    return 0;
}
