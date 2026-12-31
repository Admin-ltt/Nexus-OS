/* NEXUS UI M1: DRM/KMS (fbdev como reserva) + evdev, sem bibliotecas externas. */
#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/statvfs.h>
#include <sys/utsname.h>
#include <drm/drm.h>
#include <drm/drm_mode.h>
#include <linux/fb.h>
#include <linux/input.h>
#include "font.h"
#define W 720
#define H 480
#define BG 0x08060c
#define PURPLE 0x8b3dff
#define TXT 0xece8f4
#define DIM 0x857d96
static uint32_t cv[H][W];
static uint8_t *scr; static int sw, sh, pitch, bpp = 32;

/* ---------- vídeo ---------- */
static int drm_init(void) {
  for (int card = 0; card < 4; card++) {
    char p[32]; snprintf(p, sizeof p, "/dev/dri/card%d", card);
    int fd = open(p, O_RDWR | O_CLOEXEC); if (fd < 0) continue;
    uint32_t conn[8], crtc[8], enc[8];
    struct drm_mode_card_res r = {0};
    if (ioctl(fd, DRM_IOCTL_MODE_GETRESOURCES, &r) || !r.count_connectors) { close(fd); continue; }
    r.count_fbs = 0;
    if (r.count_connectors > 8) r.count_connectors = 8;
    if (r.count_crtcs > 8) r.count_crtcs = 8;
    if (r.count_encoders > 8) r.count_encoders = 8;
    r.connector_id_ptr = (uintptr_t)conn; r.crtc_id_ptr = (uintptr_t)crtc; r.encoder_id_ptr = (uintptr_t)enc;
    if (ioctl(fd, DRM_IOCTL_MODE_GETRESOURCES, &r)) { close(fd); continue; }
    for (int hdmi = 0; hdmi < 2; hdmi++)           /* painel interno primeiro */
      for (unsigned i = 0; i < r.count_connectors && i < 8; i++) {
        static struct drm_mode_modeinfo modes[64]; uint32_t cenc[8];
        struct drm_mode_get_connector c = {.connector_id = conn[i]};
        if (ioctl(fd, DRM_IOCTL_MODE_GETCONNECTOR, &c)) continue;
        c.count_modes = 64; c.count_encoders = 8; c.count_props = 0;
        c.modes_ptr = (uintptr_t)modes; c.encoders_ptr = (uintptr_t)cenc;
        if (ioctl(fd, DRM_IOCTL_MODE_GETCONNECTOR, &c)) continue;
        int is_hdmi = c.connector_type == DRM_MODE_CONNECTOR_HDMIA;
        if (c.connection != 1 || !c.count_modes || is_hdmi != hdmi) continue;
        uint32_t crtc_id = 0;
        for (unsigned e = 0; e < c.count_encoders && e < 8 && !crtc_id; e++) {
          struct drm_mode_get_encoder ge = {.encoder_id = cenc[e]};
          if (ioctl(fd, DRM_IOCTL_MODE_GETENCODER, &ge)) continue;
          crtc_id = ge.crtc_id;
          for (unsigned k = 0; k < r.count_crtcs && k < 8 && !crtc_id; k++)
            if (ge.possible_crtcs & (1u << k)) crtc_id = crtc[k];
        }
        struct drm_mode_create_dumb d = {.width = modes[0].hdisplay, .height = modes[0].vdisplay, .bpp = 32};
        if (!crtc_id || ioctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &d)) continue;
        struct drm_mode_fb_cmd fb = {.width = d.width, .height = d.height, .pitch = d.pitch, .bpp = 32, .depth = 24, .handle = d.handle};
        struct drm_mode_map_dumb m = {.handle = d.handle};
        if (ioctl(fd, DRM_IOCTL_MODE_ADDFB, &fb) || ioctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &m)) continue;
        scr = mmap(0, d.size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, m.offset);
        if (scr == MAP_FAILED) { scr = 0; continue; }
        struct drm_mode_crtc s = {.crtc_id = crtc_id, .fb_id = fb.fb_id, .set_connectors_ptr = (uintptr_t)&conn[i],
                                  .count_connectors = 1, .mode = modes[0], .mode_valid = 1};
        if (ioctl(fd, DRM_IOCTL_MODE_SETCRTC, &s)) { perror("SETCRTC"); scr = 0; continue; }
        sw = d.width; sh = d.height; pitch = d.pitch;
        fprintf(stderr, "DRM %s %dx%d\n", p, sw, sh); return 1;
      }
    close(fd);
  }
  return 0;
}
static int fb_init(void) {
  int fd = open("/dev/fb0", O_RDWR); struct fb_var_screeninfo v; struct fb_fix_screeninfo f;
  if (fd < 0 || ioctl(fd, FBIOGET_VSCREENINFO, &v) || ioctl(fd, FBIOGET_FSCREENINFO, &f)) return 0;
  sw = v.xres; sh = v.yres; bpp = v.bits_per_pixel; pitch = f.line_length;
  scr = mmap(0, f.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  fprintf(stderr, "fbdev %dx%d %dbpp\n", sw, sh, bpp);
  return scr != MAP_FAILED;
}
static void present(void) {
  int rot = sh > sw;
  for (int y = 0; y < sh; y++)
    for (int x = 0; x < sw; x++) {
      int u = rot ? y * W / sh : x * W / sw, v = rot ? H - 1 - x * H / sw : y * H / sh;
      uint32_t c = cv[v][u];
      if (bpp == 16) ((uint16_t *)(scr + y * pitch))[x] = ((c >> 8) & 0xf800) | ((c >> 5) & 0x7e0) | ((c >> 3) & 0x1f);
      else ((uint32_t *)(scr + y * pitch))[x] = c;
    }
}
static void rect(int x, int y, int w, int h, uint32_t c) {
  for (int j = y; j < y + h; j++)
    for (int i = x; i < x + w; i++)
      if (i >= 0 && j >= 0 && i < W && j < H) cv[j][i] = c;
}
static void text(int x, int y, int s, uint32_t c, const char *t) { /* UTF-8 (faixa Latin-1) */
  for (const unsigned char *p = (const unsigned char *)t; *p; p++) {
    int ch = *p;
    if (ch == 0xc2 && p[1]) ch = *++p;
    else if (ch == 0xc3 && p[1]) ch = *++p + 0x40;
    else if (ch >= 0x80) ch = '?';
    if (ch >= 32) for (int r = 0; r < 20; r++)
      for (int b = 0; b < 10; b++)
        if (FONT[ch - 32][r] & (1 << b)) rect(x + b * s, y + r * s, s, s, c);
    x += 10 * s;
  }
}

/* ---------- sistema ---------- */
static const char *readf(const char *p) {
  static char b[256]; b[0] = 0; FILE *f = fopen(p, "r"); if (!f) return b;
  size_t n = fread(b, 1, sizeof b - 1, f); fclose(f); b[n] = 0; b[strcspn(b, "\n")] = 0; return b;
}
static long meminfo(const char *key) {
  FILE *f = fopen("/proc/meminfo", "r"); char l[128]; long v = 0; if (!f) return 0;
  while (fgets(l, sizeof l, f)) if (!strncmp(l, key, strlen(key))) { v = atol(l + strlen(key) + 1); break; }
  fclose(f); return v / 1024;
}
static int battery(void) {
  DIR *d = opendir("/sys/class/power_supply"); struct dirent *e; int v = -1; char p[320];
  while (d && (e = readdir(d))) {
    snprintf(p, sizeof p, "/sys/class/power_supply/%s/type", e->d_name);
    if (strcmp(readf(p), "Battery")) continue;
    snprintf(p, sizeof p, "/sys/class/power_supply/%s/capacity", e->d_name);
    if (*readf(p)) v = atoi(readf(p));
  }
  if (d) closedir(d);
  return v;
}
static int backlight(int delta) {
  DIR *d = opendir("/sys/class/backlight"); struct dirent *e; char dir[300] = "", p[320];
  while (d && (e = readdir(d))) if (e->d_name[0] != '.') snprintf(dir, sizeof dir, "/sys/class/backlight/%s", e->d_name);
  if (d) closedir(d);
  if (!*dir) return -1;
  snprintf(p, sizeof p, "%s/max_brightness", dir); int max = atoi(readf(p));
  snprintf(p, sizeof p, "%s/brightness", dir); int v = atoi(readf(p));
  if (max <= 0) return -1;
  if (delta) {
    int step = max / 10 ? max / 10 : 1; v += delta * step;
    if (v < step) v = step;
    if (v > max) v = max;
    FILE *f = fopen(p, "w"); if (f) { fprintf(f, "%d", v); fclose(f); }
  }
  return v * 100 / max;
}

/* ---------- estado e telas ---------- */
enum { MENU, GAMES, SETTINGS, INFO, TERM, KEYB, OUTPUT, POWER };
enum { NONE, UP, DOWN, LEFT, RIGHT, OK, BACK, START };
static int screen, sel, scroll, kx, ky, lastcode;
static const char *MAIN[] = {"Games", "Settings", "System Information", "Terminal", "Power"};
static const char *CMDS[] = {"Escrever comando...", "dmesg | tail -n 80", "free -m", "uname -a", "cat /proc/partitions",
                             "df -h", "cat /proc/bus/input/devices", "cat /proc/modules"};
static const char *KEYS[] = {"abcdefghij", "klmnopqrst", "uvwxyz0123", "456789 -/.", "|>_*=:~&;$"};
static const char *PWR[] = {"Desligar", "Reiniciar", "Voltar"};
static char cmd[64], out[400][72]; static int nout;

static void run(const char *c) {
  FILE *f = fopen("/tmp/cmd.sh", "w"); if (!f) return;
  fprintf(f, "%s\n", c); fclose(f);
  nout = scroll = 0; screen = OUTPUT;
  f = popen("timeout 10 sh /tmp/cmd.sh 2>&1", "r"); if (!f) return;
  while (nout < 400 && fgets(out[nout], sizeof out[0], f)) { out[nout][strcspn(out[nout], "\n")] = 0; nout++; }
  pclose(f);
  if (!nout) { strcpy(out[0], "(sem saída)"); nout = 1; }
}
static void list(const char **v, int n) {
  for (int i = 0; i < n; i++) {
    int y = 110 + i * 38;
    if (i == sel) { rect(40, y - 6, 640, 34, 0x24123f); rect(40, y - 6, 6, 34, PURPLE); }
    text(60, y, 1, i == sel ? TXT : DIM, v[i]);
  }
}
static void draw(void) {
  char l[160];
  rect(0, 0, W, H, BG);
  for (int i = 0; i < 24; i++) rect(36 - i / 2, 18 + i, 2 + i, 1, PURPLE), rect(36 - (23 - i) / 2, 42 + i, 25 - i, 1, 0x5a22b0);
  text(68, 16, 2, TXT, "NEXUS"); text(178, 16, 2, PURPLE, "OS");
  text(68, 58, 1, DIM, "M1 · Beyond the familiar");
  int b = battery(); if (b >= 0) snprintf(l, sizeof l, "Bateria %d%%", b); else strcpy(l, "Bateria --");
  text(550, 20, 1, TXT, l);
  time_t t = time(0); struct tm *m = localtime(&t);
  if (m && m->tm_year >= 126) strftime(l, sizeof l, "%d/%m/%Y %H:%M", m); else strcpy(l, "data não definida");
  text(510, 48, 1, DIM, l);
  rect(32, 88, 656, 2, PURPLE);
  const char *hint = "A confirmar   B voltar";
  if (screen == MENU) list(MAIN, 5);
  else if (screen == GAMES) {
    DIR *d = opendir("/data/games"); struct dirent *e; int n = 0;
    while (d && (e = readdir(d))) if (e->d_name[0] != '.' && n < 8) { snprintf(l, sizeof l, "%.60s", e->d_name); text(60, 110 + n++ * 32, 1, TXT, l); }
    if (d) closedir(d);
    if (!n) { text(60, 130, 1, TXT, "Nenhum jogo ainda."); text(60, 165, 1, DIM, "Pasta games/ do cartão. Execução chega na M2."); }
  } else if (screen == SETTINGS) {
    int v = backlight(0); if (v >= 0) snprintf(l, sizeof l, "Brilho: < %d%% >", v); else strcpy(l, "Brilho: controle não encontrado");
    text(60, 130, 1, TXT, l); hint = "Esquerda/direita ajusta   B voltar";
  } else if (screen == INFO) {
    struct utsname u; uname(&u); struct statvfs s = {0}; statvfs("/data", &s);
    const char *model = readf("/proc/device-tree/model");
    snprintf(l, sizeof l, "Modelo: %.50s", *model ? model : "?"); text(50, 108, 1, TXT, l);
    snprintf(l, sizeof l, "CPU: %ld núcleos  %s", sysconf(_SC_NPROCESSORS_ONLN), u.machine); text(50, 142, 1, TXT, l);
    snprintf(l, sizeof l, "RAM: %ld MiB (livre %ld MiB)", meminfo("MemTotal"), meminfo("MemAvailable")); text(50, 176, 1, TXT, l);
    snprintf(l, sizeof l, "Kernel: %.50s", u.release); text(50, 210, 1, TXT, l);
    snprintf(l, sizeof l, "Cartão: %llu MiB livres", (unsigned long long)s.f_bavail * s.f_frsize >> 20); text(50, 244, 1, TXT, l);
    snprintf(l, sizeof l, "Tela: %dx%d", sw, sh); text(50, 278, 1, TXT, l);
    snprintf(l, sizeof l, "Último botão: 0x%x", lastcode); text(50, 312, 1, PURPLE, l);
  } else if (screen == TERM) list(CMDS, 8);
  else if (screen == KEYB) {
    snprintf(l, sizeof l, "$ %s_", cmd); text(50, 110, 1, TXT, l);
    for (int r = 0; r < 5; r++) for (int c = 0; c < 10; c++) {
      char k[2] = {KEYS[r][c], 0};
      if (r == ky && c == kx) rect(78 + c * 58, 156 + r * 44, 40, 36, PURPLE);
      else rect(78 + c * 58, 156 + r * 44, 40, 36, 0x18122a);
      text(93 + c * 58, 164 + r * 44, 1, TXT, k);
    }
    hint = "A digita  B apaga/volta  START executa";
  } else if (screen == OUTPUT) {
    for (int i = 0; i < 15 && scroll + i < nout; i++) text(10, 98 + i * 22, 1, TXT, out[scroll + i]);
    hint = "Cima/baixo rola   B voltar";
  } else if (screen == POWER) list(PWR, 3);
  text(40, 446, 1, DIM, hint);
}
static void goto_screen(int s) { screen = s; sel = 0; }
static void act(int k) {
  int n = screen == MENU ? 5 : screen == TERM ? 8 : screen == POWER ? 3 : 0;
  if (screen == KEYB) {
    int len = strlen(cmd);
    if (k == UP) ky = (ky + 4) % 5; else if (k == DOWN) ky = (ky + 1) % 5;
    else if (k == LEFT) kx = (kx + 9) % 10; else if (k == RIGHT) kx = (kx + 1) % 10;
    else if (k == OK && len < 60) cmd[len] = KEYS[ky][kx], cmd[len + 1] = 0;
    else if (k == BACK && len) cmd[len - 1] = 0; else if (k == BACK) goto_screen(TERM);
    else if (k == START && len) run(cmd);
    return;
  }
  if (screen == OUTPUT) {
    if (k == UP && scroll > 0) scroll--; else if (k == DOWN && scroll + 15 < nout) scroll++;
    else if (k == BACK) goto_screen(TERM);
    return;
  }
  if (n && k == UP) sel = (sel + n - 1) % n;
  if (n && k == DOWN) sel = (sel + 1) % n;
  if (screen == SETTINGS && (k == LEFT || k == RIGHT)) backlight(k == LEFT ? -1 : 1);
  if (k == BACK && screen != MENU) goto_screen(MENU);
  if (k != OK && k != START) return;
  if (screen == MENU) goto_screen((int[]){GAMES, SETTINGS, INFO, TERM, POWER}[sel]);
  else if (screen == TERM) { if (!sel) { cmd[0] = 0; screen = KEYB; } else run(CMDS[sel]); }
  else if (screen == POWER) {
    if (sel == 2) goto_screen(MENU);
    else if (system(sel ? "sync; umount /data; reboot -f" : "sync; umount /data; poweroff -f")) perror("power");
  }
}
/* A = BTN_EAST e B = BTN_SOUTH (disposição Nintendo; confirmar no aparelho) */
static int map(const struct input_event *e) {
  if (e->type == EV_ABS && e->code == ABS_HAT0Y) return e->value < 0 ? UP : e->value > 0 ? DOWN : NONE;
  if (e->type == EV_ABS && e->code == ABS_HAT0X) return e->value < 0 ? LEFT : e->value > 0 ? RIGHT : NONE;
  if (e->type != EV_KEY || e->value != 1) return NONE;
  lastcode = e->code; fprintf(stderr, "botao 0x%x\n", e->code);
  switch (e->code) {
    case KEY_UP: case BTN_DPAD_UP: return UP;
    case KEY_DOWN: case BTN_DPAD_DOWN: return DOWN;
    case KEY_LEFT: case BTN_DPAD_LEFT: return LEFT;
    case KEY_RIGHT: case BTN_DPAD_RIGHT: return RIGHT;
    case KEY_ENTER: case BTN_EAST: return OK;
    case KEY_ESC: case KEY_BACKSPACE: case BTN_SOUTH: return BACK;
    case BTN_START: return START;
    case KEY_POWER: goto_screen(POWER); return NONE;
  }
  return NONE;
}
int main(int argc, char **argv) {
  if (argc == 4 && !strcmp(argv[1], "--shot")) { /* captura para teste: --shot arq.ppm tela */
    screen = atoi(argv[3]); sw = W; sh = H; draw();
    FILE *f = fopen(argv[2], "wb"); if (!f) return 1;
    fprintf(f, "P6 %d %d 255\n", W, H);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { uint32_t c = cv[y][x]; fputc(c >> 16, f); fputc((c >> 8) & 255, f); fputc(c & 255, f); }
    return fclose(f);
  }
  setvbuf(stderr, 0, _IOLBF, 0);
  if (!drm_init() && !fb_init()) { fprintf(stderr, "nenhuma tela encontrada\n"); sleep(10); return 1; }
  struct pollfd in[16]; int ni = 0;
  for (int i = 0; i < 16; i++) {
    char p[32], name[64] = "?"; snprintf(p, sizeof p, "/dev/input/event%d", i);
    int fd = open(p, O_RDONLY | O_NONBLOCK); if (fd < 0) continue;
    ioctl(fd, EVIOCGNAME(sizeof name), name); fprintf(stderr, "entrada %s: %s\n", p, name);
    in[ni].fd = fd; in[ni++].events = POLLIN;
  }
  for (;;) {
    draw(); present();
    if (poll(in, ni, 5000) <= 0) continue;
    for (int i = 0; i < ni; i++) {
      struct input_event e;
      while (in[i].revents && read(in[i].fd, &e, sizeof e) == sizeof e) { int k = map(&e); if (k) act(k); }
      if (in[i].revents & (POLLERR | POLLHUP)) in[i].fd = -1;
    }
  }
}
