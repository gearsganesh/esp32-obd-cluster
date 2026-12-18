// PC simulator for the OBD cluster UI.
//
//   cluster_sim                       320x240 window (2.8" CYD), demo car
//   cluster_sim --size 480x320        3.5" panel
//   cluster_sim --size 466 --round    1.75" round AMOLED
//   cluster_sim --shot out/ --at 12   headless: render every page to PNG after 12 s
//
// Mouse = touch. Drag left/right to change pages.
#include "lvgl.h"
#include "ui/ui.h"
#include "core/platform.h"
#include "core/settings.h"
#include "obd/obd.h"
#include "obd/emulator.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>
#if __has_include(<zlib.h>)
#include <zlib.h>
#define HAVE_ZLIB 1
#endif

static int W = 320, H = 240;
static bool ROUND = false;
static std::vector<uint16_t> s_fb;

static void fb_flush(lv_display_t* d, const lv_area_t* a, uint8_t* px) {
  const uint16_t* src = (const uint16_t*)px;
  int w = lv_area_get_width(a);
  for (int y = a->y1; y <= a->y2; ++y)
    memcpy(&s_fb[y * W + a->x1], src + (y - a->y1) * w, w * 2);
  lv_display_flush_ready(d);
}

#ifdef HAVE_ZLIB
static void put32(std::vector<uint8_t>& v, uint32_t x) {
  v.push_back(x >> 24); v.push_back(x >> 16); v.push_back(x >> 8); v.push_back(x);
}

static void chunk(FILE* f, const char* type, const std::vector<uint8_t>& data) {
  std::vector<uint8_t> b;
  put32(b, (uint32_t)data.size());
  b.insert(b.end(), type, type + 4);
  b.insert(b.end(), data.begin(), data.end());
  uint32_t crc = crc32(0, b.data() + 4, (uInt)(b.size() - 4));
  put32(b, crc);
  fwrite(b.data(), 1, b.size(), f);
}

// Writes the framebuffer as PNG; round panels get the area outside the circle blacked out.
static void save_png(const std::string& path) {
  std::vector<uint8_t> raw;
  raw.reserve((W * 3 + 1) * H);
  float r = W / 2.0f;
  for (int y = 0; y < H; ++y) {
    raw.push_back(0);
    for (int x = 0; x < W; ++x) {
      uint16_t p = s_fb[y * W + x];
      uint8_t R = ((p >> 11) & 0x1F) * 255 / 31, G = ((p >> 5) & 0x3F) * 255 / 63, B = (p & 0x1F) * 255 / 31;
      if (ROUND) {
        float dx = x + 0.5f - r, dy = y + 0.5f - r;
        float d = sqrtf(dx * dx + dy * dy);
        float k = d > r ? 0.f : (d > r - 1 ? r - d : 1.f);
        R *= k; G *= k; B *= k;
      }
      raw.push_back(R); raw.push_back(G); raw.push_back(B);
    }
  }
  uLongf zlen = compressBound(raw.size());
  std::vector<uint8_t> z(zlen);
  compress2(z.data(), &zlen, raw.data(), raw.size(), 9);
  z.resize(zlen);
  FILE* f = fopen(path.c_str(), "wb");
  if (!f) { perror(path.c_str()); return; }
  const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
  fwrite(sig, 1, 8, f);
  std::vector<uint8_t> ihdr;
  put32(ihdr, W); put32(ihdr, H);
  ihdr.insert(ihdr.end(), {8, 2, 0, 0, 0});
  chunk(f, "IHDR", ihdr);
  chunk(f, "IDAT", z);
  chunk(f, "IEND", {});
  fclose(f);
  printf("wrote %s\n", path.c_str());
}

#else
// No zlib: write a binary PPM instead (convert with any image tool).
static void save_png(const std::string& pngPath) {
  std::string path = pngPath.substr(0, pngPath.size() - 4) + ".ppm";
  FILE* f = fopen(path.c_str(), "wb");
  if (!f) { perror(path.c_str()); return; }
  fprintf(f, "P6\n%d %d\n255\n", W, H);
  for (int i = 0; i < W * H; ++i) {
    uint16_t p = s_fb[i];
    uint8_t rgb[3] = {(uint8_t)(((p >> 11) & 0x1F) * 255 / 31), (uint8_t)(((p >> 5) & 0x3F) * 255 / 63),
                      (uint8_t)((p & 0x1F) * 255 / 31)};
    fwrite(rgb, 1, 3, f);
  }
  fclose(f);
  printf("wrote %s\n", path.c_str());
}

#endif

static void run_for(uint32_t ms) {
  uint32_t end = plat_millis() + ms;
  while (plat_millis() < end) {
    lv_timer_handler();
    ui_update();
    plat_delay(5);
  }
}

int main(int argc, char** argv) {
  std::string shotDir;
  float at = 12.0f;
  int page = 0;
  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    if (a == "--size" && i + 1 < argc) {
      std::string s = argv[++i];
      if (sscanf(s.c_str(), "%dx%d", &W, &H) != 2) { W = H = atoi(s.c_str()); }
    } else if (a == "--round") ROUND = true;
    else if (a == "--shot" && i + 1 < argc) shotDir = argv[++i];
    else if (a == "--at" && i + 1 < argc) at = (float)atof(argv[++i]);
    else if (a == "--page" && i + 1 < argc) page = atoi(argv[++i]);
    else if (a == "--imperial") g_settings.units = UnitSystem::IMPERIAL;
  }

  lv_init();
  lv_tick_set_cb(plat_millis);

  if (!shotDir.empty()) {
    s_fb.assign(W * H, 0);
    lv_display_t* d = lv_display_create(W, H);
    lv_display_set_color_format(d, LV_COLOR_FORMAT_RGB565);
    static std::vector<uint8_t> buf;
    buf.resize(W * H * 2);
    lv_display_set_buffers(d, buf.data(), nullptr, buf.size(), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(d, fb_flush);
  } else {
#if LV_USE_SDL
    lv_display_t* d = lv_sdl_window_create(W, H);
    lv_sdl_window_set_title(d, "OBD Cluster simulator");
    lv_sdl_mouse_create();
#else
    fprintf(stderr, "headless build: use --shot <dir>\n");
    return 1;
#endif
  }

  settings_load();
  g_settings.demoMode = true;
  static EmulatedElm demo;
  obd_start(nullptr, &demo);

  UiHooks hooks;
  hooks.boardName = "PC simulator";
  ui_init(W, H, ROUND, hooks);
  ui_show_page(page);
  {
    lv_mem_monitor_t m;
    lv_mem_monitor(&m);
    printf("LVGL heap after UI build: %u bytes used (peak %u)\n", (unsigned)(m.total_size - m.free_size), (unsigned)m.max_used);
  }

  if (!shotDir.empty()) {
    run_for(2500);
    obd_request_read_dtc();
    run_for((uint32_t)(at * 1000) - 2500);
    char name[256];
    for (int p = 0; p < ui_page_count(); ++p) {
      ui_show_page(p);
      run_for(350);
      snprintf(name, sizeof(name), "%s/%dx%d%s_p%d.png", shotDir.c_str(), W, H, ROUND ? "r" : "", p);
      save_png(name);
    }
    return 0;
  }

  for (;;) {
    uint32_t idle = lv_timer_handler();
    ui_update();
    plat_delay(idle > 5 ? 5 : idle);
  }
}
