/* Blouse GTK4/libadwaita/WebKitGTK C shim.
 *
 * Thin glue only: owns widgets and the GLib event pump, queues events for the
 * Blood event loop, and executes display/navigation requests. Browser policy
 * lives in Blood. Strings cross the ABI as (pointer, length) byte slices.
 */
#ifndef BLOUSE_GTK_H
#define BLOUSE_GTK_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Input modes. They decide whether the window's capture-phase key controller
 * consumes a key for Blood or lets WebKit/page scripts see it. */
#define BLOUSE_MODE_NORMAL 0
#define BLOUSE_MODE_INSERT 1
#define BLOUSE_MODE_COMMAND 2
#define BLOUSE_MODE_HINT 3
#define BLOUSE_MODE_FIND 4
#define BLOUSE_MODE_PASSTHROUGH 5

/* Event kinds. Numeric values are shared with src/shim.blood. */
#define BLOUSE_EV_NONE 0
#define BLOUSE_EV_READY 1
#define BLOUSE_EV_KEY 2
#define BLOUSE_EV_LOAD_CHANGED 3
#define BLOUSE_EV_LOAD_FAILED 4
#define BLOUSE_EV_TITLE 5
#define BLOUSE_EV_URI 6
#define BLOUSE_EV_PROGRESS 7
#define BLOUSE_EV_NEW_WINDOW 8
#define BLOUSE_EV_PAGE_MESSAGE 9
#define BLOUSE_EV_SYSTEM_THEME 10
#define BLOUSE_EV_QUIT_REQUEST 11
#define BLOUSE_EV_DOWNLOAD_STARTED 12
#define BLOUSE_EV_DOWNLOAD_FINISHED 13
#define BLOUSE_EV_FIND_RESULT 14
#define BLOUSE_EV_CLIPBOARD_TEXT 15
#define BLOUSE_EV_TAB_SELECT 16
#define BLOUSE_EV_TAB_CLOSE 17
#define BLOUSE_EV_NEW_TAB 18
#define BLOUSE_EV_PROCESS_CRASH 19
#define BLOUSE_EV_WAKE 20
#define BLOUSE_EV_PLUGIN_RESPONSE 21
#define BLOUSE_EV_SIDEBAR_CYCLE 22

#define BLOUSE_MAX_WORKERS 16

/* Modifier bits in BlouseEvent.mods. */
#define BLOUSE_MOD_CTRL 1
#define BLOUSE_MOD_ALT 2
#define BLOUSE_MOD_SHIFT 4
#define BLOUSE_MOD_SUPER 8

#define BLOUSE_MAX_VIEWS 32

/* Flat event record filled by blouse_next_event. */
typedef struct BlouseEvent {
    int32_t kind;
    int32_t mods;
    uint32_t keyval;
    uint32_t unicode;
    int64_t a;
    int64_t b;
    int64_t c;
} BlouseEvent;

/* ---- lifecycle and event pump ---- */

int32_t blouse_app_start(const uint8_t *app_id, size_t app_id_len,
                         int32_t width, int32_t height);
/* Pumps GLib until an event is queued. Returns 0 when the application exits. */
int32_t blouse_next_event(BlouseEvent *out);
uint64_t blouse_event_text_len(void);
/* Copies the current event's text into out (up to cap bytes); returns the full length. */
uint64_t blouse_event_text_copy(uint8_t *out, size_t cap);
void blouse_quit(void);
void blouse_present_window(void);
int32_t blouse_system_dark(void);
void blouse_set_fullscreen(int32_t enabled);

/* ---- theme and chrome ---- */

/* colors: 16 base16 RGB values (0xRRGGBB) in slot order base00..base0F.
 * Applies an explicit Base16 override on top of the Adwaita chrome. */
void blouse_set_palette(const uint32_t *colors, size_t len);
/* Returns to the live Adwaita system theme (light/dark, accent from libadwaita). */
void blouse_clear_palette(void);
/* Resolves current semantic UI colors as RGB values (0xRRGGBB):
 * [bg, fg, accent_bg, accent_fg, error_bg, error_fg, warning_bg, warning_fg,
 *  success_bg, success_fg, accent_color, muted_fg].
 * Works for both the Adwaita system theme and explicit Base16 overrides. */
int32_t blouse_read_colors(uint32_t *out, size_t len);
void blouse_set_font(const uint8_t *font, size_t len);
void blouse_set_mode(int32_t mode);
/* text is newline-separated rows; styles holds one byte per row (see blouse.blood). */
void blouse_set_panel(const uint8_t *text, size_t text_len,
                      const uint8_t *styles, size_t styles_len,
                      int32_t cursor_on);
/* titles is newline-separated; count entries; active is a zero-based index;
 * ids holds the matching view ids (used for favicons). */
void blouse_set_tabs(int32_t active, const uint8_t *titles, size_t titles_len,
                     int32_t count, const int32_t *ids, size_t ids_len);
void blouse_set_title(const uint8_t *title, size_t len);
/* 0 = hidden, 1 = expanded (favicon + title), 2 = compact (icons only). */
void blouse_sidebar_set(int32_t mode);
int32_t blouse_sidebar_get(void);

/* ---- views (tabs) ---- */

int32_t blouse_view_new(int32_t id, const uint8_t *user_script, size_t script_len);
void blouse_view_close(int32_t id);
void blouse_view_show(int32_t id);
void blouse_view_load(int32_t id, const uint8_t *uri, size_t uri_len);
void blouse_view_back(int32_t id);
void blouse_view_forward(int32_t id);
void blouse_view_reload(int32_t id);
void blouse_view_stop(int32_t id);
void blouse_view_focus(int32_t id);
/* Evaluates JS in the isolated "blouse" world. */
void blouse_view_eval(int32_t id, const uint8_t *js, size_t js_len);
void blouse_view_find(int32_t id, const uint8_t *text, size_t text_len,
                      int32_t forward, int32_t again);
void blouse_view_find_stop(int32_t id);
void blouse_view_zoom(int32_t id, double factor);

/* ---- desktop services ---- */

void blouse_clipboard_set(const uint8_t *text, size_t len);
void blouse_clipboard_get(void);

/* Thread-safe wake for plugin workers: queues EV_WAKE on the GTK main context. */
void blouse_wake(void);

/* ---- plugin worker message queues (thread-safe) ----
 * UI -> worker: one text request at a time via blouse_worker_send. The worker
 * blocks in blouse_worker_wait, copies the borrowed current request with
 * blouse_worker_take, and replies with blouse_worker_reply, which queues an
 * EV_PLUGIN_RESPONSE on the GTK main context. blouse_worker_close makes the
 * worker's wait return -1 so the thread can exit. */
int32_t blouse_worker_send(int32_t id, const uint8_t *data, size_t len);
int64_t blouse_worker_wait(int32_t id);
uint64_t blouse_worker_take(int32_t id, uint8_t *out, size_t cap);
void blouse_worker_reply(int32_t id, const uint8_t *data, size_t len);
void blouse_worker_close(int32_t id);

#ifdef __cplusplus
}
#endif

#endif /* BLOUSE_GTK_H */
