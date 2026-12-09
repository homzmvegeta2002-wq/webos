#include "screens/streamfolders.h"
#include "core/app.h"
#include "core/keys.h"
#include "core/i18n.h"
#include "core/stremio.h"
#include "core/streaming.h"
#include "ui/gfx.h"
#include "ui/text.h"
#include "ui/img.h"
#include "ui/widgets.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define PAD 48.0f
#define COLS 4
#define ROWS 6
#define SF_W 280.0f
#define SF_H 116.0f
#define GAP_X 18.0f
#define GAP_Y 16.0f
#define HEAD_H 150.0f

static struct {
  int open, inTitles, loading, focus, first;
  float focusY, enterAt;
  char slug[32], name[64], logo[512], catTitle[96];
  StreamingCategory cats[64]; int ncats;
  CatalogDef def;
  ItemList *list;
} F;

static Screen screen;
static float ease_out(float x) { float y = 1 - x; return 1 - y * y * y; }
static void close_all(void) {
  if (F.list) { itemlist_free(F.list); F.list = NULL; }
  F.open = 0; F.inTitles = 0;
  if (app_overlay == &screen) app_overlay = NULL;
}
static void on_cat(ItemList *l, int cached, void *ud) {
  (void)cached;
  if (!F.open || !F.inTitles || ud != &F) { if (l) itemlist_free(l); return; }
  if (F.list) itemlist_free(F.list); F.list = l; F.loading = 0;
}
static void open_titles(void) {
  if (F.focus < 0 || F.focus >= F.ncats) return;
  F.inTitles = 1; F.loading = 1; F.focus = 0; F.first = 0; F.focusY = 0;
  if (F.list) { itemlist_free(F.list); F.list = NULL; }
  snprintf(F.catTitle, sizeof F.catTitle, "%s Â· %s", F.name, F.cats[F.focus].name);
  if (!streaming_category_def(F.slug, &F.cats[F.focus], &F.def)) { F.loading = 0; return; }
  sb_catalog(&F.def, on_cat, &F);
}

static void enter(const void *p) {
  const char *slug = p; if (!slug || !*slug) return;
  close_all(); memset(&F, 0, sizeof F); snprintf(F.slug, sizeof F.slug, "%s", slug);
  for (int i = 0; i < streaming_service_count(); i++) if (!strcmp(streaming_service_slug(i), slug)) {
    snprintf(F.name, sizeof F.name, "%s", streaming_service_name(i)); snprintf(F.logo, sizeof F.logo, "%s", streaming_service_logo(i)); break; }
  F.ncats = streaming_categories(slug, F.cats, 64); F.open = 1; F.enterAt = app_now();
  app_overlay = &screen;
}
static void leave(void) { close_all(); }
static int key(int k) {
  if (!F.open) return 1;
  if (k == K_BACK) {
    if (F.inTitles) { if (F.list) { itemlist_free(F.list); F.list = NULL; } F.inTitles = 0; F.loading = 0; F.focus = 0; F.focusY = 0; return 1; }
    close_all(); return 1;
  }
  if (F.inTitles) {
    int n = F.list ? F.list->n : 0;
    if (k == K_UP && F.focus > 0) F.focus--;
    else if (k == K_DOWN && F.focus < n - 1) F.focus++;
    return 1;
  }
  if (k == K_UP) F.focus -= COLS; else if (k == K_DOWN) F.focus += COLS; else if (k == K_LEFT) F.focus--; else if (k == K_RIGHT) F.focus++;
  else if (k == K_OK) { open_titles(); return 1; }
  if (F.focus < 0) F.focus = 0; if (F.focus >= F.ncats) F.focus = F.ncats - 1; if (F.focus < 0) F.focus = 0;
  return 1;
}
static void tick(float dt) {
  float want = (float)F.focus; F.focusY += (want - F.focusY) * (1 - expf(-dt * 12));
  int visibleRow = F.inTitles ? F.focus / 1 : F.focus / COLS;
  if (F.inTitles) F.first = F.focus > 7 ? F.focus - 7 : 0;
  else { int maxFirst = F.ncats > COLS * ROWS ? F.ncats - COLS * ROWS : 0; int wantFirst = visibleRow > ROWS - 1 ? visibleRow - (ROWS - 1) : 0; if (wantFirst > maxFirst) wantFirst = maxFirst; F.first = wantFirst; }
}
static const Item *focused(void) { return NULL; }
static int origin(float *x, float *y) {
  if (!F.inTitles) { int i = F.focus - F.first; int col = i % COLS, row = i / COLS; *x = PAD + col * (SF_W + GAP_X) + SF_W / 2; *y = HEAD_H + row * (SF_H + GAP_Y) + SF_H / 2; }
  else { *x = PAD + 200; *y = HEAD_H + (F.focus - F.first) * 160 + 60; }
  return 1;
}

static void draw_logo(float x, float y, float w, float h) {
  if (!F.logo[0]) return; float asp = 0; GLuint t = img_get(F.logo, (int)w, (int)h, &asp);
  if (!t || asp <= 0) { text_draw(F.name, x + w / 2, y + h / 2 - text_line_height(28) / 2, 28, 700, WHITE_A(230), 0, w, ALIGN_CENTER); return; }
  float u0, v0, u1, v1; img_cover_uv(asp, w / h, 1, &u0, &v0, &u1, &v1);
  gfx_alpha_tex_uv(t, x, y, w, h, WHITE_A(255), u0, v0, u1, v1);
}
static void draw_header(void) {
  float k = ease_out(fminf(1, (float)(app_now() - F.enterAt) / 0.35f));
  gfx_opacity_push(k);
  draw_logo(PAD, 34, 150, 70);
  text_draw(F.name, PAD + 172, 46, 40, 700, WHITE_A(255), -0.5f, 0, ALIGN_LEFT);
  text_draw(F.inTitles ? F.catTitle : T("Catalogs"), PAD, 112, 24, 500, WHITE_A(180), 0, 0, ALIGN_LEFT);
  const char *hint = F.inTitles ? T("Back: list") : T("OK: open catalog");
  float hw = text_width(hint, 20, 500, 0); key_hint(SB_W - PAD - hw - 60, 56, K_BACK, hint, WHITE_A(170), 0);
  gfx_opacity_pop();
}
static void draw_list(void) {
  float now = app_now();
  for (int idx = F.first; idx < F.ncats && idx < F.first + COLS * ROWS; idx++) {
    int i = idx - F.first, col = i % COLS, row = i / COLS; float x = PAD + col * (SF_W + GAP_X), y = HEAD_H + row * (SF_H + GAP_Y);
    int active = idx == F.focus; float floaty = sinf(now * 1.1f + col * 0.45f + row * 0.3f) * 2.2f;
    if (active) { float s = 1.04f; gfx_scale_push(s, s, x + SF_W / 2, y + SF_H / 2); }
    gfx_rrect(x, y + floaty, SF_W, SF_H, 16, active ? RGBA(37, 36, 52, 236) : RGBA(24, 23, 34, 214));
    gfx_ring(x, y + floaty, SF_W, SF_H, 16, active ? 2.5f : 1, active ? ACC : WHITE_A(30));
    text_draw(F.cats[idx].name, x + 22, y + 28 + floaty, 27, active ? 700 : 600, WHITE_A(active ? 255 : 205), -0.3f, SF_W - 44, ALIGN_LEFT);
    text_draw(F.cats[idx].type, x + 22, y + 72 + floaty, 20, 500, WHITE_A(active ? 205 : 150), 0, 0, ALIGN_LEFT);
    if (F.cats[idx].genre[0]) text_draw(F.cats[idx].genre, x + SF_W - 22, y + 72 + floaty, 19, 500, WHITE_A(130), 0, 0, ALIGN_RIGHT);
    if (active) gfx_scale_pop();
  }
}
static void draw_titles(void) {
  if (F.loading) { text_draw(T("Loadingâ€¦"), SB_W / 2, SB_H / 2, 30, 600, WHITE_A(190), 0, 0, ALIGN_CENTER); return; }
  int n = F.list ? F.list->n : 0; if (!n) { text_draw(T("No titles available"), SB_W / 2, SB_H / 2, 30, 600, WHITE_A(190), 0, 0, ALIGN_CENTER); return; }
  for (int i = F.first; i < n && i < F.first + 8; i++) {
    const Item *it = &F.list->items[i]; float y = HEAD_H + (i - F.first) * 160; int active = i == F.focus;
    if (active) { gfx_rrect(PAD - 10, y - 6, SB_W - 2 * PAD + 20, 146, 14, RGBA(40, 38, 56, 210)); gfx_ring(PAD - 10, y - 6, SB_W - 2 * PAD + 20, 146, 14, 2, WHITE_A(180)); }
    float asp = 0; GLuint t = it->poster[0] ? img_get(it->poster, 96, 144, &asp) : 0;
    if (t && asp > 0) { float a0, b0, a1, b1; img_cover_uv(asp, 96.0f / 144.0f, 1, &a0, &b0, &a1, &b1); gfx_alpha_tex_uv(t, PAD, y, 96, 144, WHITE_A(255), a0, b0, a1, b1); }
    text_draw(it->name, PAD + 118, y + 18, 28, active ? 700 : 600, WHITE_A(active ? 255 : 210), -0.3f, SB_W - 2 * PAD - 140, ALIGN_LEFT);
    text_draw(it->metaLine, PAD + 118, y + 62, 21, 500, WHITE_A(150), 0, 0, ALIGN_LEFT);
  }
}
static void draw(void) {
  if (!F.open) return;
  gfx_rrect_v(0, 0, SB_W, SB_H, 0, RGB(10, 10, 15), RGB(18, 17, 27));
  float k = ease_out(fminf(1, (float)(app_now() - F.enterAt) / 0.3f)); gfx_opacity_push(k);
  draw_header();
  if (F.inTitles) draw_titles(); else draw_list();
  gfx_opacity_pop();
}
static Screen screen = { enter, leave, key, tick, draw, focused, NULL, NULL, origin, NULL };

void streamfolders_open(const char *slug) { if (slug && *slug) enter(slug); }
