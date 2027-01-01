/* Blouse GTK4/libadwaita/WebKitGTK C shim.
 *
 * The Blood main loop owns all policy. This file builds the Adwaita shell,
 * pumps GLib on demand (blouse_next_event), and turns GTK/WebKit callbacks
 * into queued POD events. No browser logic lives here.
 */
#include "blouse_gtk.h"

#include <adwaita.h>
#include <gtk/gtk.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <cairo.h>
#include <webkit/webkit.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* ------------------------------------------------------------------ */
/* Event queue                                                         */
/* ------------------------------------------------------------------ */

typedef struct QEvent {
    int32_t kind;
    int32_t mods;
    uint32_t keyval;
    uint32_t unicode;
    int64_t a;
    int64_t b;
    int64_t c;
    char *text;
    struct QEvent *next;
} QEvent;

static QEvent *g_q_head = NULL;
static QEvent *g_q_tail = NULL;
static char *g_event_text = NULL;
static size_t g_event_text_len = 0;

static void enqueue_event(int32_t kind, int64_t a, int64_t b, int64_t c,
                          const char *text) {
    QEvent *ev = g_new0(QEvent, 1);
    ev->kind = kind;
    ev->a = a;
    ev->b = b;
    ev->c = c;
    ev->text = text ? g_strdup(text) : NULL;
    if (g_q_tail) {
        g_q_tail->next = ev;
        g_q_tail = ev;
    } else {
        g_q_head = g_q_tail = ev;
    }
}

static void enqueue_key(guint keyval, GdkModifierType state) {
    QEvent *ev = g_new0(QEvent, 1);
    int32_t mods = 0;
    if (state & GDK_CONTROL_MASK) mods |= BLOUSE_MOD_CTRL;
    if (state & GDK_ALT_MASK) mods |= BLOUSE_MOD_ALT;
    if (state & GDK_SHIFT_MASK) mods |= BLOUSE_MOD_SHIFT;
    if (state & GDK_SUPER_MASK) mods |= BLOUSE_MOD_SUPER;
    ev->kind = BLOUSE_EV_KEY;
    ev->mods = mods;
    ev->keyval = (uint32_t)keyval;
    ev->unicode = (uint32_t)gdk_keyval_to_unicode(keyval);
    if (g_q_tail) {
        g_q_tail->next = ev;
        g_q_tail = ev;
    } else {
        g_q_head = g_q_tail = ev;
    }
}

/* ------------------------------------------------------------------ */
/* Application state                                                   */
/* ------------------------------------------------------------------ */

typedef struct {
    int32_t id;
    WebKitWebView *view;
    WebKitFindController *find;
    GdkTexture *favicon;
    gboolean valid;
    int last_progress;
} ViewSlot;

typedef struct {
    char *text;
    int style;
} PanelLine;

static AdwApplication *g_app = NULL;
static GtkWindow *g_window = NULL;
static AdwToolbarView *g_toolbar = NULL;
static AdwHeaderBar *g_header = NULL;
static AdwWindowTitle *g_window_title = NULL;
static AdwOverlaySplitView *g_split = NULL;
static GtkListBox *g_tab_list = NULL;
static GtkWidget *g_sidebar = NULL;
static GtkWidget *g_panel = NULL;
static GtkStack *g_stack = NULL;
static GtkWidget *g_sidebar_toggle = NULL;
static GtkCssProvider *g_css = NULL;
static GtkEventController *g_key_controller = NULL;
static ViewSlot g_views[BLOUSE_MAX_VIEWS];
static int32_t g_current_view = 0;

static uint32_t g_palette[16];
static gboolean g_palette_set = FALSE;
static PangoFontDescription *g_font_desc = NULL;
static int g_line_height = 20;
static GPtrArray *g_lines = NULL;
static gboolean g_cursor_on = FALSE;

static int32_t g_input_mode = BLOUSE_MODE_NORMAL;
static gboolean g_quitting = FALSE;
static gboolean g_updating_tabs = FALSE;
static char **g_tab_titles = NULL;
static int g_tab_count = 0;
static int g_tab_active = 0;
static int32_t g_tab_ids[64];
static int32_t g_sidebar_mode = 1; /* 0 hidden, 1 expanded, 2 compact icons */
static gboolean g_compact_tabs = FALSE;
static AdwAnimation *g_sidebar_anim = NULL;
static gboolean g_sidebar_animating = FALSE;
static double g_sidebar_expanded_width = 220.0;
static gboolean g_presented = FALSE;
static int32_t g_start_width = 1200;
static int32_t g_start_height = 800;
static gboolean g_downloads_connected = FALSE;

static void blouse_trace(const char *label) {
    static int enabled = -1;
    static gint64 t0 = 0;
    if (enabled < 0) {
        enabled = getenv("BLOUSE_STARTUP_TRACE") ? 1 : 0;
        t0 = g_get_monotonic_time();
    }
    if (!enabled) return;
    gint64 dt = (g_get_monotonic_time() - t0) / 1000;
    fprintf(stderr, "[c +%lldms] %s\n", (long long)dt, label);
}

static char *dup_bytes(const uint8_t *p, size_t n) {
    if (!p || n == 0) return g_strdup("");
    char *s = g_malloc(n + 1);
    memcpy(s, p, n);
    s[n] = '\0';
    return s;
}

static void rounded_rect(cairo_t *cr, double x, double y, double w, double h,
                         double r) {
    if (r > w / 2.0) r = w / 2.0;
    if (r > h / 2.0) r = h / 2.0;
    if (r < 0.0) r = 0.0;
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -M_PI / 2.0, 0.0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0.0, M_PI / 2.0);
    cairo_arc(cr, x + r, y + h - r, r, M_PI / 2.0, M_PI);
    cairo_arc(cr, x + r, y + r, r, M_PI, 3.0 * M_PI / 2.0);
    cairo_close_path(cr);
}

/* ------------------------------------------------------------------ */
/* Style                                                               */
/* ------------------------------------------------------------------ */

#define ROW_STYLE_STATUS 0
#define ROW_STYLE_MUTED 1
#define ROW_STYLE_ERROR 2
#define ROW_STYLE_ACCENT 3
#define ROW_STYLE_INPUT 4
#define ROW_STYLE_COMPLETION 5
#define ROW_STYLE_SELECTED 6
#define ROW_STYLE_WARNING 7
#define ROW_STYLE_SUCCESS 8

static GdkRGBA lookup_color(const char *name, const char *fallback_name, GdkRGBA fallback) {
    GdkRGBA c;
    if (g_window) {
        GtkStyleContext *ctx = gtk_widget_get_style_context(GTK_WIDGET(g_window));
        if (ctx && gtk_style_context_lookup_color(ctx, name, &c)) return c;
        if (fallback_name && gtk_style_context_lookup_color(ctx, fallback_name, &c)) return c;
    }
    return fallback;
}

static uint32_t rgba_rgb(const GdkRGBA *c) {
    int r = (int)(c->red * 255.0 + 0.5);
    int g = (int)(c->green * 255.0 + 0.5);
    int b = (int)(c->blue * 255.0 + 0.5);
    if (r < 0) r = 0;
    if (r > 255) r = 255;
    if (g < 0) g = 0;
    if (g > 255) g = 255;
    if (b < 0) b = 0;
    if (b > 255) b = 255;
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static void on_css_parse_error(GtkCssProvider *provider, GtkCssSection *section,
                               GError *error, gpointer data) {
    (void)provider;
    (void)section;
    (void)data;
    fprintf(stderr, "blouse: CSS parse error: %s\n",
            error ? error->message : "unknown error");
}

static void apply_css(void) {
    blouse_trace("apply_css enter");
    if (!g_css) return;
    char hex[16][8];
    for (int i = 0; i < 16; i++) {
        snprintf(hex[i], sizeof(hex[i]), "#%06x", g_palette[i] & 0xffffffu);
    }
    GString *s = g_string_new(NULL);
    if (g_palette_set) {
    /* Override libadwaita's named colors so native widgets follow Base16. */
    g_string_append_printf(s, "@define-color accent_color %s;\n", hex[0x0d]);
    g_string_append_printf(s, "@define-color accent_bg_color %s;\n", hex[0x0d]);
    g_string_append_printf(s, "@define-color accent_fg_color %s;\n", hex[0x00]);
    g_string_append_printf(s, "@define-color destructive_color %s;\n", hex[0x08]);
    g_string_append_printf(s, "@define-color destructive_bg_color %s;\n", hex[0x08]);
    g_string_append_printf(s, "@define-color destructive_fg_color %s;\n", hex[0x00]);
    g_string_append_printf(s, "@define-color success_color %s;\n", hex[0x0b]);
    g_string_append_printf(s, "@define-color success_bg_color %s;\n", hex[0x0b]);
    g_string_append_printf(s, "@define-color success_fg_color %s;\n", hex[0x00]);
    g_string_append_printf(s, "@define-color warning_color %s;\n", hex[0x09]);
    g_string_append_printf(s, "@define-color warning_bg_color %s;\n", hex[0x09]);
    g_string_append_printf(s, "@define-color warning_fg_color %s;\n", hex[0x00]);
    g_string_append_printf(s, "@define-color error_color %s;\n", hex[0x08]);
    g_string_append_printf(s, "@define-color error_bg_color %s;\n", hex[0x08]);
    g_string_append_printf(s, "@define-color error_fg_color %s;\n", hex[0x00]);
    g_string_append_printf(s, "@define-color window_bg_color %s;\n", hex[0x00]);
    g_string_append_printf(s, "@define-color window_fg_color %s;\n", hex[0x05]);
    g_string_append_printf(s, "@define-color view_bg_color %s;\n", hex[0x00]);
    g_string_append_printf(s, "@define-color view_fg_color %s;\n", hex[0x05]);
    g_string_append_printf(s, "@define-color headerbar_bg_color %s;\n", hex[0x00]);
    g_string_append_printf(s, "@define-color headerbar_fg_color %s;\n", hex[0x05]);
    g_string_append_printf(s, "@define-color headerbar_border_color %s;\n", hex[0x02]);
    g_string_append_printf(s, "@define-color headerbar_backdrop_color %s;\n", hex[0x00]);
    g_string_append_printf(s, "@define-color headerbar_shade_color %s;\n", hex[0x02]);
    g_string_append_printf(s, "@define-color sidebar_bg_color %s;\n", hex[0x01]);
    g_string_append_printf(s, "@define-color sidebar_fg_color %s;\n", hex[0x05]);
    g_string_append_printf(s, "@define-color sidebar_backdrop_color %s;\n", hex[0x01]);
    g_string_append_printf(s, "@define-color sidebar_shade_color %s;\n", hex[0x02]);
    g_string_append_printf(s, "@define-color secondary_sidebar_bg_color %s;\n", hex[0x01]);
    g_string_append_printf(s, "@define-color secondary_sidebar_fg_color %s;\n", hex[0x05]);
    g_string_append_printf(s, "@define-color card_bg_color %s;\n", hex[0x01]);
    g_string_append_printf(s, "@define-color card_fg_color %s;\n", hex[0x05]);
    g_string_append_printf(s, "@define-color card_shade_color %s;\n", hex[0x02]);
    g_string_append_printf(s, "@define-color dialog_bg_color %s;\n", hex[0x01]);
    g_string_append_printf(s, "@define-color dialog_fg_color %s;\n", hex[0x05]);
    g_string_append_printf(s, "@define-color popover_bg_color %s;\n", hex[0x01]);
    g_string_append_printf(s, "@define-color popover_fg_color %s;\n", hex[0x05]);
    g_string_append_printf(s, "@define-color shade_color %s;\n", hex[0x02]);
    g_string_append_printf(s, "@define-color scrollbar_outline_color %s;\n", hex[0x00]);
    }
    /* Structural Adwaita styling: uses named colors only, so it follows either
     * libadwaita's system palette or our Base16 overrides above. */
    g_string_append(s,
        ".blouse { background-color: @window_bg_color; color: @window_fg_color; }\n"
        "headerbar { background: @headerbar_bg_color; color: @headerbar_fg_color;"
        " box-shadow: none; border-bottom: 1px solid @headerbar_border_color;"
        " min-height: 46px; }\n"
        "headerbar windowcontrols button { color: @headerbar_fg_color; }\n"
        ".blouse-sidebar { background-color: @sidebar_bg_color;"
        " border-right: 1px solid @sidebar_shade_color; }\n"
        ".blouse-tab-list { background: transparent; padding: 6px; }\n"
        ".blouse-tab-row { border-radius: 6px; margin-bottom: 2px; padding: 0;"
        " background: transparent; }\n"
        ".blouse-tab-row:hover { background-color: alpha(@sidebar_fg_color, 0.08); }\n"
        ".blouse-tab-row:selected { background-color: @accent_bg_color;"
        " color: @accent_fg_color; }\n"
        ".blouse-tab { padding: 6px 6px 6px 14px; min-height: 24px; }\n"
        ".blouse-tab-title { color: inherit; }\n"
        ".blouse-tab-row:selected .blouse-tab-title { font-weight: bold; }\n"
        "button.blouse-tab-close { min-width: 24px; min-height: 24px; padding: 0;"
        " margin: 0; border-radius: 9999px; background: transparent;"
        " box-shadow: none; color: inherit; }\n"
        "button.blouse-tab-close:hover {"
        " background-color: alpha(@sidebar_fg_color, 0.12); }\n"
        ".blouse-tab-row:selected button.blouse-tab-close:hover {"
        " background-color: alpha(@accent_fg_color, 0.18); }\n"
        ".blouse-tab-icon { -gtk-icon-size: 16px; }\n");
    gtk_css_provider_load_from_string(g_css, s->str);
    g_string_free(s, TRUE);
    if (g_window) gtk_widget_queue_draw(GTK_WIDGET(g_window));
    if (g_panel) gtk_widget_queue_draw(g_panel);
    blouse_trace("apply_css done");
}

void blouse_clear_palette(void) {
    blouse_trace("clear_palette enter");
    g_palette_set = FALSE;
    apply_css();
    blouse_trace("clear_palette done");
}

int32_t blouse_read_colors(uint32_t *out, size_t len) {
    blouse_trace("read_colors enter");
    GdkRGBA white = { 1.0, 1.0, 1.0, 1.0 };
    GdkRGBA black = { 0.0, 0.0, 0.0, 1.0 };
    GdkRGBA bg = lookup_color("view_bg_color", "theme_bg_color", white);
    GdkRGBA fg = lookup_color("view_fg_color", "theme_fg_color", black);
    GdkRGBA accent_bg = lookup_color("accent_bg_color", "theme_selected_bg_color", fg);
    GdkRGBA accent_fg = lookup_color("accent_fg_color", "theme_selected_fg_color", bg);
    GdkRGBA error_bg = lookup_color("destructive_bg_color", "destructive_color", accent_bg);
    GdkRGBA error_fg = lookup_color("destructive_fg_color", "accent_fg_color", accent_fg);
    GdkRGBA warn_bg = lookup_color("warning_bg_color", "warning_color", accent_bg);
    GdkRGBA warn_fg = lookup_color("warning_fg_color", "accent_fg_color", accent_fg);
    GdkRGBA ok_bg = lookup_color("success_bg_color", "success_color", accent_bg);
    GdkRGBA ok_fg = lookup_color("success_fg_color", "accent_fg_color", accent_fg);
    GdkRGBA accent = lookup_color("accent_color", "accent_bg_color", accent_bg);
    GdkRGBA muted = fg;
    muted.alpha = 0.65;
    uint32_t colors[12] = {
        rgba_rgb(&bg), rgba_rgb(&fg),
        rgba_rgb(&accent_bg), rgba_rgb(&accent_fg),
        rgba_rgb(&error_bg), rgba_rgb(&error_fg),
        rgba_rgb(&warn_bg), rgba_rgb(&warn_fg),
        rgba_rgb(&ok_bg), rgba_rgb(&ok_fg),
        rgba_rgb(&accent), rgba_rgb(&muted),
    };
    if (out && len > 0) {
        size_t n = len < 12 ? len : 12;
        for (size_t i = 0; i < n; i++) out[i] = colors[i];
    }
    return 12;
}

/* ------------------------------------------------------------------ */
/* Panel drawing                                                       */
/* ------------------------------------------------------------------ */

static void free_panel_lines(void) {
    if (g_lines) {
        g_ptr_array_unref(g_lines);
        g_lines = NULL;
    }
}

static int compute_line_height(void) {
    if (!g_font_desc) {
        g_font_desc = pango_font_description_from_string("monospace 11");
    }
    if (!g_panel) return 20;
    PangoContext *ctx = gtk_widget_get_pango_context(g_panel);
    if (!ctx) return 20;
    PangoFontMetrics *metrics = pango_context_get_metrics(ctx, g_font_desc, NULL);
    int ascent = pango_font_metrics_get_ascent(metrics);
    int descent = pango_font_metrics_get_descent(metrics);
    pango_font_metrics_unref(metrics);
    int h = (ascent + descent + PANGO_SCALE - 1) / PANGO_SCALE;
    return h < 12 ? 12 : h;
}

static int row_height(void) {
    return g_line_height + 10;
}

static void update_panel_height(void) {
    if (!g_panel) return;
    int rows = g_lines ? (int)g_lines->len : 1;
    if (rows < 1) rows = 1;
    int rh = row_height();
    int h = 6 + rows * rh + (rows - 1) * 2 + 6;
    gtk_widget_set_size_request(g_panel, -1, h);
    gtk_widget_queue_draw(g_panel);
}

static void set_rgba(cairo_t *cr, const GdkRGBA *c, double alpha) {
    cairo_set_source_rgba(cr, c->red, c->green, c->blue, alpha);
}

static void panel_draw(GtkDrawingArea *area, cairo_t *cr, int width, int height,
                       gpointer data) {
    (void)area;
    (void)data;
    GdkRGBA white = { 1.0, 1.0, 1.0, 1.0 };
    GdkRGBA black = { 0.0, 0.0, 0.0, 1.0 };
    GdkRGBA bg = lookup_color("sidebar_bg_color", "theme_bg_color", white);
    GdkRGBA fg = lookup_color("window_fg_color", "theme_fg_color", black);
    GdkRGBA border = lookup_color("headerbar_border_color", "sidebar_shade_color", fg);
    GdkRGBA input_bg = lookup_color("view_bg_color", "theme_base_color", bg);
    GdkRGBA accent_bg = lookup_color("accent_bg_color", "theme_selected_bg_color", fg);
    GdkRGBA accent_fg = lookup_color("accent_fg_color", "theme_selected_fg_color", bg);
    GdkRGBA accent = lookup_color("accent_color", "accent_bg_color", accent_bg);
    GdkRGBA error = lookup_color("destructive_color", "error_color", accent_bg);
    GdkRGBA warning = lookup_color("warning_color", "accent_color", accent);
    GdkRGBA success = lookup_color("success_color", "accent_color", accent);

    set_rgba(cr, &bg, 1.0);
    cairo_rectangle(cr, 0, 0, width, height);
    cairo_fill(cr);
    set_rgba(cr, &border, 1.0);
    cairo_rectangle(cr, 0, 0, width, 1);
    cairo_fill(cr);

    if (!g_font_desc) return;
    if (!g_lines || g_lines->len == 0) return;

    PangoLayout *layout = pango_cairo_create_layout(cr);
    pango_layout_set_font_description(layout, g_font_desc);
    pango_layout_set_single_paragraph_mode(layout, TRUE);
    pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_END);

    const double pad_x = 12.0;
    const double pad_top = 6.0;
    const int rh = row_height();
    const double inner_x = pad_x + 8.0;
    const double inner_w = width - 2.0 * pad_x - 16.0;
    if (inner_w > 10.0) {
        pango_layout_set_width(layout, (int)(inner_w * PANGO_SCALE));
    }

    for (guint i = 0; i < g_lines->len; i++) {
        PanelLine *line = g_ptr_array_index(g_lines, i);
        double y = pad_top + (double)i * (double)(rh + 2);
        int style = line->style;
        const GdkRGBA *text_color = &fg;
        double text_alpha = 1.0;
        gboolean has_bg = FALSE;
        gboolean has_outline = FALSE;

        switch (style) {
        case ROW_STYLE_STATUS:
            break;
        case ROW_STYLE_MUTED:
            text_alpha = 0.65;
            break;
        case ROW_STYLE_ERROR:
            text_color = &error;
            break;
        case ROW_STYLE_ACCENT:
            text_color = &accent;
            break;
        case ROW_STYLE_WARNING:
            text_color = &warning;
            break;
        case ROW_STYLE_SUCCESS:
            text_color = &success;
            break;
        case ROW_STYLE_INPUT:
            has_bg = TRUE;
            has_outline = TRUE;
            text_color = &fg;
            break;
        case ROW_STYLE_COMPLETION:
            break;
        case ROW_STYLE_SELECTED:
            has_bg = TRUE;
            text_color = &accent_fg;
            break;
        default:
            break;
        }

        if (has_bg) {
            rounded_rect(cr, pad_x, y, width - 2.0 * pad_x, rh, 6.0);
            set_rgba(cr, style == ROW_STYLE_SELECTED ? &accent_bg : &input_bg, 1.0);
            cairo_fill(cr);
        }
        if (has_outline) {
            rounded_rect(cr, pad_x + 0.5, y + 0.5, width - 2.0 * pad_x - 1.0,
                         rh - 1.0, 6.0);
            set_rgba(cr, &accent_bg, 1.0);
            cairo_set_line_width(cr, 1.0);
            cairo_stroke(cr);
        }

        pango_layout_set_text(layout, line->text ? line->text : "", -1);
        int text_w = 0;
        int text_h = 0;
        pango_layout_get_pixel_size(layout, &text_w, &text_h);
        double ty = y + ((double)rh - (double)text_h) / 2.0;
        set_rgba(cr, text_color, text_alpha);
        cairo_move_to(cr, inner_x, ty);
        pango_cairo_show_layout(cr, layout);

        if (g_cursor_on && style == ROW_STYLE_INPUT && i == g_lines->len - 1) {
            double cx = inner_x + (double)text_w + 1.0;
            double cy = y + ((double)rh - (double)g_line_height) / 2.0;
            rounded_rect(cr, cx, cy, 2.0, (double)g_line_height, 1.0);
            set_rgba(cr, &fg, 1.0);
            cairo_fill(cr);
        }
    }
    g_object_unref(layout);
}

/* ------------------------------------------------------------------ */
/* Tabs sidebar                                                        */
/* ------------------------------------------------------------------ */

static void on_tab_close_clicked(GtkButton *button, gpointer data) {
    (void)button;
    int index = GPOINTER_TO_INT(data);
    enqueue_event(BLOUSE_EV_TAB_CLOSE, index, 0, 0, NULL);
}

static void on_tab_row_selected(GtkListBox *box, GtkListBoxRow *row, gpointer data) {
    (void)box;
    (void)data;
    if (g_updating_tabs || !row) return;
    int index = gtk_list_box_row_get_index(row);
    if (index >= 0) enqueue_event(BLOUSE_EV_TAB_SELECT, index, 0, 0, NULL);
}

static void on_new_tab_clicked(GtkButton *button, gpointer data) {
    (void)button;
    (void)data;
    enqueue_event(BLOUSE_EV_NEW_TAB, 0, 0, 0, NULL);
}

static void on_sidebar_toggle_clicked(GtkButton *button, gpointer data) {
    (void)button;
    (void)data;
    enqueue_event(BLOUSE_EV_SIDEBAR_CYCLE, 0, 0, 0, NULL);
}

static void clear_tab_rows(void) {
    if (!g_tab_list) return;
    GtkWidget *child;
    while ((child = gtk_widget_get_first_child(GTK_WIDGET(g_tab_list)))) {
        gtk_list_box_remove(g_tab_list, child);
    }
}

static void set_accessible_label(GtkWidget *widget, const char *label) {
    gtk_accessible_update_property(GTK_ACCESSIBLE(widget),
                                   GTK_ACCESSIBLE_PROPERTY_LABEL, label, -1);
}

static GtkWidget *tab_icon_widget(int32_t view_id) {
    GdkTexture *texture = NULL;
    if (view_id > 0 && view_id < BLOUSE_MAX_VIEWS && g_views[view_id].valid) {
        texture = g_views[view_id].favicon;
    }
    GtkWidget *image;
    if (texture) {
        image = gtk_image_new_from_paintable(GDK_PAINTABLE(texture));
    } else {
        image = gtk_image_new_from_icon_name("web-browser-symbolic");
    }
    gtk_image_set_pixel_size(GTK_IMAGE(image), 16);
    gtk_widget_set_valign(image, GTK_ALIGN_CENTER);
    gtk_widget_add_css_class(image, "blouse-tab-icon");
    return image;
}

#define SIDEBAR_ANIM_MS 220u

/// Expands or collapses the label/close title group on every tab row.
/// Row geometry stays constant: only the revealer's horizontal size animates,
/// so icons never move vertically and the title never ellipsizes to "...".
static void set_tab_revealers(gboolean expanded, guint duration) {
    if (!g_tab_list) return;
    for (GtkWidget *row = gtk_widget_get_first_child(GTK_WIDGET(g_tab_list));
         row != NULL; row = gtk_widget_get_next_sibling(row)) {
        GtkWidget *revealer = g_object_get_data(G_OBJECT(row), "blouse-revealer");
        if (revealer && GTK_IS_REVEALER(revealer)) {
            gtk_revealer_set_transition_duration(GTK_REVEALER(revealer), duration);
            gtk_revealer_set_reveal_child(GTK_REVEALER(revealer), expanded);
        }
    }
}

/// Rebuilds the vertical tab rows from stored titles/ids and current favicons.
/// Called when tab structure, selection or favicons change; sidebar mode changes
/// animate the existing revealers instead of rebuilding rows.
static void rebuild_tab_rows(void) {
    if (!g_tab_list) return;
    g_updating_tabs = TRUE;
    clear_tab_rows();
    GtkListBoxRow *active_row = NULL;
    for (int i = 0; i < g_tab_count; i++) {
        const char *title = (g_tab_titles && g_tab_titles[i] && g_tab_titles[i][0])
            ? g_tab_titles[i] : "New Tab";
        GtkWidget *row = gtk_list_box_row_new();
        gtk_widget_add_css_class(row, "blouse-tab-row");
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
        gtk_widget_set_tooltip_text(row, title);

        GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        gtk_widget_add_css_class(box, "blouse-tab");
        GtkWidget *icon = tab_icon_widget(g_tab_ids[i]);

        // Title + close button live in a revealer so collapsing to the icon
        // rail shrinks/clips them smoothly instead of hiding widgets or
        // ellipsizing the title to "...".
        GtkWidget *revealer = gtk_revealer_new();
        gtk_revealer_set_transition_type(GTK_REVEALER(revealer),
                                         GTK_REVEALER_TRANSITION_TYPE_SLIDE_RIGHT);
        gtk_revealer_set_transition_duration(GTK_REVEALER(revealer), 0u);
        gtk_revealer_set_reveal_child(GTK_REVEALER(revealer), !g_compact_tabs);
        gtk_widget_set_hexpand(revealer, TRUE);
        gtk_widget_set_halign(revealer, GTK_ALIGN_FILL);
        GtkWidget *rest = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        gtk_widget_set_hexpand(rest, TRUE);
        GtkWidget *label = gtk_label_new(title);
        gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
        gtk_label_set_xalign(GTK_LABEL(label), 0.0f);
        gtk_widget_set_hexpand(label, TRUE);
        gtk_widget_add_css_class(label, "blouse-tab-title");
        GtkWidget *close = gtk_button_new_from_icon_name("window-close-symbolic");
        gtk_widget_add_css_class(close, "blouse-tab-close");
        gtk_widget_set_tooltip_text(close, "Close tab");
        set_accessible_label(close, "Close tab");
        gtk_widget_set_valign(close, GTK_ALIGN_CENTER);
        g_signal_connect(close, "clicked", G_CALLBACK(on_tab_close_clicked),
                         GINT_TO_POINTER(i));
        gtk_box_append(GTK_BOX(rest), label);
        gtk_box_append(GTK_BOX(rest), close);
        gtk_revealer_set_child(GTK_REVEALER(revealer), rest);
        g_object_set_data(G_OBJECT(row), "blouse-revealer", revealer);

        gtk_box_append(GTK_BOX(box), icon);
        gtk_box_append(GTK_BOX(box), revealer);
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), box);
        gtk_list_box_append(g_tab_list, row);
        if (i == g_tab_active) active_row = GTK_LIST_BOX_ROW(row);
    }
    if (active_row) {
        gtk_list_box_select_row(g_tab_list, active_row);
    }
    g_updating_tabs = FALSE;
}

void blouse_set_tabs(int32_t active, const uint8_t *titles, size_t titles_len,
                     int32_t count, const int32_t *ids, size_t ids_len) {
    blouse_trace("set_tabs enter");
    if (!g_tab_list) return;
    char *joined = dup_bytes(titles, titles_len);
    char **parts = g_strsplit(joined, "\n", -1);
    int parts_len = (int)g_strv_length(parts);
    if (count < 0) count = 0;
    if (count > 64) count = 64;
    if (g_tab_titles) g_strfreev(g_tab_titles);
    g_tab_titles = g_new0(char *, (gsize)count + 1);
    for (int i = 0; i < count; i++) {
        if (i < parts_len && parts[i] && parts[i][0]) {
            g_tab_titles[i] = g_strdup(parts[i]);
        } else {
            g_tab_titles[i] = g_strdup("New Tab");
        }
        g_tab_ids[i] = (ids && (size_t)i < ids_len) ? ids[i] : 0;
    }
    g_tab_count = count;
    g_tab_active = active < 0 ? 0 : active;
    g_strfreev(parts);
    g_free(joined);
    rebuild_tab_rows();
    blouse_trace("set_tabs done");
}

/* ------------------------------------------------------------------ */
/* Window and widgets                                                  */
/* ------------------------------------------------------------------ */

static gboolean on_close_request(GtkWindow *window, gpointer data) {
    (void)window;
    (void)data;
    enqueue_event(BLOUSE_EV_QUIT_REQUEST, 0, 0, 0, NULL);
    return TRUE; /* Blood decides when the app actually quits. */
}

static gboolean on_key_pressed(GtkEventControllerKey *controller, guint keyval,
                               guint keycode, GdkModifierType state,
                               gpointer data) {
    (void)controller;
    (void)keycode;
    (void)data;
    if (g_input_mode == BLOUSE_MODE_PASSTHROUGH ||
        g_input_mode == BLOUSE_MODE_HINT) {
        return FALSE;
    }
    if (g_input_mode == BLOUSE_MODE_INSERT) {
        if (keyval == GDK_KEY_Escape &&
            (state & (GDK_CONTROL_MASK | GDK_ALT_MASK | GDK_SUPER_MASK)) == 0) {
            enqueue_key(keyval, state);
            return TRUE;
        }
        return FALSE;
    }
    enqueue_key(keyval, state);
    return TRUE;
}

static void on_dark_changed(GObject *object, GParamSpec *pspec, gpointer data) {
    (void)pspec;
    (void)data;
    AdwStyleManager *sm = ADW_STYLE_MANAGER(object);
    if (g_panel) gtk_widget_queue_draw(g_panel);
    if (g_window) gtk_widget_queue_draw(GTK_WIDGET(g_window));
    enqueue_event(BLOUSE_EV_SYSTEM_THEME, adw_style_manager_get_dark(sm) ? 1 : 0,
                  0, 0, NULL);
}

/* ------------------------------------------------------------------ */
/* WebKit views                                                        */
/* ------------------------------------------------------------------ */

static ViewSlot *slot_by_id(int32_t id) {
    if (id <= 0 || id >= BLOUSE_MAX_VIEWS) return NULL;
    if (!g_views[id].valid || !g_views[id].view) return NULL;
    return &g_views[id];
}

static void on_load_changed(WebKitWebView *view, WebKitLoadEvent load_event,
                            gpointer data) {
    (void)view;
    int32_t id = GPOINTER_TO_INT(data);
    if (load_event == WEBKIT_LOAD_STARTED) {
        ViewSlot *slot = slot_by_id(id);
        if (slot) slot->last_progress = -1;
    }
    enqueue_event(BLOUSE_EV_LOAD_CHANGED, id, (int64_t)load_event, 0, NULL);
}

static gboolean on_load_failed(WebKitWebView *view, WebKitLoadEvent load_event,
                               const gchar *failing_uri, GError *error,
                               gpointer data) {
    (void)view;
    (void)load_event;
    (void)failing_uri;
    int32_t id = GPOINTER_TO_INT(data);
    if (g_error_matches(error, WEBKIT_NETWORK_ERROR,
                        WEBKIT_NETWORK_ERROR_CANCELLED)) {
        return FALSE;
    }
    enqueue_event(BLOUSE_EV_LOAD_FAILED, id, (int64_t)error->code, 0,
                  error->message);
    return FALSE; /* Let WebKit show its stock error page. */
}

static void on_title_changed(GObject *object, GParamSpec *pspec, gpointer data) {
    (void)pspec;
    int32_t id = GPOINTER_TO_INT(data);
    const char *title = webkit_web_view_get_title(WEBKIT_WEB_VIEW(object));
    enqueue_event(BLOUSE_EV_TITLE, id, 0, 0, title ? title : "");
}

static void on_uri_changed(GObject *object, GParamSpec *pspec, gpointer data) {
    (void)pspec;
    int32_t id = GPOINTER_TO_INT(data);
    const char *uri = webkit_web_view_get_uri(WEBKIT_WEB_VIEW(object));
    enqueue_event(BLOUSE_EV_URI, id, 0, 0, uri ? uri : "");
}

static void on_progress_changed(GObject *object, GParamSpec *pspec,
                                gpointer data) {
    (void)pspec;
    int32_t id = GPOINTER_TO_INT(data);
    ViewSlot *slot = slot_by_id(id);
    if (!slot) return;
    double progress = webkit_web_view_get_estimated_load_progress(WEBKIT_WEB_VIEW(object));
    int pct = (int)(progress * 100.0 + 0.5);
    if (pct == slot->last_progress) return;
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    slot->last_progress = pct;
    enqueue_event(BLOUSE_EV_PROGRESS, id, pct, 0, NULL);
}

static GtkWidget *on_view_create(WebKitWebView *view, WebKitNavigationAction *action,
                                 gpointer data) {
    (void)view;
    int32_t id = GPOINTER_TO_INT(data);
    WebKitURIRequest *request = webkit_navigation_action_get_request(action);
    const char *uri = request ? webkit_uri_request_get_uri(request) : "";
    enqueue_event(BLOUSE_EV_NEW_WINDOW, id, 0, 0, uri ? uri : "");
    return NULL;
}

static void on_script_message(WebKitUserContentManager *manager, JSCValue *value,
                              gpointer data) {
    (void)manager;
    int32_t id = GPOINTER_TO_INT(data);
    char *text = jsc_value_to_string(value);
    enqueue_event(BLOUSE_EV_PAGE_MESSAGE, id, 0, 0, text ? text : "");
    g_free(text);
}

static void on_process_terminated(WebKitWebView *view,
                                  WebKitWebProcessTerminationReason reason,
                                  gpointer data) {
    (void)view;
    int32_t id = GPOINTER_TO_INT(data);
    enqueue_event(BLOUSE_EV_PROCESS_CRASH, id, (int64_t)reason, 0, NULL);
}

static void on_favicon_changed(GObject *object, GParamSpec *pspec, gpointer data) {
    (void)pspec;
    int32_t id = GPOINTER_TO_INT(data);
    ViewSlot *slot = slot_by_id(id);
    if (!slot) return;
    if (slot->favicon) {
        g_object_unref(slot->favicon);
        slot->favicon = NULL;
    }
    cairo_surface_t *surface = webkit_web_view_get_favicon(WEBKIT_WEB_VIEW(object));
    if (surface && cairo_surface_get_type(surface) == CAIRO_SURFACE_TYPE_IMAGE) {
        int w = cairo_image_surface_get_width(surface);
        int h = cairo_image_surface_get_height(surface);
        if (w > 0 && h > 0) {
            GdkPixbuf *pixbuf = gdk_pixbuf_get_from_surface(surface, 0, 0, w, h);
            if (pixbuf) {
                slot->favicon = gdk_texture_new_for_pixbuf(pixbuf);
                g_object_unref(pixbuf);
            }
        }
    }
    rebuild_tab_rows();
}

static void on_found_text(WebKitFindController *controller, guint match_count,
                          gpointer data) {
    (void)controller;
    int32_t id = GPOINTER_TO_INT(data);
    enqueue_event(BLOUSE_EV_FIND_RESULT, id, (int64_t)match_count, 1, NULL);
}

static void on_failed_to_find(WebKitFindController *controller, gpointer data) {
    (void)controller;
    int32_t id = GPOINTER_TO_INT(data);
    enqueue_event(BLOUSE_EV_FIND_RESULT, id, 0, 0, NULL);
}

static void on_download_finished(WebKitDownload *download, gpointer data) {
    (void)data;
    const char *path = webkit_download_get_destination(download);
    enqueue_event(BLOUSE_EV_DOWNLOAD_FINISHED, 1, 0, 0, path ? path : "");
}

static void on_download_failed(WebKitDownload *download, GError *error,
                               gpointer data) {
    (void)download;
    (void)data;
    enqueue_event(BLOUSE_EV_DOWNLOAD_FINISHED, 0, (int64_t)(error ? error->code : 0),
                  0, error ? error->message : "download failed");
}

static gboolean path_exists(const char *path) {
    return g_file_test(path, G_FILE_TEST_EXISTS);
}

static void on_download_started(WebKitNetworkSession *session,
                                WebKitDownload *download, gpointer data) {
    (void)session;
    (void)data;
    const char *dir = g_get_user_special_dir(G_USER_DIRECTORY_DOWNLOAD);
    if (!dir || !*dir) dir = g_get_home_dir();
    g_mkdir_with_parents(dir, 0700);
    WebKitURIResponse *response = webkit_download_get_response(download);
    const char *suggested = response ? webkit_uri_response_get_suggested_filename(response) : NULL;
    if (!suggested || !*suggested) suggested = "download";
    char *base = g_path_get_basename(suggested);
    char *path = g_build_filename(dir, base, NULL);
    for (int n = 1; path_exists(path) && n < 10000; n++) {
        g_free(path);
        char *name = g_strdup_printf("%s-%d", base, n);
        path = g_build_filename(dir, name, NULL);
        g_free(name);
    }
    webkit_download_set_allow_overwrite(download, FALSE);
    webkit_download_set_destination(download, path);
    g_signal_connect(download, "finished", G_CALLBACK(on_download_finished), NULL);
    g_signal_connect(download, "failed", G_CALLBACK(on_download_failed), NULL);
    enqueue_event(BLOUSE_EV_DOWNLOAD_STARTED, 0, 0, 0, path);
    g_free(path);
    g_free(base);
}

static void ensure_download_handler(void) {
    if (g_downloads_connected) return;
    WebKitNetworkSession *session = webkit_network_session_get_default();
    if (session) {
        g_signal_connect(session, "download-started",
                         G_CALLBACK(on_download_started), NULL);
        g_downloads_connected = TRUE;
    }
}

int32_t blouse_view_new(int32_t id, const uint8_t *user_script, size_t script_len) {
    blouse_trace("view_new enter");
    if (!g_stack) return 0;
    if (id <= 0 || id >= BLOUSE_MAX_VIEWS) return 0;
    if (g_views[id].valid) return 0;
    ensure_download_handler();

    WebKitWebView *view = WEBKIT_WEB_VIEW(webkit_web_view_new());
    GtkWidget *widget = GTK_WIDGET(view);
    gtk_widget_set_hexpand(widget, TRUE);
    gtk_widget_set_vexpand(widget, TRUE);

    WebKitSettings *settings = webkit_web_view_get_settings(view);
    webkit_settings_set_hardware_acceleration_policy(
        settings, WEBKIT_HARDWARE_ACCELERATION_POLICY_ALWAYS);
    webkit_settings_set_enable_smooth_scrolling(settings, TRUE);

    WebKitUserContentManager *ucm = webkit_web_view_get_user_content_manager(view);
    g_signal_connect(ucm, "script-message-received::blouse",
                     G_CALLBACK(on_script_message), GINT_TO_POINTER(id));
    webkit_user_content_manager_register_script_message_handler(ucm, "blouse",
                                                                 "blouse");
    if (user_script && script_len > 0) {
        char *script = dup_bytes(user_script, script_len);
        WebKitUserScript *us = webkit_user_script_new_for_world(
            script, WEBKIT_USER_CONTENT_INJECT_TOP_FRAME,
            WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START, "blouse", NULL, NULL);
        webkit_user_content_manager_add_script(ucm, us);
        webkit_user_script_unref(us);
        g_free(script);
    }

    g_signal_connect(view, "load-changed", G_CALLBACK(on_load_changed),
                     GINT_TO_POINTER(id));
    g_signal_connect(view, "load-failed", G_CALLBACK(on_load_failed),
                     GINT_TO_POINTER(id));
    g_signal_connect(view, "notify::title", G_CALLBACK(on_title_changed),
                     GINT_TO_POINTER(id));
    g_signal_connect(view, "notify::uri", G_CALLBACK(on_uri_changed),
                     GINT_TO_POINTER(id));
    g_signal_connect(view, "notify::estimated-load-progress",
                     G_CALLBACK(on_progress_changed), GINT_TO_POINTER(id));
    g_signal_connect(view, "notify::favicon",
                     G_CALLBACK(on_favicon_changed), GINT_TO_POINTER(id));
    g_signal_connect(view, "create", G_CALLBACK(on_view_create),
                     GINT_TO_POINTER(id));
    g_signal_connect(view, "web-process-terminated",
                     G_CALLBACK(on_process_terminated), GINT_TO_POINTER(id));

    WebKitFindController *find = webkit_web_view_get_find_controller(view);
    if (find) {
        g_signal_connect(find, "found-text", G_CALLBACK(on_found_text),
                         GINT_TO_POINTER(id));
        g_signal_connect(find, "failed-to-find-text",
                         G_CALLBACK(on_failed_to_find), GINT_TO_POINTER(id));
    }

    char name[32];
    snprintf(name, sizeof(name), "view-%d", id);
    gtk_stack_add_named(g_stack, widget, name);

    ViewSlot *slot = &g_views[id];
    slot->id = id;
    slot->view = view;
    slot->find = find;
    slot->favicon = NULL;
    slot->valid = TRUE;
    slot->last_progress = -1;
    blouse_trace("view_new done");
    return 1;
}

void blouse_view_close(int32_t id) {
    ViewSlot *slot = slot_by_id(id);
    if (!slot) return;
    WebKitWebView *view = slot->view;
    slot->valid = FALSE;
    slot->view = NULL;
    slot->find = NULL;
    if (slot->favicon) {
        g_object_unref(slot->favicon);
        slot->favicon = NULL;
    }
    if (g_stack) gtk_stack_remove(g_stack, GTK_WIDGET(view));
    if (g_current_view == id) g_current_view = 0;
}

void blouse_view_show(int32_t id) {
    ViewSlot *slot = slot_by_id(id);
    if (!slot || !g_stack) return;
    char name[32];
    snprintf(name, sizeof(name), "view-%d", id);
    GtkWidget *child = gtk_stack_get_child_by_name(g_stack, name);
    if (child) {
        gtk_stack_set_visible_child(g_stack, child);
        g_current_view = id;
    }
}

void blouse_view_load(int32_t id, const uint8_t *uri, size_t uri_len) {
    ViewSlot *slot = slot_by_id(id);
    if (!slot) return;
    char *u = dup_bytes(uri, uri_len);
    blouse_trace("view_load enter");
    webkit_web_view_load_uri(slot->view, u);
    blouse_trace("view_load done");
    g_free(u);
}

void blouse_view_back(int32_t id) {
    ViewSlot *slot = slot_by_id(id);
    if (slot) webkit_web_view_go_back(slot->view);
}

void blouse_view_forward(int32_t id) {
    ViewSlot *slot = slot_by_id(id);
    if (slot) webkit_web_view_go_forward(slot->view);
}

void blouse_view_reload(int32_t id) {
    ViewSlot *slot = slot_by_id(id);
    if (slot) webkit_web_view_reload(slot->view);
}

void blouse_view_stop(int32_t id) {
    ViewSlot *slot = slot_by_id(id);
    if (slot) webkit_web_view_stop_loading(slot->view);
}

void blouse_view_focus(int32_t id) {
    ViewSlot *slot = slot_by_id(id);
    if (slot) gtk_widget_grab_focus(GTK_WIDGET(slot->view));
}

void blouse_view_eval(int32_t id, const uint8_t *js, size_t js_len) {
    ViewSlot *slot = slot_by_id(id);
    if (!slot) return;
    char *script = dup_bytes(js, js_len);
    webkit_web_view_evaluate_javascript(slot->view, script, (gssize)js_len,
                                        "blouse", NULL, NULL, NULL, NULL);
    g_free(script);
}

void blouse_view_find(int32_t id, const uint8_t *text, size_t text_len,
                      int32_t forward, int32_t again) {
    ViewSlot *slot = slot_by_id(id);
    if (!slot || !slot->find) return;
    if (again) {
        if (forward) {
            webkit_find_controller_search_next(slot->find);
        } else {
            webkit_find_controller_search_previous(slot->find);
        }
        return;
    }
    char *needle = dup_bytes(text, text_len);
    webkit_find_controller_search(
        slot->find, needle,
        WEBKIT_FIND_OPTIONS_CASE_INSENSITIVE | WEBKIT_FIND_OPTIONS_WRAP_AROUND,
        G_MAXUINT);
    g_free(needle);
}

void blouse_view_find_stop(int32_t id) {
    ViewSlot *slot = slot_by_id(id);
    if (slot && slot->find) webkit_find_controller_search_finish(slot->find);
}

void blouse_view_zoom(int32_t id, double factor) {
    ViewSlot *slot = slot_by_id(id);
    if (!slot) return;
    double current = webkit_web_view_get_zoom_level(slot->view);
    double next = current * factor;
    if (next < 0.25) next = 0.25;
    if (next > 5.0) next = 5.0;
    webkit_web_view_set_zoom_level(slot->view, next);
}

/* ------------------------------------------------------------------ */
/* Clipboard                                                           */
/* ------------------------------------------------------------------ */

static void clipboard_read_cb(GObject *source, GAsyncResult *result, gpointer data) {
    (void)data;
    GError *error = NULL;
    char *text = gdk_clipboard_read_text_finish(GDK_CLIPBOARD(source), result, &error);
    if (text) {
        enqueue_event(BLOUSE_EV_CLIPBOARD_TEXT, 0, 0, 0, text);
        g_free(text);
    }
    if (error) g_error_free(error);
}

void blouse_clipboard_set(const uint8_t *text, size_t len) {
    if (!g_window) return;
    char *s = dup_bytes(text, len);
    GdkClipboard *cb = gdk_display_get_clipboard(gtk_widget_get_display(GTK_WIDGET(g_window)));
    gdk_clipboard_set_text(cb, s);
    g_free(s);
}

void blouse_clipboard_get(void) {
    if (!g_window) return;
    GdkClipboard *cb = gdk_display_get_clipboard(gtk_widget_get_display(GTK_WIDGET(g_window)));
    gdk_clipboard_read_text_async(cb, NULL, clipboard_read_cb, NULL);
}

/* ------------------------------------------------------------------ */
/* Chrome setters                                                      */
/* ------------------------------------------------------------------ */

void blouse_set_palette(const uint32_t *colors, size_t len) {
    blouse_trace("set_palette enter");
    if (!colors || len < 16) return;
    for (int i = 0; i < 16; i++) g_palette[i] = colors[i] & 0xffffffu;
    g_palette_set = TRUE;
    apply_css();
    if (g_panel) gtk_widget_queue_draw(g_panel);
}

void blouse_set_font(const uint8_t *font, size_t len) {
    blouse_trace("set_font enter");
    char *name = dup_bytes(font, len);
    if (g_font_desc) pango_font_description_free(g_font_desc);
    g_font_desc = pango_font_description_from_string(name[0] ? name : "monospace 11");
    g_free(name);
    if (g_panel) {
        g_line_height = compute_line_height();
        update_panel_height();
    }
    blouse_trace("set_font done");
}

void blouse_set_mode(int32_t mode) {
    g_input_mode = mode;
}

void blouse_set_panel(const uint8_t *text, size_t text_len,
                      const uint8_t *styles, size_t styles_len,
                      int32_t cursor_on) {
    if (!g_panel) return;
    char *joined = dup_bytes(text, text_len);
    char **parts = g_strsplit(joined, "\n", -1);
    int count = (int)g_strv_length(parts);
    if (count < 1) count = 1;
    free_panel_lines();
    g_lines = g_ptr_array_new_with_free_func(g_free);
    for (int i = 0; i < count; i++) {
        PanelLine *line = g_new0(PanelLine, 1);
        line->text = g_strdup(parts[i]);
        line->style = (styles && (size_t)i < styles_len) ? (int)styles[i] : ROW_STYLE_STATUS;
        g_ptr_array_add(g_lines, line);
    }
    g_cursor_on = cursor_on != 0;
    g_strfreev(parts);
    g_free(joined);
    update_panel_height();
}

void blouse_set_title(const uint8_t *title, size_t len) {
    char *t = dup_bytes(title, len);
    if (g_window_title) adw_window_title_set_title(g_window_title, t);
    if (g_window) gtk_window_set_title(g_window, t);
    g_free(t);
}

/// Applies the settled visual state for the current sidebar mode.
static void sidebar_apply_visuals(void) {
    if (!g_split) return;
    if (g_sidebar_mode == 2) {
        g_compact_tabs = TRUE;
        if (g_sidebar) gtk_widget_add_css_class(g_sidebar, "blouse-sidebar-compact");
        adw_overlay_split_view_set_min_sidebar_width(g_split, 56.0);
        adw_overlay_split_view_set_max_sidebar_width(g_split, 56.0);
    } else if (g_sidebar_mode == 1) {
        g_compact_tabs = FALSE;
        if (g_sidebar) gtk_widget_remove_css_class(g_sidebar, "blouse-sidebar-compact");
        adw_overlay_split_view_set_min_sidebar_width(g_split, g_sidebar_expanded_width);
        adw_overlay_split_view_set_max_sidebar_width(g_split, g_sidebar_expanded_width);
    }
    set_tab_revealers(!g_compact_tabs, 0u);
}

static void sidebar_width_anim_cb(double value, gpointer data) {
    (void)data;
    if (!g_split) return;
    if (value < 8.0) value = 8.0;
    adw_overlay_split_view_set_min_sidebar_width(g_split, value);
    adw_overlay_split_view_set_max_sidebar_width(g_split, value);
}

static void sidebar_anim_state_cb(GObject *object, GParamSpec *pspec, gpointer data) {
    (void)pspec;
    (void)data;
    if (adw_animation_get_state(ADW_ANIMATION(object)) == ADW_ANIMATION_FINISHED &&
        g_sidebar_animating) {
        g_sidebar_animating = FALSE;
        sidebar_apply_visuals();
    }
}

static void sidebar_cancel_anim(void) {
    if (g_sidebar_anim) {
        g_signal_handlers_disconnect_by_func(g_sidebar_anim,
                                             G_CALLBACK(sidebar_anim_state_cb), NULL);
        adw_animation_reset(g_sidebar_anim);
        g_clear_object(&g_sidebar_anim);
    }
    g_sidebar_animating = FALSE;
}

static void sidebar_start_anim(double target) {
    if (!g_split || !g_sidebar) return;
    sidebar_cancel_anim();
    double from = (double)gtk_widget_get_width(g_sidebar);
    if (from < 8.0) from = target;
    AdwAnimationTarget *anim_target =
        adw_callback_animation_target_new(sidebar_width_anim_cb, NULL, NULL);
    AdwAnimation *anim = adw_timed_animation_new(
        g_sidebar, from, target, 220u, anim_target);
    adw_timed_animation_set_easing(ADW_TIMED_ANIMATION(anim), ADW_EASE_OUT_CUBIC);
    g_signal_connect(anim, "notify::state", G_CALLBACK(sidebar_anim_state_cb), NULL);
    g_sidebar_anim = anim;
    g_sidebar_animating = TRUE;
    adw_animation_play(anim);
}

void blouse_sidebar_set(int32_t mode) {
    if (!g_split) return;
    if (mode < 0 || mode > 2) mode = 1;
    int32_t old = g_sidebar_mode;
    if (mode == old) {
        if (!g_sidebar_animating) {
            if (mode != 0) adw_overlay_split_view_set_show_sidebar(g_split, TRUE);
            sidebar_apply_visuals();
        }
        return;
    }
    if (old == 1 && !g_sidebar_animating && g_sidebar) {
        int w = gtk_widget_get_width(g_sidebar);
        if (w >= 150) g_sidebar_expanded_width = (double)w;
    }
    if (mode == 0) {
        sidebar_cancel_anim();
        g_sidebar_mode = 0;
        adw_overlay_split_view_set_show_sidebar(g_split, FALSE);
        return;
    }
    if (old == 0) {
        // Restoring from hidden is immediate; no width to animate from.
        sidebar_cancel_anim();
        g_sidebar_mode = mode;
        adw_overlay_split_view_set_show_sidebar(g_split, TRUE);
        sidebar_apply_visuals();
        return;
    }
    // Expanded <-> icons-only: animate rail width and the title revealers
    // together over the same duration. Row padding/min-height never change,
    // so rows cannot grow, jump, or ellipsize their labels to "...".
    g_sidebar_mode = mode;
    g_compact_tabs = (mode == 2);
    set_tab_revealers(!g_compact_tabs, SIDEBAR_ANIM_MS);
    double target = (mode == 2) ? 56.0 : g_sidebar_expanded_width;
    sidebar_start_anim(target);
}

int32_t blouse_sidebar_get(void) {
    return g_sidebar_mode;
}

void blouse_set_fullscreen(int32_t enabled) {
    if (!g_window) return;
    if (enabled) gtk_window_fullscreen(g_window);
    else gtk_window_unfullscreen(g_window);
}

/* ------------------------------------------------------------------ */
/* Lifecycle and event pump                                            */
/* ------------------------------------------------------------------ */

static void build_window(GtkApplication *app) {
    blouse_trace("build_window enter");
    // Icon lookup in the user's current theme (often a large third-party
    // theme with no cache) can scan thousands of directories on first paint
    // and add seconds to startup. We only use standard symbolic icons that
    // Adwaita ships with a compiled icon-theme.cache, so pin it for Blouse.
    GtkSettings *icon_settings = gtk_settings_get_default();
    if (icon_settings) g_object_set(icon_settings, "gtk-icon-theme-name", "Adwaita", NULL);
    g_window = GTK_WINDOW(adw_application_window_new(app));
    blouse_trace("window created");
    gtk_widget_add_css_class(GTK_WIDGET(g_window), "blouse");
    gtk_window_set_title(g_window, "Blouse");
    gtk_window_set_default_size(g_window, g_start_width, g_start_height);
    g_signal_connect(g_window, "close-request", G_CALLBACK(on_close_request), NULL);

    if (!g_font_desc) g_font_desc = pango_font_description_from_string("monospace 11");

    g_header = ADW_HEADER_BAR(adw_header_bar_new());
    adw_header_bar_set_show_back_button(g_header, FALSE);

    g_sidebar_toggle = gtk_button_new_from_icon_name("sidebar-show-symbolic");
    gtk_widget_set_tooltip_text(g_sidebar_toggle, "Cycle tabs sidebar (labels, icons, hidden)");
    set_accessible_label(g_sidebar_toggle, "Cycle tabs sidebar");
    g_signal_connect(g_sidebar_toggle, "clicked", G_CALLBACK(on_sidebar_toggle_clicked), NULL);
    adw_header_bar_pack_start(g_header, g_sidebar_toggle);

    GtkWidget *new_tab = gtk_button_new_from_icon_name("tab-new-symbolic");
    gtk_widget_set_tooltip_text(new_tab, "New tab");
    set_accessible_label(new_tab, "New tab");
    g_signal_connect(new_tab, "clicked", G_CALLBACK(on_new_tab_clicked), NULL);
    adw_header_bar_pack_end(g_header, new_tab);

    g_window_title = ADW_WINDOW_TITLE(adw_window_title_new("Blouse", ""));
    adw_header_bar_set_title_widget(g_header, GTK_WIDGET(g_window_title));
    blouse_trace("header bar built");

    /* Vertical tabs sidebar. */
    GtkWidget *sidebar = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    g_sidebar = sidebar;
    gtk_widget_add_css_class(sidebar, "blouse-sidebar");
    g_tab_list = GTK_LIST_BOX(gtk_list_box_new());
    gtk_list_box_set_selection_mode(g_tab_list, GTK_SELECTION_SINGLE);
    gtk_list_box_set_activate_on_single_click(g_tab_list, TRUE);
    gtk_widget_add_css_class(GTK_WIDGET(g_tab_list), "blouse-tab-list");
    g_signal_connect(g_tab_list, "row-selected", G_CALLBACK(on_tab_row_selected), NULL);
    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER,
                                   GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), GTK_WIDGET(g_tab_list));
    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_box_append(GTK_BOX(sidebar), scroll);
    blouse_trace("sidebar built");

    g_stack = GTK_STACK(gtk_stack_new());
    gtk_stack_set_transition_type(g_stack, GTK_STACK_TRANSITION_TYPE_NONE);
    gtk_stack_set_vhomogeneous(g_stack, FALSE);
    gtk_stack_set_hhomogeneous(g_stack, FALSE);
    gtk_widget_set_hexpand(GTK_WIDGET(g_stack), TRUE);
    gtk_widget_set_vexpand(GTK_WIDGET(g_stack), TRUE);

    g_split = ADW_OVERLAY_SPLIT_VIEW(adw_overlay_split_view_new());
    adw_overlay_split_view_set_sidebar(g_split, sidebar);
    adw_overlay_split_view_set_content(g_split, GTK_WIDGET(g_stack));
    adw_overlay_split_view_set_show_sidebar(g_split, TRUE);
    adw_overlay_split_view_set_min_sidebar_width(g_split, 200.0);
    adw_overlay_split_view_set_max_sidebar_width(g_split, 260.0);
    blouse_trace("split view built");

    /* Bottom panel: custom-drawn flat Base16 rows with HIG spacing/radii. */
    g_panel = gtk_drawing_area_new();
    gtk_widget_add_css_class(g_panel, "blouse-panel");
    gtk_widget_set_hexpand(g_panel, TRUE);
    gtk_widget_set_vexpand(g_panel, FALSE);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(g_panel), panel_draw, NULL, NULL);
    g_line_height = compute_line_height();
    blouse_trace("panel built");

    g_toolbar = ADW_TOOLBAR_VIEW(adw_toolbar_view_new());
    adw_toolbar_view_add_top_bar(g_toolbar, GTK_WIDGET(g_header));
    adw_toolbar_view_add_bottom_bar(g_toolbar, g_panel);
    adw_toolbar_view_set_content(g_toolbar, GTK_WIDGET(g_split));
    adw_application_window_set_content(ADW_APPLICATION_WINDOW(g_window),
                                       GTK_WIDGET(g_toolbar));
    blouse_trace("toolbar view built");

    /* Capture-phase key handling: Blood decides whether keys reach WebKit. */
    g_key_controller = gtk_event_controller_key_new();
    gtk_event_controller_set_propagation_phase(g_key_controller, GTK_PHASE_CAPTURE);
    g_signal_connect(g_key_controller, "key-pressed", G_CALLBACK(on_key_pressed), NULL);
    gtk_widget_add_controller(GTK_WIDGET(g_window), g_key_controller);

    if (g_css) {
        gtk_style_context_add_provider_for_display(
            gdk_display_get_default(), GTK_STYLE_PROVIDER(g_css),
            GTK_STYLE_PROVIDER_PRIORITY_USER);
    }
    apply_css();
    update_panel_height();
    blouse_trace("build_window done");
}

static void on_activate(GApplication *app, gpointer data) {
    (void)data;
    if (g_window) {
        gtk_window_present(g_window);
        return;
    }
    build_window(GTK_APPLICATION(app));

    AdwStyleManager *sm = adw_style_manager_get_default();
    if (sm) {
        g_signal_connect(sm, "notify::dark", G_CALLBACK(on_dark_changed), NULL);
        g_signal_connect(sm, "notify::accent-color", G_CALLBACK(on_dark_changed), NULL);
    }
    enqueue_event(BLOUSE_EV_READY, 0, 0, 0, NULL);
}

int32_t blouse_app_start(const uint8_t *app_id, size_t app_id_len,
                         int32_t width, int32_t height) {
    blouse_trace("app_start enter");
    if (g_app) return 0;
    char *id = dup_bytes(app_id, app_id_len);
    if (!id[0]) {
        g_free(id);
        id = g_strdup("dev.blouse.Blouse");
    }
    if (width > 200) g_start_width = width;
    if (height > 200) g_start_height = height;

    g_css = gtk_css_provider_new();
    g_signal_connect(g_css, "parsing-error", G_CALLBACK(on_css_parse_error), NULL);
    blouse_trace("before adw_application_new");
    g_app = adw_application_new(id, G_APPLICATION_NON_UNIQUE);
    blouse_trace("after adw_application_new");
    g_free(id);
    g_signal_connect(g_app, "activate", G_CALLBACK(on_activate), NULL);

    GError *error = NULL;
    blouse_trace("before g_application_register");
    if (!g_application_register(G_APPLICATION(g_app), NULL, &error)) {
        if (error) {
            fprintf(stderr, "blouse: application registration failed: %s\n", error->message);
            g_error_free(error);
        }
        enqueue_event(BLOUSE_EV_QUIT_REQUEST, 0, 0, 0, NULL);
        return 0;
    }
    blouse_trace("after g_application_register");
    g_application_hold(G_APPLICATION(g_app));
    blouse_trace("before g_application_activate");
    g_application_activate(G_APPLICATION(g_app));
    blouse_trace("after g_application_activate");
    return 1;
}

int32_t blouse_next_event(BlouseEvent *out) {
    while (!g_q_head) {
        if (g_quitting || !g_app) return 0;
        g_main_context_iteration(NULL, TRUE);
        if (g_quitting && !g_q_head) return 0;
    }
    QEvent *ev = g_q_head;
    g_q_head = ev->next;
    if (!g_q_head) g_q_tail = NULL;

    g_free(g_event_text);
    g_event_text = ev->text;
    g_event_text_len = ev->text ? strlen(ev->text) : 0;
    ev->text = NULL;

    if (out) {
        out->kind = ev->kind;
        out->mods = ev->mods;
        out->keyval = ev->keyval;
        out->unicode = ev->unicode;
        out->a = ev->a;
        out->b = ev->b;
        out->c = ev->c;
    }
    g_free(ev);
    return 1;
}

uint64_t blouse_event_text_len(void) {
    return (uint64_t)g_event_text_len;
}

uint64_t blouse_event_text_copy(uint8_t *out, size_t cap) {
    if (out && cap > 0 && g_event_text && g_event_text_len > 0) {
        size_t n = g_event_text_len < cap ? g_event_text_len : cap;
        memcpy(out, g_event_text, n);
    }
    return (uint64_t)g_event_text_len;
}

void blouse_quit(void) {
    g_quitting = TRUE;
    if (g_app) g_application_quit(G_APPLICATION(g_app));
}

void blouse_present_window(void) {
    blouse_trace("present_window enter");
    if (!g_window || g_presented) return;
    g_presented = TRUE;
    gtk_window_present(g_window);
    blouse_trace("present_window done");
}

int32_t blouse_system_dark(void) {
    AdwStyleManager *sm = adw_style_manager_get_default();
    return (sm && adw_style_manager_get_dark(sm)) ? 1 : 0;
}

static gboolean wake_cb(gpointer data) {
    (void)data;
    enqueue_event(BLOUSE_EV_WAKE, 0, 0, 0, NULL);
    return G_SOURCE_REMOVE;
}

void blouse_wake(void) {
    if (!g_app) return;
    g_main_context_invoke(NULL, wake_cb, NULL);
}

/* ---- plugin worker message queues ---- */

typedef struct {
    GMutex mutex;
    GCond cond;
    GQueue requests;
    char *current;
    size_t current_len;
    gboolean closed;
    gboolean ready;
} WorkerQueue;

static WorkerQueue g_worker_q[BLOUSE_MAX_WORKERS];
static GOnce g_worker_once = G_ONCE_INIT;

static gpointer worker_queues_init(gpointer data) {
    (void)data;
    for (int i = 0; i < BLOUSE_MAX_WORKERS; i++) {
        g_mutex_init(&g_worker_q[i].mutex);
        g_cond_init(&g_worker_q[i].cond);
        g_queue_init(&g_worker_q[i].requests);
        g_worker_q[i].current = NULL;
        g_worker_q[i].current_len = 0;
        g_worker_q[i].closed = FALSE;
        g_worker_q[i].ready = TRUE;
    }
    return NULL;
}

static WorkerQueue *worker_queue(int32_t id) {
    if (id < 0 || id >= BLOUSE_MAX_WORKERS) return NULL;
    g_once(&g_worker_once, worker_queues_init, NULL);
    return &g_worker_q[id];
}

int32_t blouse_worker_send(int32_t id, const uint8_t *data, size_t len) {
    WorkerQueue *q = worker_queue(id);
    if (!q) return 0;
    char *text = dup_bytes(data, len);
    g_mutex_lock(&q->mutex);
    if (q->closed) {
        g_mutex_unlock(&q->mutex);
        g_free(text);
        return 0;
    }
    g_queue_push_tail(&q->requests, text);
    g_cond_signal(&q->cond);
    g_mutex_unlock(&q->mutex);
    return 1;
}

int64_t blouse_worker_wait(int32_t id) {
    WorkerQueue *q = worker_queue(id);
    if (!q) return -1;
    g_mutex_lock(&q->mutex);
    while (g_queue_is_empty(&q->requests) && !q->closed) {
        g_cond_wait(&q->cond, &q->mutex);
    }
    if (g_queue_is_empty(&q->requests)) {
        g_mutex_unlock(&q->mutex);
        return -1;
    }
    char *text = g_queue_pop_head(&q->requests);
    g_free(q->current);
    q->current = text;
    q->current_len = strlen(text);
    int64_t n = (int64_t)q->current_len;
    g_mutex_unlock(&q->mutex);
    return n;
}

uint64_t blouse_worker_take(int32_t id, uint8_t *out, size_t cap) {
    WorkerQueue *q = worker_queue(id);
    if (!q) return 0;
    g_mutex_lock(&q->mutex);
    size_t n = q->current_len;
    if (out && cap > 0 && q->current) {
        size_t copy = n < cap ? n : cap;
        memcpy(out, q->current, copy);
    }
    g_mutex_unlock(&q->mutex);
    return (uint64_t)n;
}

typedef struct {
    int32_t id;
    char *text;
} WorkerReply;

static gboolean worker_reply_cb(gpointer data) {
    WorkerReply *reply = data;
    enqueue_event(BLOUSE_EV_PLUGIN_RESPONSE, reply->id, 0, 0, reply->text);
    g_free(reply->text);
    g_free(reply);
    return G_SOURCE_REMOVE;
}

void blouse_worker_reply(int32_t id, const uint8_t *data, size_t len) {
    if (!g_app) return;
    WorkerReply *reply = g_new0(WorkerReply, 1);
    reply->id = id;
    reply->text = dup_bytes(data, len);
    g_main_context_invoke_full(NULL, G_PRIORITY_DEFAULT, worker_reply_cb, reply, NULL);
}

void blouse_worker_close(int32_t id) {
    WorkerQueue *q = worker_queue(id);
    if (!q) return;
    g_mutex_lock(&q->mutex);
    q->closed = TRUE;
    g_cond_broadcast(&q->cond);
    g_mutex_unlock(&q->mutex);
}
