// =====================================================================
//  Desk alarm clock for the LCDWIKI ES3C28P (ESP32-S3, 2.8" 320x240)
//  - three clock themes, chosen on the clock (alarm setup > MORE, with the
//    alarm sound and the two volumes): "Midnight" with huge angular digits
//    and the character in the middle; "Pixel jump", a retro look with
//    blocky dot-matrix digits where the character jumps up and bumps each
//    digit when the time changes; "Words", the time written out; "World",
//    a map with the night side shaded and other cities' times; "Block jump",
//    the time on two blocks that the character jumps up and bumps.
//    Sunburst screen when the alarm rings
//  - Wi-Fi/NTP time (Stockholm TZ) or set the clock on the touch screen.
//    Wi-Fi is set up from a phone: alarm setup > WI-FI > SET UP.
//    Once on Wi-Fi, WI-FI > SETTINGS PAGE opens a web page for the
//    weather place and the voice assistant's Azure details.
//    While it joins Wi-Fi and fetches the time after a start, a welcome
//    screen is shown instead of a wrong time
//  - today's weather, fetched once a day over Wi-Fi: icon and low / high
//    temperature on the clock, a "what to wear" line when the alarm rings
//  - at night the screen dims and shows only the time and the alarm time
//    on black; a tap brings the full clock back for 10 seconds
//  - Clocky remembers the last few turns, so it can play talking games
//    (riddles, guess the animal, a quiz). After it has spoken it listens
//    for your reply by itself (MORE > Listen), so you can just talk
//  - voice assistant "Clocky" through Azure AI Foundry: hold a finger on
//    the clock (or hold the top button), ask, let go. A robot face listens, thinks and speaks the
//    answer in a child's voice; a tap stops it, holding asks again.
//    Name, voice and both volumes are on the settings page
//  - alarm sound chosen on the clock (alarm setup > MORE): four tunes, or Clocky
//    saying your wake-up words between rounds of a tune
//  - alarm on chosen weekdays (school days by default; a Saturday or
//    Sunday you switch on rings once, then switches itself off again)
//  - alarm saved in flash, touch UI, big top button = snooze / stop
//  - optional characters: tools/make_character.py turns PNGs and
//    animated GIFs into character.h; the chosen one stands on the clock
//    and jumps when it rings. Tap it to switch to the next one; they
//    also take turns by themselves (CHAR_ROTATE_MIN in config.h)
//  - touch calibration: in the alarm setup, hold a finger on the red bar
//    at the top for 6 s, then tap the four dots
//  - synthesised chiptune alarm through the onboard codec + speaker
//
//  Every frame is drawn into a full-screen frame buffer with small
//  anti-aliased drawing routines (below), then pushed to the LCD.
//
//  Arduino IDE: ESP32 core 3.x or newer, board "ESP32S3 Dev Module",
//  USB CDC On Boot: Enabled, PSRAM: OPI PSRAM, Flash Size: 16MB.
//  partitions.csv next to this file gives the app 14 MB, for the characters.
//  Library: LovyanGFX (Library Manager).
//
//  Serial commands (115200): shot | time <unix> | scr clock|set|ring |
//  night 0|1|auto | alarm <h> <m> | days <bitmask, bit 0 = Sunday> |
//  rot <0-7> (try a screen rotation without re-flashing) | cal (redo the
//  touch calibration) | char <n> (pick a character) | rotate <seconds>
//  (how often the character changes, 0 = never) | wx <code> <low> <high>
//  <rain %> (pretend weather, to try the display) | mic (microphone test:
//  loudness in a quiet moment, then while the speaker plays) | ask <text>
//  (ask the assistant in writing) | hear <seconds> (record that long, then
//  ask) | face <0 listen, 1 think, 2 talk> <0..1> (send a picture of the
//  robot face) | theme <n> (pick a clock theme) | diag
// =====================================================================
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <Wire.h>
#include <Preferences.h>
#include <time.h>
#include <sys/time.h>
#include <esp_sntp.h>
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include <ESP_I2S.h>             // after LovyanGFX: both define i2s_port_t
#include <MP3DecoderHelix.h>     // libhelix: decodes the radio and the files on the card
#include <SD_MMC.h>               // TF card slot of the board
#include <FFat.h>                 // or the FAT part of the flash (partition scheme app3M_fat9M_16MB)
using namespace libhelix;
#include "config.h"
#if __has_include("character.h")
#include "character.h"           // optional pictures, made by tools/make_character.py
#define HAS_CHARACTER 1
#endif
#include "alarm_logic.h"         // the "should it ring now?" decision, unit-tested on a PC
#include "watchdog.h"
#include "esp_partition.h"
#include "esp_afe_sr_models.h"   // ESP-SR (in the esp32 core): the wake word
#include "esp_wn_models.h"
#include "model_path.h"
#include "music_logic.h"         // music kinds, stations (stations.h), [PLAY] parsing, playlist: unit-tested on a PC

// ---------------- Board pins (LCDWIKI ES3C28P) ----------------
#define PIN_LCD_SCLK 12
#define PIN_LCD_MOSI 11
#define PIN_LCD_MISO 13
#define PIN_LCD_DC   46
#define PIN_LCD_CS   10
#define PIN_LCD_BL   45
#define PIN_TP_SDA   16
#define PIN_TP_SCL   15
#define PIN_TP_RST   18
#define PIN_TP_INT   17
#define PIN_AMP_EN   1     // LOW = amplifier on
#define PIN_I2S_MCLK 4
#define PIN_I2S_BCLK 5
#define PIN_I2S_WS   7
#define PIN_I2S_DOUT 8
#define PIN_I2S_DIN  6
#define PIN_RGB      42
#define ES8311_ADDR  0x18
#define FT6336_ADDR  0x38

#define SW 320
#define SH 240

// ---------------- Display driver ----------------
class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ILI9341 _panel;
  lgfx::Bus_SPI       _bus;
  lgfx::Light_PWM     _light;
public:
  LGFX() {
    { auto c = _bus.config();
      c.spi_host = SPI2_HOST; c.spi_mode = 0;
      c.freq_write = 40000000; c.freq_read = 16000000;
      c.spi_3wire = false; c.use_lock = true; c.dma_channel = SPI_DMA_CH_AUTO;
      c.pin_sclk = PIN_LCD_SCLK; c.pin_mosi = PIN_LCD_MOSI;
      c.pin_miso = PIN_LCD_MISO; c.pin_dc = PIN_LCD_DC;
      _bus.config(c); _panel.setBus(&_bus); }
    { auto c = _panel.config();
      c.pin_cs = PIN_LCD_CS; c.pin_rst = -1; c.pin_busy = -1;
      c.panel_width = 240; c.panel_height = 320;
      c.offset_x = 0; c.offset_y = 0; c.offset_rotation = 0;
      c.readable = true; c.invert = LCD_INVERT; c.rgb_order = LCD_BGR;
      c.dlen_16bit = false; c.bus_shared = false;
      _panel.config(c); }
    { auto c = _light.config();
      c.pin_bl = PIN_LCD_BL; c.invert = false; c.freq = 44100; c.pwm_channel = 7;
      _light.config(c); _panel.setLight(&_light); }
    setPanel(&_panel);
  }
};

LGFX lcd;
LGFX_Sprite fb(&lcd);            // full-screen frame buffer
static uint16_t* FB = nullptr;   // its raw pixels: RGB565 with the two bytes swapped
I2SClass i2s;
Preferences prefs;

// ---------------- State ----------------
// raw touch -> screen: x = ax * u + bx, y = ay * v + by, where (u, v) is the raw
// position, with its two axes swapped when `swap` is set
struct TouchCal { bool swap; float ax, bx, ay, by; };
class BufStream;                 // collects a web reply in memory, defined with the voice assistant
enum Screen { SCR_CLOCK, SCR_SET, SCR_RING, SCR_CAL, SCR_WIFI, SCR_SPLASH, SCR_ANSWER, SCR_MORE, SCR_MUSIC, SCR_REMIND };
Screen screen = SCR_CLOCK;

int  alarmH = 7, alarmM = 0;
bool alarmOn = true;
uint8_t alarmDays = 0x3E;        // bit 0 = Sunday ... bit 6 = Saturday; default Monday-Friday
time_t snoozeUntil = 0;
int  lastTriggerKey = -1;        // which alarm occurrence rang last (alarm_logic.h), -1 = none
time_t alarmArmedAt = 0;         // the alarm was last edited at this time
uint32_t ringStartMs = 0;
uint32_t boostUntilMs = 0;
uint32_t lastInputMs = 0;

int  setTab = 0;                 // set screen: 0 = alarm, 1 = clock
int  clockH = 12, clockM = 0;    // clock tab: time being edited
int  clockWd = 1;                // clock tab: today's weekday (0 = Sunday)
bool clockEdited = false;
volatile bool dateKnown = false; // false when only the time of day was set by hand
int  forceNight = -1;            // serial "night" command: -1 = follow the clock
int  lcdRot = LCD_ROTATION;
int  charIdx = 0;                // chosen character; one past the last = none (sun / moon instead)
float volVoice = VOLUME_MAX, volAlarm = VOLUME_MAX;   // 0..1, changed on the clock's MORE screen
volatile int previewTune = -1;   // MORE screen: play this tune once, to hear it
bool autoListen = true;          // after Clocky has spoken, listen for a reply without a finger on the screen
const uint8_t DIM_CHOICES[] = {0, 1, 2, 5, 10, 30};   // minutes; 0 = never
int dimMin = 5;                  // the clock dims after this many minutes without a touch or a press
bool dimActive = false;          // the screen is dimmed right now
const char* listenHint = "";     // small line under the listening face
uint32_t rotateMs = CHAR_ROTATE_MIN * 60000UL;   // characters take turns this often, 0 = never
uint32_t lastRotateMs = 0;
TouchCal tcal;
int  rawX = 0, rawY = 0;         // last raw touch position

volatile bool ringing = false;
volatile int  beepFreq = 0;
bool audioOk = false;
bool touchOk = false;

// ---------------- Colours ----------------
struct RGB { uint8_t r, g, b; };
struct Prim { uint8_t arc; float a, b, c, d, e, f; };   // line: x0,y0,x1,y1   arc: cx,cy,rx,ry,deg0,deg1
struct GlyphDef { const Prim* p; uint8_t n; };
struct GlyphSet { int w, h; float r, gap; bool oct; uint8_t* mask[10]; };   // digit masks in one size
struct Btn { int x, y, w, h; };                              // touch area
struct DigitAnim { int8_t cur = -1, prev = -1; uint32_t t0 = 0; };   // a digit sliding to its new value
struct Tune;                                                 // an alarm tune (below)
enum Size { SMALL, MEDIUM };                                 // label text size

const RGB WHITE  = {255, 255, 255};
const RGB NAVY   = {0x1B, 0x25, 0x45};
const RGB RED    = {0xD9, 0x2B, 0x2B};
const RGB CREAM  = {0xFF, 0xF7, 0xE8};
const RGB SAND   = {0xE6, 0xD9, 0xBD};
const RGB GREEN  = {0x15, 0x80, 0x3D};
const RGB GREY   = {0x8A, 0x8F, 0x9C};
const RGB DIM    = {0x7A, 0x70, 0x5C};
const RGB ORANGE = {0xF2, 0x8C, 0x1B};
const RGB SUN    = {0xFF, 0xD2, 0x3F};
const RGB SUNRAY = {0xFF, 0xB7, 0x03};
const RGB MOON   = {0xF4, 0xE9, 0xB8};
const RGB STAR   = {0xFF, 0xF3, 0xC4};

// Clock themes: the big-digit clock, and the retro one where the character
// bumps the digits. Each has its colours for the clock and the robot face.
struct Theme { const char* name; RGB bg, ink, accent, onAccent, face; };
const Theme THEMES[] = {
  {"Midnight",   {0x00, 0x00, 0x00}, {0xFF, 0xFF, 0xFF}, {0xD9, 0x2B, 0x2B}, {0xFF, 0xFF, 0xFF}, {0x6F, 0xE3, 0xFF}},
  {"Pixel jump", {0x00, 0x00, 0x00}, {0xFF, 0xFF, 0xFF}, {0xD9, 0x2B, 0x2B}, {0xFF, 0xFF, 0xFF}, {0x6F, 0xE3, 0xFF}},
  {"Words",      {0x00, 0x00, 0x00}, {0xFF, 0xFF, 0xFF}, {0xF2, 0xB1, 0x34}, {0x1B, 0x25, 0x45}, {0xF2, 0xB1, 0x34}},
  {"World",      {0x05, 0x10, 0x22}, {0xFF, 0xFF, 0xFF}, {0xD9, 0x2B, 0x2B}, {0xFF, 0xFF, 0xFF}, {0x6F, 0xE3, 0xFF}},
  {"Block jump", {0x00, 0x00, 0x00}, {0xFF, 0xFF, 0xFF}, {0xD9, 0x2B, 0x2B}, {0xFF, 0xFF, 0xFF}, {0x6F, 0xE3, 0xFF}},
  {"Odometer",   {0x05, 0x05, 0x05}, {0xF4, 0xF4, 0xF5}, {0x3B, 0x82, 0xF6}, {0xFF, 0xFF, 0xFF}, {0x6F, 0xB0, 0xFF}},
  {"Pomodoro",   {0x0B, 0x0F, 0x17}, {0xF1, 0xF5, 0xF9}, {0x3B, 0x82, 0xF6}, {0xFF, 0xFF, 0xFF}, {0x6F, 0xB0, 0xFF}},
  {"Launch",     {0x07, 0x0A, 0x12}, {0xF1, 0xF5, 0xF9}, {0x3B, 0x82, 0xF6}, {0xFF, 0xFF, 0xFF}, {0x6F, 0xB0, 0xFF}},
  {"Flip clock", {0x0B, 0x0F, 0x17}, {0xF8, 0xFA, 0xFC}, {0x3B, 0x82, 0xF6}, {0xFF, 0xFF, 0xFF}, {0x6F, 0xB0, 0xFF}},
  {"Nixie",      {0x12, 0x0C, 0x08}, {0xFF, 0xE6, 0xC4}, {0xFF, 0x8A, 0x2B}, {0x1A, 0x10, 0x08}, {0xFF, 0x9A, 0x40}},
};
// new themes go at the end, so the number saved in flash keeps meaning the same theme
const int THEME_COUNT = sizeof(THEMES) / sizeof(THEMES[0]), THEME_PIXEL = 1, THEME_WORDS = 2, THEME_WORLD = 3, THEME_BLOCK = 4,
          THEME_ODO = 5, THEME_POMO = 6, THEME_LAUNCH = 7, THEME_FLIP = 8, THEME_NIXIE = 9;
const int THEME_SKY = -1;        // the sky scene (drawClock) is not in the list any more; its code is kept
int themeIdx = 0;

struct Scene { RGB skyTop, skyBot, hillBack, hillFront, digit, shadow, chipBg, chipFg, cloud; };
const Scene SC_DAY   = {{0x2E,0x9B,0xF0}, {0xA6,0xE3,0xFF}, {0x2F,0xA8,0x5A}, {0x44,0xC7,0x67},
                        WHITE, {0x15,0x54,0x96}, WHITE, NAVY, {0xEA,0xF7,0xFF}};
const Scene SC_GOLD  = {{0xF2,0x6B,0x5B}, {0xFF,0xD5,0x93}, {0x2A,0x86,0x5C}, {0x3B,0xAA,0x64},
                        WHITE, {0xA3,0x3F,0x3A}, WHITE, NAVY, {0xFF,0xE3,0xC8}};
const Scene SC_NIGHT = {{0x0E,0x16,0x40}, {0x2A,0x2F,0x7A}, {0x14,0x1E,0x47}, {0x1A,0x27,0x57},
                        {0xFF,0xE8,0xA8}, {0x05,0x09,0x20}, {0x1F,0x2A,0x66}, {0xFF,0xE8,0xA8}, {0x2A,0x2F,0x7A}};

static inline uint16_t pack(RGB c) {
  uint16_t v = ((c.r & 0xF8) << 8) | ((c.g & 0xFC) << 3) | (c.b >> 3);
  return (uint16_t)((v >> 8) | (v << 8));
}
static inline uint32_t c888(RGB c) { return ((uint32_t)c.r << 16) | ((uint32_t)c.g << 8) | c.b; }
static inline RGB mix(RGB a, RGB b, float t) {
  return { (uint8_t)(a.r + (b.r - a.r) * t), (uint8_t)(a.g + (b.g - a.g) * t), (uint8_t)(a.b + (b.b - a.b) * t) };
}

// ---------------- Anti-aliased drawing into the frame buffer ----------------
// Coordinates are pixel centres. `a` / `alpha` is 0..255.
static inline void px(int x, int y, RGB c, int a) {
  if ((unsigned)x >= SW || (unsigned)y >= SH || a <= 0) return;
  uint16_t* p = &FB[y * SW + x];
  if (a >= 255) { *p = pack(c); return; }
  uint16_t v = (uint16_t)((*p >> 8) | (*p << 8));
  int r = (v >> 8) & 0xF8, g = (v >> 3) & 0xFC, b = (v << 3) & 0xF8;
  r += ((c.r - r) * a) >> 8; g += ((c.g - g) * a) >> 8; b += ((c.b - b) * a) >> 8;
  *p = pack({(uint8_t)r, (uint8_t)g, (uint8_t)b});
}

static inline void cover(int x, int y, RGB c, int alpha, float cov) {
  if (cov <= 0) return;
  px(x, y, c, cov >= 1 ? alpha : (int)(cov * alpha));
}

void disc(float cx, float cy, float r, RGB c, int alpha = 255) {
  int x0 = max(0, (int)floorf(cx - r - 1)), x1 = min(SW - 1, (int)ceilf(cx + r + 1));
  int y0 = max(0, (int)floorf(cy - r - 1)), y1 = min(SH - 1, (int)ceilf(cy + r + 1));
  float rin = r > 1 ? (r - 1) * (r - 1) : 0;
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) {
      float dx = x - cx, dy = y - cy, d2 = dx * dx + dy * dy;
      if (d2 <= rin) px(x, y, c, alpha);
      else cover(x, y, c, alpha, r + 0.5f - sqrtf(d2));
    }
}

// rounded rectangle covering pixels x..x+w-1, y..y+h-1
void rrect(float x, float y, float w, float h, float r, RGB c, int alpha = 255) {
  float hx = w / 2, hy = h / 2, cx = x + (w - 1) / 2, cy = y + (h - 1) / 2;
  r = min(r, min(hx, hy));
  int x0 = max(0, (int)floorf(x - 1)), x1 = min(SW - 1, (int)ceilf(x + w));
  int y0 = max(0, (int)floorf(y - 1)), y1 = min(SH - 1, (int)ceilf(y + h));
  uint16_t solid = pack(c);
  for (int py = y0; py <= y1; py++) {
    float qy = fabsf(py - cy) - (hy - r);
    int a = x1 + 1, b = x1;                                         // pixels a..b of this row are fully inside
    if (qy <= r - 0.5f) {
      float half = (hx - r) + (qy > 0 ? sqrtf((r - 0.5f) * (r - 0.5f) - qy * qy) : r - 0.5f);
      a = max(x0, (int)ceilf(cx - half)); b = min(x1, (int)floorf(cx + half));
    }
    for (int qx0 = x0; qx0 <= x1; qx0++) {
      if (qx0 == a && a <= b) {
        if (alpha >= 255) { uint16_t* q = &FB[py * SW + a]; for (int i = a; i <= b; i++) *q++ = solid; }
        else for (int i = a; i <= b; i++) px(i, py, c, alpha);
        qx0 = b;
        continue;
      }
      float qx = fabsf(qx0 - cx) - (hx - r);
      float d = (qx > 0 && qy > 0) ? sqrtf(qx * qx + qy * qy) - r : max(qx, qy) - r;
      cover(qx0, py, c, alpha, 0.5f - d);
    }
  }
}

// thick line with round ends, r = half thickness
void capsule(float ax, float ay, float bx, float by, float r, RGB c, int alpha = 255) {
  int x0 = max(0, (int)floorf(min(ax, bx) - r - 1)), x1 = min(SW - 1, (int)ceilf(max(ax, bx) + r + 1));
  int y0 = max(0, (int)floorf(min(ay, by) - r - 1)), y1 = min(SH - 1, (int)ceilf(max(ay, by) + r + 1));
  float vx = bx - ax, vy = by - ay, len2 = vx * vx + vy * vy;
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) {
      float t = len2 > 0 ? ((x - ax) * vx + (y - ay) * vy) / len2 : 0;
      t = constrain(t, 0.0f, 1.0f);
      float dx = x - (ax + t * vx), dy = y - (ay + t * vy);
      cover(x, y, c, alpha, r + 0.5f - sqrtf(dx * dx + dy * dy));
    }
}

// part of a circle outline, angles in degrees (0 = right, 90 = down)
void arcStroke(float cx, float cy, float r, float a0, float a1, float halfW, RGB c) {
  const int n = 8;
  for (int i = 0; i < n; i++) {
    float p = (a0 + (a1 - a0) * i / n) * DEG_TO_RAD, q = (a0 + (a1 - a0) * (i + 1) / n) * DEG_TO_RAD;
    capsule(cx + cosf(p) * r, cy + sinf(p) * r, cx + cosf(q) * r, cy + sinf(q) * r, halfW, c);
  }
}

void ellipse(float cx, float cy, float rx, float ry, RGB c) {
  int x0 = max(0, (int)floorf(cx - rx - 1)), x1 = min(SW - 1, (int)ceilf(cx + rx + 1));
  int y0 = max(0, (int)floorf(cy - ry - 1)), y1 = min(SH - 1, (int)ceilf(cy + ry + 1));
  uint16_t solid = pack(c);
  for (int y = y0; y <= y1; y++) {
    float dy = (y - cy) / ry;
    for (int x = x0; x <= x1; x++) {
      float dx = (x - cx) / rx, f = dx * dx + dy * dy - 1;
      if (f < -0.06f) FB[y * SW + x] = solid;
      else if (f < 0.06f) {
        float gx = dx / rx, gy = dy / ry;
        cover(x, y, c, 255, 0.5f - f / (2 * sqrtf(gx * gx + gy * gy)));
      }
    }
  }
}

// vertical gradient with ordered dithering, so 16-bit colour shows no bands
void sky(RGB top, RGB bot) {
  static const uint8_t BAYER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
  for (int y = 0; y < SH; y++) {
    float t = (float)y / (SH - 1);
    float r = top.r + (bot.r - top.r) * t, g = top.g + (bot.g - top.g) * t, b = top.b + (bot.b - top.b) * t;
    uint16_t pat[4];
    for (int i = 0; i < 4; i++) {
      float th = (BAYER[y & 3][i] + 0.5f) / 16;
      int r5 = min(31, (int)(r / 8 + th)), g6 = min(63, (int)(g / 4 + th)), b5 = min(31, (int)(b / 8 + th));
      uint16_t v = (r5 << 11) | (g6 << 5) | b5;
      pat[i] = (uint16_t)((v >> 8) | (v << 8));
    }
    uint16_t* p = &FB[y * SW];
    for (int x = 0; x < SW; x++) p[x] = pat[x & 3];
  }
}

void label(const char* s, int x, int y, RGB c, Size size = SMALL,
           lgfx::textdatum_t datum = lgfx::textdatum_t::middle_center) {
  fb.setFont(size == SMALL ? &lgfx::fonts::FreeSansBold9pt7b : &lgfx::fonts::FreeSansBold12pt7b);
  fb.setTextColor(c888(c));
  fb.setTextDatum(datum);
  fb.drawString(s, x, y);
}

// ---------------- Rounded digits ----------------
// Each digit is a few strokes (lines and arcs) in a 40 x 64 box. They are
// turned into anti-aliased masks once at start-up, in three sizes.
#define LN(x0, y0, x1, y1)         {0, x0, y0, x1, y1, 0, 0}
#define AR(cx, cy, rx, ry, a0, a1) {1, cx, cy, rx, ry, a0, a1}
static const Prim G0[] = {AR(20, 20, 20, 20, 180, 360), LN(40, 20, 40, 44), AR(20, 44, 20, 20, 0, 180), LN(0, 44, 0, 20)};
static const Prim G1[] = {LN(24, 0, 24, 64), LN(8, 14, 24, 0)};
static const Prim G2[] = {AR(20, 20, 20, 20, 180, 405), LN(34.1f, 34.1f, 0, 64), LN(0, 64, 40, 64)};
static const Prim G3[] = {AR(20, 16, 17, 16, 205, 450), AR(20, 48, 19, 16, 270, 515)};
static const Prim G4[] = {LN(31, 0, 31, 64), LN(31, 0, 0, 45), LN(0, 45, 40, 45)};
static const Prim G5[] = {LN(7, 0, 37, 0), LN(7, 0, 4.2f, 28.2f), AR(19, 43, 21, 21, 225, 510)};
static const Prim G6[] = {AR(20, 43, 20, 21, 0, 360), AR(30, 30, 30, 30, 180, 262), LN(0, 30, 0, 43)};
static const Prim G7[] = {LN(0, 0, 40, 0), LN(40, 0, 15, 64)};
static const Prim G8[] = {AR(20, 16, 16, 16, 0, 360), AR(20, 47, 20, 17, 0, 360)};
static const Prim G9[] = {AR(20, 21, 20, 21, 0, 360), LN(40, 21, 40, 34), AR(10, 34, 30, 30, 0, 82)};
static const GlyphDef GLYPHS[10] = {{G0, 4}, {G1, 2}, {G2, 3}, {G3, 2}, {G4, 3}, {G5, 3}, {G6, 3}, {G7, 2}, {G8, 2}, {G9, 3}};


// Angular digits for the dark clock: straight strokes with cut corners,
// drawn with an eight-sided pen instead of a round one.
#define P2(a, b, c, d, e, f)       LN(a, b, c, d), LN(c, d, e, f)
static const Prim K0[] = {P2(8, 0, 32, 0, 40, 8), P2(40, 8, 40, 56, 32, 64), P2(32, 64, 8, 64, 0, 56), P2(0, 56, 0, 8, 8, 0)};
static const Prim K1[] = {LN(24, 0, 24, 64), LN(10, 12, 24, 0)};
static const Prim K2[] = {P2(0, 8, 8, 0, 32, 0), P2(32, 0, 40, 8, 40, 26), P2(40, 26, 0, 64, 40, 64)};
static const Prim K3[] = {P2(2, 0, 32, 0, 40, 8), P2(40, 8, 40, 24, 32, 32), LN(32, 32, 14, 32),
                          P2(32, 32, 40, 40, 40, 56), P2(40, 56, 32, 64, 2, 64)};
static const Prim K4[] = {P2(30, 0, 0, 44, 40, 44), LN(30, 0, 30, 64)};
static const Prim K5[] = {P2(38, 0, 4, 0, 4, 28), P2(4, 28, 30, 28, 40, 38), P2(40, 38, 40, 54, 30, 64), LN(30, 64, 2, 64)};
static const Prim K6[] = {P2(36, 0, 12, 0, 0, 12), P2(0, 12, 0, 54, 10, 64), P2(10, 64, 30, 64, 40, 54),
                          P2(40, 54, 40, 38, 30, 28), LN(30, 28, 0, 28)};
static const Prim K7[] = {P2(0, 0, 40, 0, 16, 64)};
static const Prim K8[] = {P2(10, 0, 30, 0, 38, 8), P2(38, 8, 38, 22, 28, 31), P2(28, 31, 12, 31, 2, 22), P2(2, 22, 2, 8, 10, 0),
                          P2(28, 31, 40, 41, 40, 54), P2(40, 54, 30, 64, 10, 64), P2(10, 64, 0, 54, 0, 41), LN(0, 41, 12, 31)};
static const Prim K9[] = {P2(4, 64, 28, 64, 40, 52), P2(40, 52, 40, 10, 30, 0), P2(30, 0, 10, 0, 0, 10),
                          P2(0, 10, 0, 26, 10, 36), LN(10, 36, 40, 36)};
static const GlyphDef BLOCKY[10] = {{K0, 8}, {K1, 2}, {K2, 6}, {K3, 9}, {K4, 3}, {K5, 7}, {K6, 9}, {K7, 2}, {K8, 15}, {K9, 9}};

GlyphSet gBig, gMid, gSmall, gHuge, gOdo;

// 80 MHz while the clock just sits there, 240 MHz when there is work; Wi-Fi keeps working at both
void cpuSpeed(uint32_t mhz) { if (getCpuFrequencyMhz() != mhz) setCpuFrequencyMhz(mhz); }

void* allocBig(size_t n) {
  void* p = psramFound() ? ps_malloc(n) : nullptr;
  return p ? p : malloc(n);
}

// height = full height of a digit in pixels, r = half the stroke thickness,
// oct = eight-sided pen (angular look), gapK = space between digits, in r,
// widthK < 1 makes narrower, taller-looking digits
void buildGlyphs(GlyphSet& g, const GlyphDef* defs, float height, float r, bool oct, float gapK, float widthK = 1) {
  float s = (height - 2 * r) / 64.0f, o = r + 1, sx = s * widthK;
  g.r = r; g.gap = r * gapK; g.oct = oct;
  g.w = (int)ceilf(40 * sx + 2 * r) + 2;
  g.h = (int)ceilf(64 * s + 2 * r) + 2;
  static float seg[96][4];
  for (int d = 0; d < 10; d++) {
    int n = 0;
    for (int i = 0; i < defs[d].n; i++) {
      const Prim& p = defs[d].p[i];
      if (!p.arc) {
        seg[n][0] = p.a * sx + o; seg[n][1] = p.b * s + o; seg[n][2] = p.c * sx + o; seg[n][3] = p.d * s + o; n++;
      } else {
        int steps = max(2, (int)ceilf(fabsf(p.f - p.e) / 12));
        for (int k = 0; k < steps; k++) {
          float a0 = (p.e + (p.f - p.e) * k / steps) * DEG_TO_RAD, a1 = (p.e + (p.f - p.e) * (k + 1) / steps) * DEG_TO_RAD;
          seg[n][0] = (p.a + cosf(a0) * p.c) * sx + o; seg[n][1] = (p.b + sinf(a0) * p.d) * s + o;
          seg[n][2] = (p.a + cosf(a1) * p.c) * sx + o; seg[n][3] = (p.b + sinf(a1) * p.d) * s + o; n++;
        }
      }
    }
    uint8_t* m = (uint8_t*)allocBig(g.w * g.h);
    g.mask[d] = m;
    if (!m) continue;
    for (int y = 0; y < g.h; y++)
      for (int x = 0; x < g.w; x++) {
        float best = 1e9f;
        for (int i = 0; i < n; i++) {
          float vx = seg[i][2] - seg[i][0], vy = seg[i][3] - seg[i][1], len2 = vx * vx + vy * vy;
          float t = len2 > 0 ? ((x - seg[i][0]) * vx + (y - seg[i][1]) * vy) / len2 : 0;
          t = constrain(t, 0.0f, 1.0f);
          float dx = fabsf(x - (seg[i][0] + t * vx)), dy = fabsf(y - (seg[i][1] + t * vy));
          best = min(best, oct ? max(max(dx, dy), (dx + dy) * 0.7071f) : sqrtf(dx * dx + dy * dy));
        }
        float cov = constrain(r + 0.5f - best, 0.0f, 1.0f);
        m[y * g.w + x] = (uint8_t)(cov * 255);
      }
  }
}

// draws a string of digits and ':' centred on (cx, cy); a ' ' leaves the colon's gap empty
void drawNumber(const GlyphSet& g, const char* s, float cx, float cy, RGB col, int alpha = 255) {
  float gap = g.gap, adv = (g.w - 2) + gap, colonAdv = g.r * 2 + gap * 1.2f, total = -gap;
  for (const char* p = s; *p; p++) total += (*p >= '0' && *p <= '9') ? adv : colonAdv;
  float x = cx - total / 2, top = cy - (g.h - 2) / 2.0f;
  for (const char* p = s; *p; p++) {
    if (*p >= '0' && *p <= '9') {
      const uint8_t* m = g.mask[*p - '0'];
      int ox = (int)lroundf(x) - 1, oy = (int)lroundf(top) - 1;
      if (m)
        for (int y = 0; y < g.h; y++)
          for (int i = 0; i < g.w; i++) {
            int a = m[y * g.w + i];
            if (a) px(ox + i, oy + y, col, alpha == 255 ? a : (a * alpha) >> 8);
          }
      x += adv;
    } else {
      if (*p == ':') {
        float dx = x + g.r, dy = (g.h - 2 - 2 * g.r) * 0.24f;
        for (int k = -1; k <= 1; k += 2) {
          if (g.oct) rrect(dx - g.r, cy + k * dy - g.r, 2 * g.r + 1, 2 * g.r + 1, 2, col, alpha);
          else disc(dx, cy + k * dy, g.r * 1.05f, col, alpha);
        }
      }
      x += colonAdv;
    }
  }
}

// picture with its own transparency, top-left corner at (x, y)
void drawSprite(const uint16_t* rgb, const uint8_t* a, int w, int h, int x, int y, int alpha = 255, bool flip = false) {
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++) {
      int from = j * w + (flip ? w - 1 - i : i);                    // flip = mirrored left to right
      int al = a[from];
      if (!al) continue;
      uint16_t v = rgb[from];
      px(x + i, y + j, {(uint8_t)((v >> 8) & 0xF8), (uint8_t)((v >> 3) & 0xFC), (uint8_t)((v << 3) & 0xF8)},
         alpha == 255 ? al : (al * alpha) >> 8);
    }
}

#ifdef HAS_CHARACTER
bool hasChar() { return charIdx < CHAR_COUNT; }

// draws the chosen character's current animation frame: small with its feet at
// (cx, bottom), or large
void drawChar(bool large, int cx, int bottom, uint32_t ms, int alpha = 255, bool flip = false) {
  const CharDef& c = CHARS[charIdx];
  uint32_t t = ms % c.totalMs;
  int f = 0;
  while (f < c.frames - 1 && t >= c.ms[f]) t -= c.ms[f++];
  int w = large ? c.lw : c.sw, h = large ? c.lh : c.sh;
  drawSprite((large ? c.lrgb : c.srgb) + f * w * h, (large ? c.la : c.sa) + f * w * h, w, h, cx - w / 2, bottom - h, alpha, flip);
}
#else
bool hasChar() { return false; }
#endif

// ---------------- Audio: ES8311 codec ----------------
static void esW(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(ES8311_ADDR);
  Wire.write(reg); Wire.write(val);
  Wire.endTransmission();
}

bool es8311Init() {
  Wire.beginTransmission(ES8311_ADDR);
  bool found = (Wire.endTransmission() == 0);
  if (found) {
    esW(0x00, 0x1F); delay(20); esW(0x00, 0x00);
    esW(0x45, 0x00);
    esW(0x01, 0x30); esW(0x02, 0x00); esW(0x03, 0x10); esW(0x16, 0x24);
    esW(0x04, 0x10); esW(0x05, 0x00); esW(0x0B, 0x00); esW(0x0C, 0x00);
    esW(0x10, 0x1F); esW(0x11, 0x7F);
    esW(0x00, 0x80);                  // slave mode, power on
    esW(0x01, 0x3F);                  // clocks on, MCLK from pin (256*fs)
    esW(0x06, 0x03); esW(0x07, 0x00); esW(0x08, 0xFF);
    esW(0x09, 0x0C); esW(0x0A, 0x0C); // I2S, 16 bit
    esW(0x13, 0x10); esW(0x1B, 0x0A); esW(0x1C, 0x6A);
    esW(0x0D, 0x01); esW(0x0E, 0x02); esW(0x12, 0x00); esW(0x14, 0x1A);
    esW(0x15, 0x40); esW(0x17, 0xBF); esW(0x37, 0x08);
    esW(0x32, 0xBF);                  // DAC volume 0 dB
    esW(0x31, 0x00);                  // unmute
  }
  return found;
}

#define SR 16000
static int16_t abuf[256 * 2];

// square-ish chiptune voice with a quick decay
void playTone(float freq, int ms, float vol) {
  int total = SR * ms / 1000;
  float phase = 0, inc = freq / SR;
  int done = 0;
  while (done < total) {
    int n = min(256, total - done);
    for (int i = 0; i < n; i++) {
      float t = (float)(done + i) / total;
      float env = (t < 0.03f) ? t / 0.03f : 1.0f - 0.6f * t;
      int16_t s = 0;
      if (freq > 0) s = (int16_t)(sinf(phase * 2 * PI) * env * vol * 15000);
      phase += inc; if (phase >= 1) phase -= 1;
      abuf[i * 2] = s; abuf[i * 2 + 1] = s;
    }
    i2s.write((uint8_t*)abuf, n * 4);
    done += n;
    if (!ringing && previewTune < 0 && beepFreq == 0 && ms > 200) break;   // stop promptly
  }
}

void silence(int ms) {
  memset(abuf, 0, sizeof(abuf));
  int total = SR * ms / 1000;
  while (total > 0) { int n = min(256, total); i2s.write((uint8_t*)abuf, n * 4); total -= n; }
}

// Alarm tunes, all original: {frequency, length in 1/16 notes}. Which one plays
// is chosen on the settings page; the last choice adds Clocky's voice.
struct Note { int freq, len; };
const Note TUNE_SUNRISE[] = {
  {659,2},{784,2},{1047,2},{784,2},{659,2},{784,2},{1047,4},
  {1175,2},{1047,2},{880,2},{698,2},{784,4},{0,2},
  {659,1},{784,1},{1047,1},{1319,1},{1175,2},{988,2},{1047,6},{0,4}
};
const Note TUNE_BELLS[] = {
  {1047,2},{1319,2},{1568,4},{1319,2},{1047,2},{1568,4},{0,2},
  {1175,2},{1397,2},{1760,4},{1397,2},{1175,2},{1760,4},{0,4}
};
const Note TUNE_BOUNCE[] = {
  {523,1},{659,1},{784,1},{1047,1},{784,1},{659,1},{523,2},
  {587,1},{740,1},{880,1},{1175,1},{880,1},{740,1},{587,2},{0,2}
};
const Note TUNE_GENTLE[] = {
  {784,4},{659,4},{880,4},{784,4},{0,2},{988,4},{880,4},{1047,8},{0,6}
};
struct Tune { const char* name; const Note* notes; int count; };
#define TUNE(name, t) {name, t, sizeof(t) / sizeof(t[0])}
const Tune TUNES[] = {TUNE("Sunrise", TUNE_SUNRISE), TUNE("Bells", TUNE_BELLS), TUNE("Bounce", TUNE_BOUNCE), TUNE("Gentle", TUNE_GENTLE)};
const int TUNE_COUNT = sizeof(TUNES) / sizeof(TUNES[0]);
const int SOUND_VOICE = TUNE_COUNT;        // alarm sound choice after the tunes: Clocky speaks, with Sunrise in between
volatile int alarmSound = 0;
volatile bool ringMute = false;            // the tune pauses while Clocky speaks
volatile int musicKind = -1;               // the music playing (MUSIC_...), -1 = none
volatile bool musicPause = false;          // Clocky is listening or talking: the music waits
volatile bool musicHeld = false;           // PAUSE on the MUSIC screen: the music waits where it is
bool musicAmp = false;                     // the amplifier is on for the music

// Soft bells for the alarm tunes: each note rings on and dies away while the next one
// starts; long notes get a quiet note an octave below. Melodies play an octave lower
// than written, which sounds warmer on the small speaker.
struct Bell { float phase, inc, amp, decay; };
Bell bells[6];
int bellNext = 0;
float bellTab[512];

void bellStrike(float freq, float amp, float seconds) {
  if (!bellTab[128]) for (int i = 0; i < 512; i++) bellTab[i] = sinf(i * 2 * PI / 512);
  Bell& b = bells[bellNext++ % 6];
  b.phase = 0; b.inc = freq * 512 / SR; b.amp = amp; b.decay = expf(-1.0f / (SR * seconds));
}
void bellsQuiet() { for (Bell& b : bells) b.amp = 0; }

// plays `ms` of whatever is ringing; false as soon as `go` says stop
bool bellRender(int ms, float vol, bool (*go)()) {
  int total = SR * ms / 1000;
  for (int done = 0; done < total; done += 256) {
    int n = min(256, total - done);
    for (int i = 0; i < n; i++) {
      float v = 0;
      for (Bell& b : bells) {
        if (b.amp < 0.0005f) continue;
        int k = (int)b.phase;
        v += b.amp * (bellTab[k & 511] + 0.3f * b.amp * bellTab[(k * 2) & 511] + 0.08f * bellTab[(k * 3) & 511]);
        b.phase += b.inc; if (b.phase >= 512 * 256) b.phase -= 512 * 256;
        b.amp *= b.decay;
      }
      int16_t s = (int16_t)constrain(v * vol * 13000, -32000.0f, 32000.0f);
      abuf[i * 2] = s; abuf[i * 2 + 1] = s;
    }
    i2s.write((uint8_t*)abuf, n * 4);
    if (go && !go()) return false;
  }
  return true;
}

bool playBellTune(const Tune& tune, float vol, bool (*go)()) {
  const int sixteenth = 120;                                         // ms
  for (int i = 0; i < tune.count; i++) {
    const Note& n = tune.notes[i];
    if (n.freq > 0) {
      bellStrike(n.freq / 2.0f, 1.0f, 0.9f);
      if (n.len >= 4) bellStrike(n.freq / 4.0f, 0.35f, 1.6f);       // a soft low note under the long ones
    }
    if (!bellRender(n.len * sixteenth, vol, go)) return false;
  }
  return true;
}

int previewWhich = -1;
bool previewGo() { return previewTune == previewWhich && !ringing; }
bool ringGo() { return ringing && !ringMute; }

void audioTask(void*) {
  for (;;) {
    if (previewTune >= 0 && !ringing) {                 // one round of a tune, picked on the MORE screen
      int which = previewTune;
      const Tune& tune = TUNES[which];
      digitalWrite(PIN_AMP_EN, LOW);
      previewWhich = which;
      if (playBellTune(tune, 0.7f * volAlarm, previewGo)) bellRender(700, 0.7f * volAlarm, previewGo);
      bellsQuiet();
      if (previewTune == which) previewTune = -1;
      silence(40);
      if (!ringing) digitalWrite(PIN_AMP_EN, HIGH);
    } else if (beepFreq) {
      int f = beepFreq; beepFreq = 0;
      digitalWrite(PIN_AMP_EN, LOW);
      playTone(f, 60, 0.35f * volAlarm);
      silence(40);
      if (!ringing && musicKind < 0) digitalWrite(PIN_AMP_EN, HIGH);
    } else if (ringing) {
      digitalWrite(PIN_AMP_EN, LOW);
      const Tune& tune = TUNES[alarmSound < TUNE_COUNT ? alarmSound : 0];
      float vol = min(1.0f, 0.25f + (millis() - ringStartMs) / 30000.0f) * volAlarm;   // louder over 30 s
      if (playBellTune(tune, vol, ringGo)) bellRender(700, vol, ringGo);   // the last notes ring out
      else bellsQuiet();                                            // stopped, or Clocky's turn to speak
      while (ringing && ringMute) vTaskDelay(pdMS_TO_TICKS(20));
      if (!ringing) { bellsQuiet(); silence(40); digitalWrite(PIN_AMP_EN, HIGH); }
    } else if (musicKind >= 0 && !musicPause && !musicHeld) {
      if (!musicAmp) { digitalWrite(PIN_AMP_EN, LOW); musicAmp = true; }
      musicBlock();
    } else {
      if (musicAmp) { silence(40); digitalWrite(PIN_AMP_EN, HIGH); musicAmp = false; }
      vTaskDelay(pdMS_TO_TICKS(15));
    }
  }
}

void beep(int f = 1500) { if (audioOk && !ringing) beepFreq = f; }

// ---------------- Touch: FT6336, read directly over I2C ----------------
// the touch panel reports roughly 240 x 320 upright
void mapTouch(const TouchCal& c, int rx, int ry, int& x, int& y) {
  int u = c.swap ? ry : rx, v = c.swap ? rx : ry;
  x = constrain((int)lroundf(c.ax * u + c.bx), 0, SW - 1);
  y = constrain((int)lroundf(c.ay * v + c.by), 0, SH - 1);
}

// The panel is read in its own task every 15 ms, so even a quick tap is seen
// while the screen is busy drawing. Everything else asks readTouch(), which
// only looks at what that task last saw.
volatile bool tDown = false;
volatile int tX = 0, tY = 0, tPressX = 0, tPressY = 0;
volatile uint32_t tPresses = 0;  // counts finger-down moments; the loop compares it to spot a new tap

bool readTouchPanel(int& x, int& y) {
  Wire.beginTransmission(FT6336_ADDR);
  Wire.write(0x02);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(FT6336_ADDR, 5) != 5) return false;
  uint8_t n = Wire.read() & 0x0F, xh = Wire.read(), xl = Wire.read(), yh = Wire.read(), yl = Wire.read();
  if (n == 0 || n > 2) return false;
  rawX = ((xh & 0x0F) << 8) | xl; rawY = ((yh & 0x0F) << 8) | yl;
  mapTouch(tcal, rawX, rawY, x, y);
  return true;
}

void touchTask(void*) {
  bool prev = false;
  for (;;) {
    int x, y;
    bool down = readTouchPanel(x, y);
    if (down) { tX = x; tY = y; }
    if (down && !prev) { tPressX = x; tPressY = y; tPresses++; }
    tDown = down; prev = down;
    vTaskDelay(pdMS_TO_TICKS(15));
  }
}

bool readTouch(int& x, int& y) {
  x = tX; y = tY;
  return tDown;
}

// ---------------- Helpers ----------------
bool timeValid(time_t now) { return now > 1700000000; }

bool isNight(const tm& t) {
  if (NIGHT_START_HOUR > NIGHT_END_HOUR)
    return t.tm_hour >= NIGHT_START_HOUR || t.tm_hour < NIGHT_END_HOUR;
  return t.tm_hour >= NIGHT_START_HOUR && t.tm_hour < NIGHT_END_HOUR;
}

// the hour before night and the first hour of the day get a warm sky
bool isGolden(const tm& t) {
  return t.tm_hour == (NIGHT_START_HOUR + 23) % 24 || t.tm_hour == NIGHT_END_HOUR;
}

void saveAlarm() {
  prefs.putInt("h", alarmH); prefs.putInt("m", alarmM); prefs.putBool("on", alarmOn);
  prefs.putUChar("days", alarmDays);
}

static const char* const DAY1[7] = {"S", "M", "T", "W", "T", "F", "S"};
static const char* const DAY3[7] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
bool isWeekend(int wd) { return wd == 0 || wd == 6; }

// weekday of the next ring, or -1 when no day is switched on
int nextAlarmDay(const tm& t) {
  for (int i = 0; i <= 7; i++) {
    int wd = (t.tm_wday + i) % 7;
    bool later = i > 0 || t.tm_hour * 60 + t.tm_min < alarmH * 60 + alarmM;
    if (later && ((alarmDays >> wd) & 1)) return wd;
  }
  return -1;
}

void setClock(time_t now, bool withDate) {
  timeval tv = {now, 0};
  settimeofday(&tv, nullptr);
  dateKnown = withDate;
}

void onNtpSync(timeval*) { dateKnown = true; }

// ---------------- Characters and icons ----------------
// mood: 0 = awake, 1 = blinking, 2 = cheering
void drawSun(float cx, float cy, float r, float spin, RGB body, RGB rays, int mood) {
  for (int i = 0; i < 8; i++) {
    float a = spin + i * PI / 4;
    disc(cx + cosf(a) * r * 1.46f, cy + sinf(a) * r * 1.46f, r * 0.21f, rays);
  }
  disc(cx, cy, r, body);
  float ex = r * 0.33f, ey = cy - r * 0.17f, er = r * 0.125f;
  if (mood == 2) {
    disc(cx, cy + r * 0.18f, r * 0.36f, NAVY);                                  // open mouth
    rrect(cx - r * 0.45f, cy - r * 0.25f, r * 0.9f, r * 0.43f, 0, body);
    for (int s = -1; s <= 1; s += 2) {                                          // happy eyes
      capsule(cx + s * ex - er * 1.5f, ey + er, cx + s * ex, ey - er, er * 0.55f, NAVY);
      capsule(cx + s * ex, ey - er, cx + s * ex + er * 1.5f, ey + er, er * 0.55f, NAVY);
    }
  } else {
    arcStroke(cx, cy + r * 0.05f, r * 0.42f, 30, 150, r * 0.055f, NAVY);        // smile
    for (int s = -1; s <= 1; s += 2) {
      if (mood == 1) capsule(cx + s * ex - er, ey, cx + s * ex + er, ey, er * 0.4f, NAVY);
      else disc(cx + s * ex, ey, er, NAVY);
    }
  }
}

void drawMoon(float cx, float cy, float r, RGB skyCol, float t) {
  disc(cx, cy, r, MOON);
  disc(cx + r * 0.46f, cy - r * 0.33f, r * 0.83f, skyCol);                      // crescent
  arcStroke(cx - r * 0.55f, cy + r * 0.02f, r * 0.17f, 20, 160, r * 0.05f, NAVY); // sleeping eye
  for (int i = 0; i < 2; i++) {                                                 // floating z z
    float ph = fmodf(t * 0.25f + i * 0.5f, 1.0f);
    label("z", cx - r * 1.3f - ph * 10, cy - r * 0.2f - ph * 14, mix(skyCol, MOON, 0.7f * (1 - ph)));
  }
}

void drawCloud(float x, float y, float s, RGB c) {
  disc(x, y, 10 * s, c); disc(x + 13 * s, y - 6 * s, 13 * s, c); disc(x + 28 * s, y, 10 * s, c);
  rrect(x - 8 * s, y, 44 * s, 10 * s, 5 * s, c);
}

void drawBell(float x, float y, RGB c) {
  disc(x, y - 3, 6, c);
  rrect(x - 6, y - 3, 13, 9, 1, c);
  rrect(x - 8.5f, y + 5, 18, 3.4f, 1.7f, c);
  disc(x, y + 10.5f, 2.2f, c);
}

void drawChevron(float cx, float cy, bool up, RGB c) {
  float d = up ? -1 : 1;
  capsule(cx - 8, cy - 4 * d, cx, cy + 4 * d, 2.2f, c);
  capsule(cx, cy + 4 * d, cx + 8, cy - 4 * d, 2.2f, c);
}

// pill-shaped button with a soft drop shadow
void pill(float x, float y, float w, float h, RGB c, int shadowAlpha = 64) {
  if (shadowAlpha) rrect(x, y + 3, w, h, h / 2, NAVY, shadowAlpha);
  rrect(x, y, w, h, h / 2, c);
}

// ---------------- Weather ----------------
// One small request a day to open-meteo.com (free, no account needed):
// today's kind of weather, lowest and highest temperature, chance of rain.
struct Weather { bool ok; int day; int code; float tmin, tmax; int rain; };
Weather wx = {false, -1, 0, 0, 0, 0};
float wxLat = WEATHER_LAT, wxLon = WEATHER_LON;   // can be changed on the settings page
uint32_t wxTryMs = 0;
enum { WX_CLEAR, WX_PARTLY, WX_CLOUD, WX_FOG, WX_RAIN, WX_SNOW, WX_THUNDER };

// the number after "key":[ in the reply, looking from `from`
float jsonNum(const String& body, int from, const char* key) {
  String k = String("\"") + key + "\":[";
  int i = body.indexOf(k, from);
  return i < 0 ? NAN : body.substring(i + k.length()).toFloat();
}

// ---------------- Power saver ----------------
// One switch on the clock (MORE > Power: Saver). On: a dimmer screen, the screen off at
// night until it is touched, and Wi-Fi switched on only while something needs it.
bool powerSave = false;
volatile uint32_t netUseMs = 0;                                    // the last time something used the network
volatile int netBusy = 0;                                          // network calls going on right now
extern String wifiSsid;

bool netUp() { return WiFi.status() == WL_CONNECTED; }

// starts connecting if Wi-Fi is off; does not wait
void netWake() {
  netUseMs = millis();
  if (powerSave && !netUp() && wifiSsid.length() && WiFi.getMode() == WIFI_OFF) wifiConnect();
}

// waits up to `timeout` ms for Wi-Fi; true when connected
bool netWait(uint32_t timeout = 10000) {
  netWake();
  for (uint32_t t0 = millis(); !netUp() && millis() - t0 < timeout;) { delay(50); netWake(); }   // netWake: Wi-Fi may have been switched off meanwhile
  netUseMs = millis();
  return netUp();
}

// put at the top of anything that talks to the network: keeps Wi-Fi on until it is done
struct NetUse {
  NetUse() { __atomic_fetch_add(&netBusy, 1, __ATOMIC_SEQ_CST); netWait(); }   // atomic: several tasks use the network
  ~NetUse() { __atomic_fetch_sub(&netBusy, 1, __ATOMIC_SEQ_CST); netUseMs = millis(); }
};

// ---------------- Music: radio, lullabies and soothing sounds, with a sleep timer ----------------
// Started from the MUSIC tab or by asking Clocky ("play rain sounds for 20 minutes"). The
// radio streams MP3 (decoded by libhelix); the other sounds are made here, so they work
// without Wi-Fi. The last minute fades out. The lullabies are traditional melodies.
// The radio has a list of stations (stations.h, "play jazz"); "Card" plays the .mp3 files in /music on the
// TF card (or, without a card, in the flash's FAT partition), next / previous / shuffle.
// Both go through the same decoder and ring buffer. (The kinds, MUSIC_NAMES and MUSIC_WORDS are in music_logic.h.)
volatile uint32_t musicEndMs = 0;
volatile int pendingMusic = MUSIC_OFF;                              // asked for in Clocky's reply: starts after it speaks
PlayCmd pendingCmd = {MUSIC_RADIO, -2, 0, PLAY_NONE, false};
String radioUrl = RADIO_URL;                                        // the station from the settings page
volatile int radioStation = -1;                                     // index in STATIONS, -1 = radioUrl (the default)
volatile uint32_t radioGen = 0;                                     // changes when another station is picked: the radio task reconnects
volatile bool ringFlush = false;                                    // the audio task drops what is buffered (a skipped track, a new station)
volatile int rbStartMinutes = 0;                                    // set by the station search task: loop() starts the radio for this long
volatile int localSkip = 0, localShuffleReq = 0;                    // asked of the card task: +1 next, -1 previous; 1 shuffle on, 2 off
volatile bool localShuffle = false;
volatile bool rbWanted = false;                                     // a station search is running and its result should play
char localTitle[48] = "", localStatus[48] = "";
const uint32_t MUSIC_FADE_MS = 60000;

struct HomeTrack { char id[16]; char title[48]; bool yt; };      // a song from the Pi: its library, or YouTube
const int HOME_MAX = 20;
HomeTrack homeQ[HOME_MAX];
volatile int homeN = 0, homePos = 0;
volatile bool homeActive = false, homeBusy = false;             // the radio plays the songs found / a search is running

void musicStart(int kind, int minutes) {
  localStatus[0] = 0;
  musicEndMs = millis() + constrain(minutes, 1, 180) * 60000UL;
  musicKind = constrain(kind, 0, MUSIC_KINDS - 1);
  musicHeld = false;
}
void musicStop() { musicKind = MUSIC_OFF; musicHeld = false; rbWanted = false; rbStartMinutes = 0; homeActive = false; }
void musicSetVolume(float v) { volVoice = constrain(lroundf(v * 10), 0L, 10L) / 10.0f; prefs.putFloat("vol_v", volVoice); }   // steps of 10 %, the voice's volume too
int musicMinutesLeft() { return musicKind < 0 ? 0 : (int)((musicEndMs - millis() + 59999) / 60000); }

// ---- search for a station by genre or name on Radio Browser, in a task (never on loop()) ----
String rbUrl, rbName;                                               // the station found; used while rbActive
volatile bool rbActive = false, rbBusy = false;
char rbQuery[48] = "";
int rbMinutes = 30;

void rbTask(void*) {
  char url[200], name[48], enc[160];
  bool found = false;
  {
    NetUse use;
    if (netUp()) {
      urlEncode(rbQuery, enc, sizeof(enc));
      for (int pass = 0; pass < 2 && !found; pass++) {              // first as a genre tag, then as part of a name
        String api = String("https://all.api.radio-browser.info/json/stations/search?") + (pass ? "name=" : "tag=") + enc +
                     "&codec=MP3&hidebroken=true&lastcheckok=1&order=clickcount&reverse=true&limit=8";
        NetworkClientSecure tls;
        tls.useBuiltinCACertBundle();
        HTTPClient http;
        http.setConnectTimeout(5000); http.setTimeout(8000);
        if (!http.begin(tls, api)) continue;
        http.setUserAgent("alarm-clock");
        if (http.GET() == 200 && http.getSize() < 60000) {
          String body = http.getString();
          found = rbParseFirst(body.c_str(), url, sizeof(url), name, sizeof(name));
        }
        http.end();
      }
    }
  }
  rbActive = false;                                                 // radioTask must not read rbUrl while it changes; a failed search leaves the usual station
  if (found) { rbUrl = url; rbName = name; rbActive = true; Serial.printf("radio search \"%s\": %s\n", rbQuery, name); }
  else Serial.printf("radio search \"%s\": nothing found, the usual station instead\n", rbQuery);
  radioGen++; ringFlush = true;
  if (rbWanted) rbStartMinutes = rbMinutes;
  rbWanted = false;
  rbBusy = false;
  vTaskDelete(nullptr);
}
void rbSearch(const char* q, int minutes) {
  if (rbBusy) return;
  rbBusy = true; rbWanted = true; rbMinutes = minutes;
  snprintf(rbQuery, sizeof(rbQuery), "%s", q);
  xTaskCreatePinnedToCore(rbTask, "rbsearch", 16384, nullptr, 1, nullptr, 0);
}

// ---- the family's songs on the Raspberry Pi (and YouTube through it), searched in a task ----
// "play tyla": the Pi's music library first, then YouTube (in kid mode the Pi only lets through what passed its
// suitability check), then Radio Browser. The songs found play one after another; next / previous step through them.
extern String schedUrl, schedToken;                                 // the Pi's address and token, from the settings page
char homeQuery[48] = "";
int homeMinutes = 30;

bool homeReady() { return schedUrl.length() && schedToken.length(); }
String homeBase() { String b = schedUrl; while (b.endsWith("/")) b.remove(b.length() - 1); return b; }
String homeTrackUrl(int k) { return homeBase() + (homeQ[k].yt ? "/clocky/yt/stream?id=" : "/clocky/music/stream?id=") + homeQ[k].id; }
void homeHeaders(HTTPClient& http) { http.addHeader("X-Clocky-Token", schedToken); http.addHeader("X-Clocky-Mode", "kid"); }   // the children's clock

// asks the Pi for songs: fills homeFound, returns how many
HomeTrack homeFound[HOME_MAX];                                     // a search's songs, before they replace the list
int homeFetch(const String& path, bool yt) {
  HomeTrack* q = homeFound;
  NetworkClient client;
  HTTPClient http;
  http.setConnectTimeout(3000); http.setTimeout(12000);            // a YouTube search takes a few seconds
  http.useHTTP10(true);                                             // no chunks (see azPost)
  if (!http.begin(client, homeBase() + path)) return 0;
  homeHeaders(http);
  int code = http.GET(), n = 0;
  String body = code == 200 ? http.getString() : "";
  http.end();
  if (code != 200) { Serial.printf("home music: %s HTTP %d\n", yt ? "YouTube" : "library", code); return 0; }
  for (const char* p = body.c_str(); n < HOME_MAX && (p = strchr(p, '{')); ) {   // [{"id":..,"title":..}, ...]
    const char* e = strchr(p, '}');
    if (!e) break;
    if (jsonStr(p, e, "id", q[n].id, sizeof(q[n].id))) {
      q[n].title[0] = 0;
      if (!jsonStr(p, e, "title", q[n].title, sizeof(q[n].title)) && !q[n].title[0]) strcpy(q[n].title, "Song");   // a long title is cut
      q[n].yt = yt; n++;
    }
    p = e + 1;
  }
  return n;
}

void homeTask(void*) {
  char enc[160];
  urlEncode(homeQuery, enc, sizeof(enc));
  int n = 0;
  {
    NetUse use;
    if (netUp()) {
      n = homeFetch(String("/clocky/music/search?q=") + enc, false);
      if (!n && homeQuery[0]) n = homeFetch(String("/clocky/yt/search?q=") + enc, true);
    }
  }
  bool wanted = rbWanted;                                           // not stopped meanwhile
  rbWanted = false;
  if (n && wanted) {
    homeActive = false;                                             // radioTask must not read the list while it changes
    memcpy(homeQ, homeFound, n * sizeof(HomeTrack)); homeN = n; homePos = 0;
    rbActive = false; homeActive = true;
    Serial.printf("home music \"%s\": %d songs, first \"%s\"%s\n", homeQuery, n, homeFound[0].title, homeFound[0].yt ? " (YouTube)" : "");
    radioGen++; ringFlush = true;
    rbStartMinutes = homeMinutes;
  } else if (wanted && homeQuery[0]) {
    Serial.printf("home music \"%s\": nothing, searching the radio stations\n", homeQuery);
    rbSearch(homeQuery, homeMinutes);
  }
  homeBusy = false;
  vTaskDelete(nullptr);
}
void homeSearch(const char* q, int minutes) {
  if (homeBusy) return;
  homeBusy = true; rbWanted = true; homeMinutes = minutes;
  snprintf(homeQuery, sizeof(homeQuery), "%s", strcmp(q, "home") ? q : "");   // [PLAY home]: the whole library
  xTaskCreatePinnedToCore(homeTask, "homesearch", 12288, nullptr, 1, nullptr, 0);
}

// ---- the radio: a task reads the stream and decodes it into a ring buffer, 16 kHz mono ----
const int RADIO_BUF = SR * 10;                                     // 10 s of sound
volatile bool radioFilling = true;                                 // waiting for enough sound before playing on
volatile uint32_t radioUnderruns = 0;
int16_t* radioBuf = nullptr;
volatile uint32_t radioHead = 0, radioTail = 0;                    // written by the radio task, read by the audio task
volatile bool radioTaskOn = false;
float rsAcc = 0, rsPhase = 0; int rsN = 0;

// decoded MP3 frames: mixed to mono and averaged down to 16 kHz
void radioPcm(MP3FrameInfo& info, short* pcm, size_t len, void*) {
  int ch = max(1, info.nChans);
  float step = info.samprate / (float)SR;                          // input samples per output sample
  for (size_t i = 0; i + ch <= len; i += ch) {
    rsAcc += ch == 2 ? (pcm[i] + pcm[i + 1]) * 0.5f : pcm[i];
    rsN++;
    if ((rsPhase += 1) < step) continue;
    rsPhase -= step;
    while (radioHead - radioTail >= RADIO_BUF && musicUsesRing(musicKind)) vTaskDelay(pdMS_TO_TICKS(5));   // full: wait
    radioBuf[radioHead % RADIO_BUF] = (int16_t)(rsAcc / rsN);
    radioHead++;
    rsAcc = 0; rsN = 0;
  }
}

void radioTask(void*) {
  static uint8_t chunk[1024];
  MP3DecoderHelix* mp3 = new MP3DecoderHelix(radioPcm);
  int fails = 0;
  while (musicKind == MUSIC_RADIO) {
    bool ok = false;
    uint32_t gen = radioGen;
    bool searched = rbActive;                                       // playing what a station search found
    String url = searched ? rbUrl : radioStation >= 0 && radioStation < STATION_COUNT ? String(STATIONS[radioStation].url) : radioUrl;
    bool home = homeActive; int hpos = homePos;
    if (home) url = homeTrackUrl(hpos);
    {
      NetUse use;                                                   // keeps Wi-Fi on while it plays
      if (netUp()) {
        WiFi.setSleep(false);                                       // Wi-Fi power saving makes the stream stutter
        NetworkClient plain;
        NetworkClientSecure tls;
        tls.useBuiltinCACertBundle();
        HTTPClient http;
        http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
        http.setConnectTimeout(5000); http.setTimeout(8000);
        if (url.startsWith("https") ? http.begin(tls, url) : http.begin(plain, url)) {
          http.setUserAgent("alarm-clock");
          if (home) homeHeaders(http);
          int code = http.GET();
          if (code == 200) {
            ok = true; fails = 0;
            mp3->begin();
            NetworkClient* s = http.getStreamPtr();
            Serial.println("radio: playing");
            for (uint32_t last = millis(); musicKind == MUSIC_RADIO && gen == radioGen && http.connected() && millis() - last < 8000;) {
              int n = s->available();
              if (n <= 0) { vTaskDelay(pdMS_TO_TICKS(5)); continue; }
              n = s->read(chunk, min(n, (int)sizeof(chunk)));
              if (n > 0) { mp3->write(chunk, n); last = millis(); netUseMs = last; }
            }
            mp3->end();
          } else Serial.printf("radio: HTTP %d\n", code);
          http.end();
        }
      }
    }
    // a song ended, the next one (the list goes round)
    if (home && ok && homeActive && gen == radioGen && musicKind == MUSIC_RADIO && homeN > 0) { homePos = (hpos + 1) % homeN; radioGen++; }
    if (!ok && ++fails >= 2 && musicKind == MUSIC_RADIO) {
      if (home && homeActive && gen == radioGen) {
        Serial.println("radio: the Pi's song does not play, the usual station instead");
        homeActive = false; fails = 0; radioGen++;
      } else
      if (searched && rbActive && gen == radioGen) {                // the station a search found does not play: the usual one instead
        Serial.println("radio: the station found does not play, the usual one instead");
        rbActive = false; fails = 0; radioGen++;
      } else {                                                      // no Wi-Fi or no station: the ocean instead
        Serial.println("radio: no stream, playing the ocean instead");
        musicKind = MUSIC_OCEAN;
      }
    }
    if (musicKind == MUSIC_RADIO && gen == radioGen) vTaskDelay(pdMS_TO_TICKS(2000));   // dropped: try again
  }
  WiFi.setSleep(true);
  delete mp3;
  radioTaskOn = false;
  vTaskDelete(nullptr);
}

// ---- the card: /music/*.mp3 on the TF card (SDMMC, 1-bit), else on the flash's FAT partition ----
#define PIN_SD_CLK 38      // LCDWIKI ES3C28P TF slot (SDMMC): CLK 38, CMD 40, D0 39
#define PIN_SD_CMD 40
#define PIN_SD_D0  39
#define LOCAL_NAME 64
struct LocalName { char s[LOCAL_NAME]; };
LocalName* localNames = nullptr;                                    // file names in /music, sorted
int localCount = 0;
fs::FS* localFs = nullptr;
bool sdMounted = false;
Playlist playlist;

static int localNameCmp(const void* a, const void* b) { return strcasecmp(((const LocalName*)a)->s, ((const LocalName*)b)->s); }

int localScanDir(fs::FS& fs) {
  File dir = fs.open("/music");
  if (!dir || !dir.isDirectory()) return 0;
  int n = 0;
  for (File e = dir.openNextFile(); e && n < PLAYLIST_MAX; e = dir.openNextFile()) {
    const char* name = e.name();
    if (!e.isDirectory() && isMusicFileName(name) && strlen(name) < LOCAL_NAME) strcpy(localNames[n++].s, name);
    e.close();
  }
  dir.close();
  qsort(localNames, n, sizeof(LocalName), localNameCmp);
  return n;
}

// mounts the card (or the flash) and lists the files; false = nothing to play (localStatus says why)
bool localOpen() {
  if (!localNames) localNames = (LocalName*)allocBig(PLAYLIST_MAX * sizeof(LocalName));
  if (!localNames) { strcpy(localStatus, "Out of memory"); return false; }
  if (sdMounted) { SD_MMC.end(); sdMounted = false; }               // a card may have been swapped
  SD_MMC.setPins(PIN_SD_CLK, PIN_SD_CMD, PIN_SD_D0);
  bool card = SD_MMC.begin("/sdcard", true, false, 20000) && SD_MMC.cardType() != CARD_NONE;
  sdMounted = card;
  localCount = 0;
  if (card) { localFs = &SD_MMC; localCount = localScanDir(SD_MMC); }
  if (!localCount && FFat.begin(false)) { localFs = &FFat; localCount = localScanDir(FFat); }
  if (!localCount) { strcpy(localStatus, card ? "No .mp3 files in /music" : "No card or music"); return false; }
  playlist.reset(localCount, localShuffle, esp_random() | 1);
  Serial.printf("card: %d files from %s\n", localCount, localFs == &SD_MMC ? "the TF card" : "flash");
  return true;
}

void localTask(void*) {
  static uint8_t chunk[1024];
  MP3DecoderHelix* mp3 = new MP3DecoderHelix(radioPcm);
  int bad = 0;
  if (localOpen()) {
    while (musicKind == MUSIC_LOCAL) {
      if (localShuffleReq) { playlist.setShuffle(localShuffleReq == 1); localShuffleReq = 0; }
      char path[LOCAL_NAME + 8];
      snprintf(path, sizeof(path), "/music/%s", localNames[playlist.current()].s);
      File f = localFs->open(path);
      uint32_t before = radioHead;
      if (f) {
        snprintf(localTitle, sizeof(localTitle), "%s", localNames[playlist.current()].s);
        char* dot = strrchr(localTitle, '.'); if (dot) *dot = 0;
        Serial.printf("card: %s\n", path);
        mp3->begin();
        while (musicKind == MUSIC_LOCAL && !localSkip && !localShuffleReq && f.available()) {
          int n = f.read(chunk, sizeof(chunk));
          if (n <= 0) break;
          mp3->write(chunk, n);
          vTaskDelay(1);                                              // let the lower priority tasks run
        }
        mp3->end();
        f.close();
      }
      if (musicKind != MUSIC_LOCAL) break;
      if (localShuffleReq) continue;                                // same track goes on in the new order
      int skip = localSkip; localSkip = 0;
      if (!skip && radioHead - before < (uint32_t)SR) {             // under a second came out: unreadable file or card pulled
        if (++bad >= min(localCount, 5)) { strcpy(localStatus, "Cannot read the files"); break; }
      } else bad = 0;
      if (skip < 0) playlist.prev(); else playlist.next();
      if (skip) ringFlush = true;
    }
  }
  if (musicKind == MUSIC_LOCAL) {                                   // nothing to play: the ocean instead, like the radio
    Serial.printf("card: %s, playing the ocean instead\n", localStatus);
    musicKind = MUSIC_OCEAN;
  }
  localTitle[0] = 0;
  delete mp3;
  radioTaskOn = false;
  vTaskDelete(nullptr);
}

// ---- controls shared by the screen, the voice and the serial port ----
void musicSetStation(int idx) {
  rbActive = false;
  homeActive = false;
  radioStation = idx;
  prefs.putChar("stn", (int8_t)idx);
  radioGen++;                                                       // a running radio reconnects to it
  if (musicKind == MUSIC_RADIO) ringFlush = true;
}
void musicSetShuffle(bool on) { localShuffle = on; prefs.putBool("shuf", on); if (musicKind == MUSIC_LOCAL) localShuffleReq = on ? 1 : 2; }
void musicStep(int dir) {                                           // next / previous track, or station
  if (musicKind == MUSIC_LOCAL) localSkip = dir;
  // the songs from the Pi
  else if (homeActive && homeN > 0) { homePos = (homePos + dir + homeN) % homeN; radioGen++; if (musicKind == MUSIC_RADIO) ringFlush = true; }
  else musicSetStation(stationStep(radioStation, dir));
}
const char* radioStationName() {
  if (homeActive) return homeQ[homePos].title;
  int s = radioStation; if (rbActive) return rbName.c_str(); return s >= 0 && s < STATION_COUNT ? STATIONS[s].name : "My station"; }

// what Clocky, the serial port or a button asked for
void musicApply(const PlayCmd& c, int defaultMinutes) {
  int minutes = c.minutes > 0 ? c.minutes : defaultMinutes;
  // a name is looked for on the Pi first
  if (c.query[0] && c.kind == MUSIC_RADIO && c.station < 0 && !c.action && homeReady()) { homeSearch(c.query, minutes); return; }
  if (c.query[0] && c.kind == MUSIC_RADIO && c.station < 0 && !c.action) { rbSearch(c.query, minutes); return; }   // a genre or name: search Radio Browser
  if (c.action == PLAY_SHUFFLE_ON || c.action == PLAY_SHUFFLE_OFF) musicSetShuffle(c.action == PLAY_SHUFFLE_ON);
  bool step = c.action == PLAY_NEXT || c.action == PLAY_PREV;
  if (step && !c.explicitKind && musicUsesRing(musicKind)) { musicStep(c.action == PLAY_NEXT ? 1 : -1); return; }
  if (c.station >= 0) musicSetStation(c.station);
  if (musicKind == c.kind && (c.kind == MUSIC_LOCAL || (c.kind == MUSIC_RADIO && c.station >= 0))) {   // already on it: change, do not restart
    if (c.minutes > 0) musicEndMs = millis() + minutes * 60000UL;
    if (step && c.kind == MUSIC_LOCAL) localSkip = c.action == PLAY_NEXT ? 1 : -1;
    return;
  }
  musicStart(c.kind, minutes);
}

// ---- the sounds made here ----
static uint32_t rng = 22222;
static inline float white() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (int32_t)rng / 2147483648.0f; }

float pinkB0 = 0, pinkB1 = 0, pinkB2 = 0;
static inline float pink() {                                       // Paul Kellet's economy pink noise
  float w = white();
  pinkB0 = 0.99765f * pinkB0 + w * 0.0990460f;
  pinkB1 = 0.96300f * pinkB1 + w * 0.2965164f;
  pinkB2 = 0.57000f * pinkB2 + w * 1.0526913f;
  return (pinkB0 + pinkB1 + pinkB2 + w * 0.1848f) * 0.2f;
}

float noiseLp = 0;
float noiseSample() { noiseLp += 0.3f * (pink() - noiseLp); return noiseLp * 1.4f; }   // soft, a little dark

float rainLp = 0, rainHiss = 0, dropEnv = 0, dropHp = 0, rainSwell = 0;
uint32_t rainT = 0;
float rainSample() {
  float p = pink();
  rainLp += 0.02f * (p - rainLp);
  float hiss = p - rainLp;                                           // the steady patter
  if ((rng & 0xFFFF) < 52) dropEnv = 0.25f + 0.5f * fabsf(white()); // about 13 drops a second
  dropEnv *= 0.9965f;
  float d = white() * dropEnv;
  dropHp += 0.5f * (d - dropHp);
  float drop = d - dropHp;
  rainSwell = 0.75f + 0.25f * sinf(++rainT / (SR * 7.0f) * 2 * PI);  // it rains a little harder now and then
  return (hiss * 0.9f + drop * 0.55f) * rainSwell;
}

float oceanY = 0, oceanBrown = 0, wavePhase = 0, wavePeriod = 9;
float oceanSample() {
  oceanBrown = constrain(oceanBrown * 0.996f + white() * 0.06f, -1.0f, 1.0f);
  wavePhase += 1.0f / (SR * wavePeriod);
  if (wavePhase >= 1) { wavePhase -= 1; wavePeriod = 7 + 4 * fabsf(white()); }   // every wave a little different
  float s = sinf(wavePhase * PI), crest = s * s * sqrtf(s);
  oceanY += (0.015f + 0.12f * crest) * (oceanBrown + pink() * 0.5f - oceanY);   // brighter as the wave breaks
  return oceanY * (0.2f + 0.8f * crest) * 2.2f;
}

// music box: a few notes ringing at once, each a soft bell that dies away
struct MBNote { int8_t midi; float beats; };
const MBNote LULLABY_BRAHMS[] = {                                  // Brahms' Lullaby (1868)
  {64,.5},{64,.5},{67,2},{64,.5},{64,.5},{67,2},{64,.5},{67,.5},{72,1},{71,1.5},{69,.5},{69,1},{67,1},
  {62,.5},{64,.5},{65,1},{62,1},{62,.5},{64,.5},{65,2},{62,.5},{65,.5},{71,.5},{69,.5},{67,1},{71,1},{72,2},
  {60,.5},{60,.5},{72,2},{69,.5},{65,.5},{67,2},{64,.5},{60,.5},{65,1},{67,1},{69,1},{67,2},
  {60,.5},{60,.5},{72,2},{69,.5},{65,.5},{67,2},{64,.5},{60,.5},{65,1},{64,1},{62,1},{60,3},{0,2}};
const MBNote LULLABY_TWINKLE[] = {                                 // Twinkle, Twinkle, Little Star (traditional)
  {60,1},{60,1},{67,1},{67,1},{69,1},{69,1},{67,2},{65,1},{65,1},{64,1},{64,1},{62,1},{62,1},{60,2},
  {67,1},{67,1},{65,1},{65,1},{64,1},{64,1},{62,2},{67,1},{67,1},{65,1},{65,1},{64,1},{64,1},{62,2},
  {60,1},{60,1},{67,1},{67,1},{69,1},{69,1},{67,2},{65,1},{65,1},{64,1},{64,1},{62,1},{62,1},{60,2},{0,2}};
struct MBVoice { float phase, inc, amp; };
MBVoice mbVoice[4];
int mbSong = 0, mbIdx = 0, mbVoiceNext = 0;
uint32_t mbNextAt = 0, mbT = 0;
float sineTab[256];

void mbPlay(int midi) {
  if (midi <= 0) return;
  MBVoice& v = mbVoice[mbVoiceNext++ % 4];
  v.phase = 0; v.inc = 440.0f * powf(2, (midi + 12 - 69) / 12.0f) / SR * 256; v.amp = 0.5f;   // an octave up: a music box
}

float lullabySample() {
  if (!sineTab[64]) for (int i = 0; i < 256; i++) sineTab[i] = sinf(i * 2 * PI / 256);
  const float beat = SR * 0.75f;                                    // 80 beats a minute
  if (mbT++ >= mbNextAt) {
    // two songs, each followed by a quiet spell of slow notes from the pentatonic scale
    static const int8_t PENTA[] = {60, 62, 64, 67, 69, 72, 74, 76};
    if (mbSong == 1 || mbSong == 3) {
      mbPlay(PENTA[(rng >> 8) % 8]);
      mbNextAt = mbT + (uint32_t)(beat * (1.5f + fabsf(white())));
      if (++mbIdx >= 16) { mbIdx = 0; mbSong = (mbSong + 1) % 4; }
    } else {
      const MBNote* song = mbSong == 0 ? LULLABY_BRAHMS : LULLABY_TWINKLE;
      int count = mbSong == 0 ? sizeof(LULLABY_BRAHMS) / sizeof(MBNote) : sizeof(LULLABY_TWINKLE) / sizeof(MBNote);
      mbPlay(song[mbIdx].midi);
      mbNextAt = mbT + (uint32_t)(beat * song[mbIdx].beats * 1.15f);
      if (++mbIdx >= count) { mbIdx = 0; mbSong = (mbSong + 1) % 4; }
    }
  }
  float out = 0;
  for (MBVoice& v : mbVoice) {
    if (v.amp < 0.0005f) continue;
    int k = (int)v.phase;
    out += v.amp * (sineTab[k & 255] + 0.3f * sineTab[(k * 2) & 255] + 0.08f * sineTab[(k * 3) & 255]);
    v.phase += v.inc; if (v.phase >= 256 * 64) v.phase -= 256 * 64;
    v.amp *= 0.99991f;                                              // dies away over about a second
  }
  return out * 0.7f;
}

// one block of the chosen sound, at the voice volume; called by the audio task
void musicBlock() {
  if (ringFlush) { ringFlush = false; radioTail = radioHead; radioFilling = true; }
  uint32_t now = millis();
  int kind = musicKind;
  if (kind < 0) return;
  if ((int32_t)(musicEndMs - now) <= 0) { musicKind = MUSIC_OFF; return; }
  float fade = min(1.0f, (musicEndMs - now) / (float)MUSIC_FADE_MS), vol = volVoice * fade;
  for (int i = 0; i < 256; i++) {
    float v;
    if (musicUsesRing(kind)) {
      uint32_t have = radioHead - radioTail;
      if (radioFilling && have >= (uint32_t)SR * 2) radioFilling = false;   // 2 s ready: play
      if (!radioFilling && have == 0) { radioFilling = true; radioUnderruns++; }   // ran dry: wait for 2 s again
      v = radioFilling ? 0 : radioBuf[radioTail++ % RADIO_BUF] * 0.8f;
    } else {
      v = kind == MUSIC_LULLABY ? lullabySample() : kind == MUSIC_RAIN ? rainSample() : kind == MUSIC_OCEAN ? oceanSample() : noiseSample();
      v *= 9000;
    }
    int16_t s = (int16_t)constrain(v * vol, -32000.0f, 32000.0f);
    abuf[i * 2] = s; abuf[i * 2 + 1] = s;
  }
  i2s.write((uint8_t*)abuf, 256 * 4);
}

// the loop starts the radio's task when the radio is chosen
void musicService() {
  static uint32_t lastMs = 0;                                       // the sleep timer stands still while paused
  uint32_t now = millis();
  if (musicHeld && musicKind >= 0) musicEndMs += now - lastMs;
  lastMs = now;
  if (rbStartMinutes > 0) { int m = rbStartMinutes; rbStartMinutes = 0; musicStart(MUSIC_RADIO, m); }   // a search finished
  int kind = musicKind;
  if (musicUsesRing(kind) && !radioTaskOn) {                        // one task at a time feeds the ring buffer
    if (!radioBuf) radioBuf = (int16_t*)allocBig(RADIO_BUF * 2);
    if (!radioBuf) { musicKind = MUSIC_OCEAN; return; }
    radioHead = radioTail = 0; rsAcc = 0; rsN = 0; rsPhase = 0; radioFilling = true; radioUnderruns = 0;
    radioTaskOn = true;
    xTaskCreatePinnedToCore(kind == MUSIC_LOCAL ? localTask : radioTask, kind == MUSIC_LOCAL ? "card" : "radio", 12288, nullptr, 1, nullptr, 0);
  }
}

// Clocky's reply can start or stop the music: [PLAY rain 20] or [STOP MUSIC]
void musicFromReply(String& text) {
  int i = text.indexOf("[STOP MUSIC]");
  if (i >= 0) { musicStop(); text.remove(i, 12); }
  i = text.indexOf("[PLAY");
  if (i >= 0) {
    int j = text.indexOf(']', i);
    String cmd = text.substring(i + 5, j > i ? j : text.length());
    cmd.trim(); cmd.toLowerCase();
    pendingCmd = parsePlayCmd(cmd.c_str());
    pendingMusic = pendingCmd.kind;                                 // starts once Clocky has finished talking
    text.remove(i, (j > i ? j + 1 : text.length()) - i);
  }
  text.trim();
}

// ---- the MUSIC screen: the sounds, how long, stop ----
const int MUSIC_TIMES[] = {15, 30, 45, 60, 90};
int musicTimeIdx = 1;
Btn musicBtn(int k) { return Btn{12 + (k % 3) * 102, 34 + (k / 3) * 44, 94, 38}; }
Btn musicTimeBtn(int k) { return Btn{14 + k * 60, 172, 52, 26}; }
// the row under the sounds: previous / name / (shuffle) / next, for the station or the track
const Btn B_MUSIC_PREV = {12, 122, 40, 32}, B_MUSIC_SHUF = {214, 122, 54, 32}, B_MUSIC_NEXT = {272, 122, 36, 32};
// the bottom row: pause / play, stop, volume down and up, done
const Btn B_MUSIC_PAUSE = {12, 202, 70, 34}, B_MUSIC_STOP = {88, 202, 64, 34};
const Btn B_MUSIC_VDN = {158, 202, 36, 34}, B_MUSIC_VUP = {200, 202, 36, 34}, B_MUSIC_DONE = {242, 202, 66, 34};

void drawMusic() {
  const auto L = lgfx::textdatum_t::middle_left;
  for (int i = 0; i < SW * SH; i++) FB[i] = pack(CREAM);
  rrect(0, 0, SW, 30, 0, RED);
  label("MUSIC", 14, 16, WHITE, SMALL, L);
  char b[32];
  if (musicKind >= 0 && musicHeld) { snprintf(b, sizeof(b), "%s, paused", MUSIC_NAMES[musicKind]); label(b, 306, 16, WHITE, SMALL, lgfx::textdatum_t::middle_right); }
  else if (musicKind >= 0) { snprintf(b, sizeof(b), "%s, %d min left", MUSIC_NAMES[musicKind], musicMinutesLeft()); label(b, 306, 16, WHITE, SMALL, lgfx::textdatum_t::middle_right); }
  for (int k = 0; k < MUSIC_KINDS; k++) {
    Btn r = musicBtn(k);
    bool on = musicKind == k;
    pill(r.x, r.y, r.w, r.h, on ? RED : WHITE, 40);
    label(MUSIC_NAMES[k], r.x + r.w / 2, r.y + r.h / 2, on ? WHITE : NAVY);
  }
  {
    bool card = musicKind == MUSIC_LOCAL, failed = localStatus[0] && !musicUsesRing(musicKind);
    const char* name = failed ? localStatus : card ? (localTitle[0] ? localTitle : "Reading the card...") : radioStationName();
    char nb[26]; snprintf(nb, sizeof(nb), "%s", name);                // the row is narrow
    rrect(B_MUSIC_PREV.x, B_MUSIC_PREV.y, B_MUSIC_PREV.w, B_MUSIC_PREV.h, 10, SAND);
    label("<", B_MUSIC_PREV.x + B_MUSIC_PREV.w / 2, B_MUSIC_PREV.y + B_MUSIC_PREV.h / 2, NAVY);
    rrect(B_MUSIC_NEXT.x, B_MUSIC_NEXT.y, B_MUSIC_NEXT.w, B_MUSIC_NEXT.h, 10, SAND);
    label(">", B_MUSIC_NEXT.x + B_MUSIC_NEXT.w / 2, B_MUSIC_NEXT.y + B_MUSIC_NEXT.h / 2, NAVY);
    label(nb, 56, B_MUSIC_PREV.y + 16, failed ? RED : NAVY, SMALL, L);
    if (card) {
      rrect(B_MUSIC_SHUF.x, B_MUSIC_SHUF.y, B_MUSIC_SHUF.w, B_MUSIC_SHUF.h, 10, localShuffle ? NAVY : SAND);
      label("MIX", B_MUSIC_SHUF.x + B_MUSIC_SHUF.w / 2, B_MUSIC_SHUF.y + 16, localShuffle ? WHITE : NAVY);
    }
  }
  label("Stop after (minutes)", 14, 162, DIM, SMALL, L);
  snprintf(b, sizeof(b), "Vol %d%%", (int)lroundf(volVoice * 100));
  label(b, 306, 162, DIM, SMALL, lgfx::textdatum_t::middle_right);
  for (int k = 0; k < 5; k++) {
    Btn r = musicTimeBtn(k);
    bool on = musicTimeIdx == k;
    rrect(r.x, r.y, r.w, r.h, 10, on ? NAVY : SAND);
    snprintf(b, sizeof(b), "%d", MUSIC_TIMES[k]);
    label(b, r.x + r.w / 2, r.y + r.h / 2, on ? WHITE : NAVY);
  }
  bool on = musicKind >= 0;
  pill(B_MUSIC_PAUSE.x, B_MUSIC_PAUSE.y, B_MUSIC_PAUSE.w, B_MUSIC_PAUSE.h, on ? (musicHeld ? GREEN : NAVY) : SAND, 0);
  label(musicHeld ? "PLAY" : "PAUSE", B_MUSIC_PAUSE.x + B_MUSIC_PAUSE.w / 2, B_MUSIC_PAUSE.y + 20, on ? WHITE : DIM);
  pill(B_MUSIC_STOP.x, B_MUSIC_STOP.y, B_MUSIC_STOP.w, B_MUSIC_STOP.h, on ? RED : SAND, 0);
  label("STOP", B_MUSIC_STOP.x + B_MUSIC_STOP.w / 2, B_MUSIC_STOP.y + 20, on ? WHITE : DIM);
  pill(B_MUSIC_VDN.x, B_MUSIC_VDN.y, B_MUSIC_VDN.w, B_MUSIC_VDN.h, SAND, 0);
  label("-", B_MUSIC_VDN.x + B_MUSIC_VDN.w / 2, B_MUSIC_VDN.y + 18, NAVY, MEDIUM);
  pill(B_MUSIC_VUP.x, B_MUSIC_VUP.y, B_MUSIC_VUP.w, B_MUSIC_VUP.h, SAND, 0);
  label("+", B_MUSIC_VUP.x + B_MUSIC_VUP.w / 2, B_MUSIC_VUP.y + 18, NAVY, MEDIUM);
  pill(B_MUSIC_DONE.x, B_MUSIC_DONE.y, B_MUSIC_DONE.w, B_MUSIC_DONE.h, NAVY, 0);
  label("DONE", B_MUSIC_DONE.x + B_MUSIC_DONE.w / 2, B_MUSIC_DONE.y + 20, WHITE);
}

// ---- the music bar: over the bottom of every clock face while music plays ----
// what plays (a tap opens the MUSIC screen), volume down and up, pause / play, stop. At the top on the
// faces that have buttons or digits at the bottom (the Pomodoro's START, the flip clock's seconds)
enum { BAR_NAME, BAR_VDN, BAR_VUP, BAR_PAUSE, BAR_STOP, BAR_ALL };
Btn barBtn(int k) {
  int y = themeIdx == THEME_POMO || themeIdx == THEME_FLIP ? 2 : 198;
  static const int X[] = {6, 150, 190, 230, 270, 314};
  return k == BAR_ALL ? Btn{6, y, 308, 38} : Btn{X[k], y, X[k + 1] - X[k], 38};
}

void drawMusicBar() {
  Btn b = barBtn(BAR_ALL);
  pill(b.x, b.y, b.w, b.h, NAVY, 96);
  const char* name = musicKind == MUSIC_RADIO ? radioStationName()
                   : musicKind == MUSIC_LOCAL && localTitle[0] ? localTitle : MUSIC_NAMES[musicKind];
  char nb[15]; snprintf(nb, sizeof(nb), "%s", name);                // the bar is narrow
  char* paren = strstr(nb, " ("); if (paren) *paren = 0;            // "Groove Salad (chill)": the name is enough
  const int cy = b.y + 19;
  label(nb, 22, cy, musicHeld ? GREY : WHITE, SMALL, lgfx::textdatum_t::middle_left);
  label("-", barBtn(BAR_VDN).x + 20, cy - 2, WHITE, MEDIUM);
  label("+", barBtn(BAR_VUP).x + 20, cy - 1, WHITE, MEDIUM);
  int cx = barBtn(BAR_PAUSE).x + 20;
  if (musicHeld) fb.fillTriangle(cx - 5, cy - 8, cx - 5, cy + 8, cx + 8, cy, c888(WHITE));   // play
  else { fb.fillRect(cx - 7, cy - 8, 5, 16, c888(WHITE)); fb.fillRect(cx + 2, cy - 8, 5, 16, c888(WHITE)); }   // pause
  cx = barBtn(BAR_STOP).x + 20;
  fb.fillRect(cx - 7, cy - 7, 14, 14, c888(RED));                   // stop
}

// Runs in its own task (wxWorker), never on loop(): the Wi-Fi wait and the request can take 16 s.
// The task only writes wxNew; loop() copies it into `wx` once wxDone is set, so `wx` is never torn.
Weather wxNew = {false, -1, 0, 0, 0, 0};
volatile bool wxBusy = false, wxDone = false;
volatile int wxYday = 0;
bool fetchWeather(int yday) {
  NetUse use;
  HTTPClient http;
  String url = String("http://api.open-meteo.com/v1/forecast?latitude=") + String(wxLat, 4) +
               "&longitude=" + String(wxLon, 4) +
               "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max"
               "&timezone=auto&forecast_days=1";
  http.setTimeout(6000);
  if (!http.begin(url)) return false;
  String body = http.GET() == 200 ? http.getString() : String();
  http.end();
  int d = body.indexOf("\"daily\":{");
  if (d < 0) return false;
  float code = jsonNum(body, d, "weather_code"), hi = jsonNum(body, d, "temperature_2m_max"),
        lo = jsonNum(body, d, "temperature_2m_min"), rain = jsonNum(body, d, "precipitation_probability_max");
  if (isnan(code) || isnan(hi) || isnan(lo)) return false;
  wxNew = {true, yday, (int)code, lo, hi, isnan(rain) ? 0 : (int)rain};
  Serial.printf("Weather: code %d, %.1f to %.1f C, rain %d%%\n", wxNew.code, wxNew.tmin, wxNew.tmax, wxNew.rain);
  return true;
}

void wxWorker(void*) {
  if (fetchWeather(wxYday)) wxDone = true;
  wxBusy = false;
  vTaskDelete(nullptr);
}

// WMO weather code -> one of the WX_ kinds
int wxKind(int code) {
  if (code >= 95) return WX_THUNDER;
  if ((code >= 71 && code <= 77) || code == 85 || code == 86) return WX_SNOW;
  if (code >= 51) return WX_RAIN;
  if (code == 45 || code == 48) return WX_FOG;
  if (code == 3) return WX_CLOUD;
  return code >= 1 ? WX_PARTLY : WX_CLEAR;
}

// what today's weather means for getting dressed
const char* wxHint() {
  int kind = wxKind(wx.code);
  if (kind == WX_THUNDER) return "Thunder today: stay dry";
  if (kind == WX_SNOW) return "Snow: jacket, hat and gloves";
  if (kind == WX_RAIN || wx.rain >= 60) return "Rain: take a rain jacket";
  if (wx.tmin <= -5) return "Very cold: hat and gloves";
  if (wx.tmax <= 5) return "Cold today: warm jacket";
  if (wx.tmax >= 25) return "Hot today: cap and water";
  if (kind == WX_FOG) return "Foggy this morning";
  return kind == WX_CLOUD ? "Grey but dry today" : "Nice day ahead";
}

void drawWxCloud(float cx, float cy) {
  const RGB c = {0xC9, 0xD3, 0xE0};
  disc(cx - 5, cy + 1, 5, c); disc(cx + 1, cy - 3, 6.5f, c); disc(cx + 7, cy + 1, 4.5f, c);
  rrect(cx - 9, cy + 1, 20, 6, 3, c);
}

// small weather icon, about 24 px wide; bg is the colour behind it
void drawWx(float cx, float cy, int kind, bool night, RGB bg) {
  const RGB drop = {0x4F, 0xA8, 0xFF};
  if (kind == WX_CLEAR || kind == WX_PARTLY) {
    float sx = kind == WX_PARTLY ? cx + 5 : cx, sy = kind == WX_PARTLY ? cy - 4 : cy;
    if (night) { disc(sx, sy, 8, MOON); disc(sx + 4, sy - 3, 7, bg); }
    else {
      for (int i = 0; i < 8; i++) disc(sx + cosf(i * PI / 4) * 11, sy + sinf(i * PI / 4) * 11, 1.6f, SUN);
      disc(sx, sy, 7, SUN);
    }
    if (kind == WX_PARTLY) drawWxCloud(cx - 3, cy + 3);
  } else if (kind == WX_FOG) {
    for (int i = -1; i <= 1; i++) capsule(cx - 9, cy + i * 6, cx + 9, cy + i * 6, 1.5f, {0xC9, 0xD3, 0xE0});
  } else {
    drawWxCloud(cx, kind == WX_CLOUD ? cy : cy - 4);
    for (int i = 0; i < 3 && kind != WX_CLOUD; i++) {
      float x = cx - 5 + i * 5;
      if (kind == WX_RAIN) capsule(x + 1, cy + 5, x, cy + 9, 1.1f, drop);
      if (kind == WX_SNOW) disc(x, cy + 7 + (i % 2) * 2, 1.5f, WHITE);
    }
    if (kind == WX_THUNDER) {
      capsule(cx + 2, cy + 3, cx - 1, cy + 8, 1.1f, SUN); capsule(cx - 1, cy + 8, cx + 2, cy + 8, 1.1f, SUN);
      capsule(cx + 2, cy + 8, cx, cy + 12, 1.1f, SUN);
    }
  }
}

// "low/high" with a degree ring, left edge at x
void drawTemps(int x, int y, RGB col, RGB bg) {
  char b[16];
  snprintf(b, sizeof(b), "%ld/%ld", lroundf(wx.tmin), lroundf(wx.tmax));
  fb.setFont(&lgfx::fonts::FreeSansBold9pt7b);
  int w = fb.textWidth(b);
  label(b, x, y, col, SMALL, lgfx::textdatum_t::middle_left);
  disc(x + w + 4, y - 5, 2.4f, col);
  disc(x + w + 4, y - 5, 1.1f, bg);
}

// ---------------- Screens ----------------
static const uint16_t STARS[][2] = {{24, 70}, {66, 34}, {118, 52}, {150, 18}, {196, 40}, {226, 14},
                                    {300, 96}, {14, 150}, {306, 160}, {92, 12}, {176, 66}, {246, 70}};

void drawClock(const tm* t, bool night, bool golden, uint32_t ms) {
  const Scene& sc = night ? SC_NIGHT : golden ? SC_GOLD : SC_DAY;
  float sec = ms / 1000.0f;
  sky(sc.skyTop, sc.skyBot);

  if (night) {
    for (unsigned i = 0; i < sizeof(STARS) / sizeof(STARS[0]); i++)
      disc(STARS[i][0], STARS[i][1], (i % 3 == 0) ? 1.5f : 1.0f, STAR, 150 + (int)(100 * sinf(sec * 1.3f + i * 1.9f)));
    drawMoon(278, 36, 20, mix(sc.skyTop, sc.skyBot, 36.0f / SH), sec);
  } else {
    drawCloud(fmodf(150 + sec * 2.5f, SW + 60) - 50, 40, 1.0f, sc.cloud);
    drawCloud(fmodf(34 + sec * 1.6f, SW + 60) - 50, 60, 0.7f, sc.cloud);
    bool blink = (ms % 4200) < 160;
    drawSun(278, 36 + sinf(sec * 1.4f) * 1.5f, 20, sec * 0.25f, SUN, SUNRAY, blink ? 1 : 0);
  }
  ellipse(80, 252, 180, 62, sc.hillBack);
  ellipse(256, 266, 190, 68, sc.hillFront);
#ifdef HAS_CHARACTER
  if (hasChar()) {                                                // stands on the hill; a still picture hops now and then
    uint32_t ph = ms % 6000;
    float hop = (CHARS[charIdx].frames == 1 && !night && ph < 450) ? sinf(ph / 450.0f * PI) * 9 : 0;
    drawChar(false, max(42, CHARS[charIdx].sw / 2 + 4), 232 - (int)hop, ms, night ? 150 : 255);
  }
#endif

  // date
  char buf[24];
  if (t) {
    strftime(buf, sizeof(buf), dateKnown ? "%a %d %b" : "%A", t);
    for (char* p = buf; *p; p++) *p = toupper(*p);
  } else snprintf(buf, sizeof(buf), "TAP TO SET THE TIME");
  if (buf[0]) {
    fb.setFont(&lgfx::fonts::FreeSansBold9pt7b);
    int w = fb.textWidth(buf) + 22;
    rrect(9, 9, w, 24, 12, sc.chipBg);
    label(buf, 9 + w / 2, 21, sc.chipFg);
    if (t && wx.ok && wx.day == t->tm_yday && !night) {            // today's weather, right of the date
      drawWx(9 + w + 20, 21, wxKind(wx.code), night, sc.skyTop);
      drawTemps(9 + w + 38, 21, sc.digit, sc.skyTop);
    }
  }

  // time
  if (t) snprintf(buf, sizeof(buf), "%02d%c%02d", t->tm_hour, (ms / 500) % 2 ? ' ' : ':', t->tm_min);
  else   snprintf(buf, sizeof(buf), "00%c00", (ms / 500) % 2 ? ' ' : ':');
  drawNumber(gBig, buf, 163, 112, sc.shadow, 150);
  drawNumber(gBig, buf, 160, 108, sc.digit);

  // alarm
  bool snoozing = snoozeUntil != 0;
  RGB bg = night ? RGB{0x2B, 0x35, 0x70} : snoozing ? ORANGE : alarmOn ? RED : GREY;
  RGB fg = night ? sc.chipFg : WHITE;
  int nextDay = t ? nextAlarmDay(*t) : -1;
  if (!snoozing && (!alarmOn || !alarmDays)) {
    pill(98, 189, 124, 34, night ? bg : GREY, night ? 0 : 64);
    label("ALARM OFF", 160, 206, fg);
  } else if (snoozing || nextDay < 0) {
    if (snoozing) { tm st; localtime_r(&snoozeUntil, &st); snprintf(buf, sizeof(buf), "%02d:%02d", st.tm_hour, st.tm_min); }
    else snprintf(buf, sizeof(buf), "%02d:%02d", alarmH, alarmM);
    pill(98, 189, 124, 34, bg, night ? 0 : 64);
    drawBell(126, 203, fg);
    label(buf, 172, 207, fg, MEDIUM);
  } else {                                                        // day of the next ring + time
    snprintf(buf, sizeof(buf), "%02d:%02d", alarmH, alarmM);
    pill(82, 189, 156, 34, bg, night ? 0 : 64);
    drawBell(104, 203, fg);
    label(DAY3[nextDay], 139, 206, fg);
    label(buf, 196, 207, fg, MEDIUM);
  }
}

// dark clock: huge angular digits, the character in the middle, alarm banner below
void drawClockDark(const tm* t, bool night, uint32_t ms) {
  const Theme& th = THEMES[themeIdx];
  const RGB black = th.bg, ink = th.ink;                          // `black` is the theme's background
  float sec = ms / 1000.0f;
  fb.fillScreen(c888(th.bg));

  // top bar: today's weather (or just a sun / moon), date, Wi-Fi
  bool wxNow = t && wx.ok && wx.day == t->tm_yday;
  drawWx(16, 15, wxNow ? wxKind(wx.code) : WX_CLEAR, night, black);
  if (wxNow) drawTemps(34, 14, ink, black);
  char buf[24];
  if (t) strftime(buf, sizeof(buf), dateKnown ? "%a %d %b" : "%A", t);
  else snprintf(buf, sizeof(buf), "Tap to set the time");
  label(buf, 160, 13, ink, MEDIUM);
  rrect(64, 28, 192, 2, 1, ink);
  if (WiFi.status() == WL_CONNECTED) {
    for (int r = 5; r <= 13; r += 4) arcStroke(301, 23, r, 225, 315, 1.0f, ink);
    disc(301, 22, 1.8f, ink);
  }

  // time
  if (t) snprintf(buf, sizeof(buf), "%02d%c%02d", t->tm_hour, (ms / 500) % 2 ? ' ' : ':', t->tm_min);
  else   snprintf(buf, sizeof(buf), "00%c00", (ms / 500) % 2 ? ' ' : ':');
  drawNumber(gHuge, buf, 160, 78, ink);

  // the chosen character, or the sun / moon
#ifdef HAS_CHARACTER
  if (hasChar()) drawChar(false, 160, 197, ms, night ? 170 : 255);
  else
#endif
  if (night) drawMoon(160, 160, 22, black, sec);
  else drawSun(160, 160 + sinf(sec * 1.4f) * 1.5f, 20, sec * 0.25f, SUN, SUNRAY, (ms % 4200) < 160 ? 1 : 0);

  // alarm banner
  bool snoozing = snoozeUntil != 0, off = !snoozing && (!alarmOn || !alarmDays);
  int nextDay = t ? nextAlarmDay(*t) : -1;
  RGB bg = off ? RGB{0x4A, 0x4F, 0x5C} : snoozing ? ORANGE : th.accent;
  RGB onB = (off || snoozing) ? WHITE : th.onAccent;
  if (night) bg = mix(black, bg, 0.6f);
  rrect(60, 203, 200, 30, 3, bg);
  if (off) label("ALARM OFF", 160, 218, onB, MEDIUM);
  else {
    if (snoozing) { tm st; localtime_r(&snoozeUntil, &st); snprintf(buf, sizeof(buf), "%02d:%02d", st.tm_hour, st.tm_min); }
    else snprintf(buf, sizeof(buf), "%02d:%02d", alarmH, alarmM);
    if (snoozing || nextDay < 0) { drawBell(124, 215, onB); label(buf, 172, 219, onB, MEDIUM); }
    else { drawBell(98, 215, onB); label(DAY3[nextDay], 134, 218, onB); label(buf, 194, 219, onB, MEDIUM); }
  }
}

// sleeping clock: nothing but the time and, at the bottom, the next alarm, on black
void drawClockSleep(const tm* t) {
  const RGB ink = {0xFF, 0xE8, 0xA8}, soft = {0xB8, 0xA6, 0x78};
  char buf[24];
  fb.fillScreen((uint32_t)0x000000u);
  if (t) snprintf(buf, sizeof(buf), "%02d:%02d", t->tm_hour, t->tm_min);
  else   snprintf(buf, sizeof(buf), "00:00");
  drawNumber(gHuge, buf, 160, 96, ink);

  bool snoozing = snoozeUntil != 0;
  int nextDay = t ? nextAlarmDay(*t) : -1;
  if (!snoozing && (!alarmOn || !alarmDays)) { label("Alarm off", 160, 214, soft); return; }
  if (snoozing) { tm st; localtime_r(&snoozeUntil, &st); snprintf(buf, sizeof(buf), "%02d:%02d", st.tm_hour, st.tm_min); }
  else snprintf(buf, sizeof(buf), "%02d:%02d", alarmH, alarmM);
  if (snoozing || nextDay < 0) { drawBell(126, 210, soft); label(buf, 172, 214, soft, MEDIUM); }
  else { drawBell(100, 210, soft); label(DAY3[nextDay], 136, 213, soft); label(buf, 196, 214, soft, MEDIUM); }
}

// ---------------- Pixel jump clock ----------------
// A theme in the style of the AnimatedPixelClock project's jumping-hero clock
// (github.com/Keralots/AnimatedPixelClock): blocky LED-matrix digits on black,
// and when the time changes the character runs under each digit that changed,
// jumps and bumps it into its new value. Written for this clock; no code or
// artwork from that project is used.
static const uint8_t PIX_FONT[11][7] = {                          // 5 x 7 dots per glyph: 0-9, then '/'
  {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}, {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E},
  {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}, {0x1E, 0x01, 0x01, 0x0E, 0x01, 0x01, 0x1E},
  {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}, {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E},
  {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}, {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08},
  {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}, {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C},
  {0x01, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10}};

// one glyph, top-left at (x, y), each dot `dw` x `dh` pixels, with a hairline between the dots of big glyphs
void pixGlyph(int g, float x, float y, float dw, float dh, RGB c) {
  bool big = dw >= 4;                                               // small text is drawn solid, so it stays bright
  for (int r = 0; r < 7; r++)
    for (int col = 0; col < 5; col++)
      if (PIX_FONT[g][r] & (0x10 >> col)) {
        int x0 = (int)(x + col * dw), y0 = (int)(y + r * dh);
        int x1 = (int)(x + (col + 1) * dw) - big, y1 = (int)(y + (r + 1) * dh) - big;
        fb.fillRect(x0, y0, x1 - x0, y1 - y0, c888(c));
      }
}
void pixGlyph(int g, int x, int y, int dot, RGB c) { pixGlyph(g, (float)x, (float)y, (float)dot, (float)dot, c); }

// the time fills the screen under the top line; when it changes it zooms out to make room
// for the hero, who bumps the digits, then it zooms back in
const int PIX_DOT = 11, PIX_TOP = 50, PIX_GROUND = 236;
const int PIX_X[4] = {12, 78, 187, 253};                          // left edge of each time digit, zoomed out
const float PIXF_W = 12, PIXF_H = 27, PIXF_TOP = 34;               // zoomed in: tall dots, top line kept
const int PIXF_X[4] = {6, 74, 186, 254};
const float PIX_ZOOM_S = 0.6f;                                     // seconds to zoom out or in
const uint32_t PIX_HOLD_MS = 1500;                                 // stays zoomed out this long after the last bump
enum { PJ_IDLE, PJ_ZOOM, PJ_RUN, PJ_JUMP };
struct PixelJump {
  bool ready; int8_t shown[4]; int8_t todo[4]; int count, at, phase;
  uint32_t t0, lastMs, bumpMs[4], doneMs; float x, zoom; bool left, hit;
} pj;
bool pixBusy = false;                                              // zooming, running, jumping or a digit hopping

void drawClockPixel(const tm* t, uint32_t ms) {
  const Theme& th = THEMES[themeIdx];
  fb.fillScreen(c888(th.bg));
  int now[4] = {0, 0, 0, 0};
  if (t) { now[0] = t->tm_hour / 10; now[1] = t->tm_hour % 10; now[2] = t->tm_min / 10; now[3] = t->tm_min % 10; }
  if (!pj.ready) {
    for (int i = 0; i < 4; i++) pj.shown[i] = now[i];
    pj.x = 281; pj.phase = PJ_IDLE; pj.zoom = 1; pj.doneMs = 0; pj.ready = true; pj.lastMs = ms;
  }
  float dt = min(0.2f, (ms - pj.lastMs) / 1000.0f);
  pj.lastMs = ms;

  // the hero's turn: which digits are out of date, left to right; zoom out first
  float jump = 0;
  if (pj.phase == PJ_IDLE) {
    pj.count = 0;
    for (int i = 0; i < 4; i++) if (pj.shown[i] != now[i]) pj.todo[pj.count++] = i;
    if (pj.count) { pj.at = 0; pj.phase = PJ_ZOOM; }
    else if (ms - pj.doneMs > PIX_HOLD_MS) pj.zoom = min(1.0f, pj.zoom + dt / PIX_ZOOM_S);   // all done: zoom back in
  }
  if (pj.phase == PJ_ZOOM) {
    pj.zoom = max(0.0f, pj.zoom - dt / PIX_ZOOM_S);
    if (pj.zoom == 0) pj.phase = PJ_RUN;
  }
  if (pj.phase == PJ_RUN) {
    float goal = PIX_X[pj.todo[pj.at]] + PIX_DOT * 2.5f;
    pj.left = goal < pj.x;
    float step = 130 * dt;
    if (fabsf(goal - pj.x) <= step) { pj.x = goal; pj.phase = PJ_JUMP; pj.t0 = ms; pj.hit = false; }
    else pj.x += pj.left ? -step : step;
  } else if (pj.phase == PJ_JUMP) {
    float u = (ms - pj.t0) / 460.0f;
    int d = pj.todo[pj.at];
    if (u >= 0.5f && !pj.hit) { pj.shown[d] = now[d]; pj.bumpMs[d] = ms; pj.hit = true; }   // bump: the digit changes
    if (u >= 1) { u = 1; pj.at++; pj.phase = pj.at < pj.count ? PJ_RUN : PJ_IDLE; pj.doneMs = ms; }
    jump = 4 * 34 * u * (1 - u);
  }
  float z = pj.zoom * pj.zoom * (3 - 2 * pj.zoom);                // eased: 1 = full screen, 0 = room for the hero
  // whole pixels, so every dot in a frame has the same size and the digits do not shimmer while zooming
  float dw = roundf(PIX_DOT + (PIXF_W - PIX_DOT) * z), dh = roundf(PIX_DOT + (PIXF_H - PIX_DOT) * z);
  float top = roundf(PIX_TOP + (PIXF_TOP - PIX_TOP) * z);
  float ground = PIX_GROUND + 100 * z;                               // the hero sinks out of sight when zoomed in
  pixBusy = pj.phase != PJ_IDLE || pj.zoom < 1;                     // the main loop draws faster while this moves
  for (int i = 0; i < 4; i++) if (pj.bumpMs[i] && ms - pj.bumpMs[i] < 280) pixBusy = true;

  // top line: weather, date, next alarm
  bool wxNow = t && wx.ok && wx.day == t->tm_yday;
  drawWx(16, 15, wxNow ? wxKind(wx.code) : WX_CLEAR, false, th.bg);
  if (wxNow) drawTemps(34, 14, th.ink, th.bg);
  if (t && dateKnown) {
    char d[12];
    snprintf(d, sizeof(d), "%02d/%02d/%04d", t->tm_mday, t->tm_mon + 1, t->tm_year + 1900);
    for (int i = 0; d[i]; i++) pixGlyph(d[i] == '/' ? 10 : d[i] - '0', 100 + i * 12, 8, 2, th.ink);
  } else if (!t) label("Tap to set the time", 160, 14, th.ink);
  if (alarmOn && alarmDays) {
    char a[8];
    snprintf(a, sizeof(a), "%02d:%02d", alarmH, alarmM);
    drawBell(246, 12, th.accent);
    label(a, 286, 15, th.ink);
  }

  // time: digits hop when they are bumped, the colon blinks
  for (int i = 0; i < 4; i++) {
    uint32_t since = ms - pj.bumpMs[i];
    int hop = (pj.bumpMs[i] && since < 280) ? (int)(sinf(since / 280.0f * PI) * 12) : 0;
    pixGlyph(pj.shown[i], roundf(PIX_X[i] + (PIXF_X[i] - PIX_X[i]) * z), top - hop, dw, dh, th.ink);
  }
  if ((ms / 500) % 2 == 0)                                          // square colon dots, centred on rows 2 and 5
    for (int k = 0; k < 2; k++)
      fb.fillRect((int)(160 - dw / 2), (int)(top + ((k ? 5 : 2) + 0.5f) * dh - dw / 2), (int)dw - 1, (int)dw - 1, c888(th.ink));

  // the hero: the chosen character, or a little sun; out of sight while the time is full screen
  if (ground < 330) {
#ifdef HAS_CHARACTER
    if (hasChar()) drawChar(false, (int)pj.x, (int)(ground - jump), pj.phase == PJ_IDLE ? 0 : ms, 255, pj.left);
    else
#endif
    drawSun(pj.x, ground - 20 - jump, 14, ms / 4000.0f, SUN, SUNRAY, pj.phase == PJ_JUMP ? 2 : 0);
  }
}

// ---------------- Words clock ----------------
// The time written out, the way a child learns to say it: the hour big, the
// minutes underneath, then the part of the day. Inspired by the "time in words"
// clockface of the Clockwise project (github.com/jnthas/clockwise); written for
// this clock, no code or fonts from it are used.
static const char* const ONES[20] = {"", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten",
                                     "eleven", "twelve", "thirteen", "fourteen", "fifteen", "sixteen", "seventeen", "eighteen", "nineteen"};
static const char* const TENS[6] = {"", "", "twenty", "thirty", "forty", "fifty"};

String minuteWords(int m) {
  if (m == 0) return "o'clock";
  if (m < 10) return String("oh ") + ONES[m];
  if (m < 20) return ONES[m];
  String w = TENS[m / 10];
  if (m % 10) { w += "-"; w += ONES[m % 10]; }
  return w;
}

// draws text centred on (cx, cy) in a big font, shrunk if it would be wider than maxW
void bigText(const String& text, int cx, int cy, const lgfx::GFXfont* font, float size, int maxW, RGB col) {
  fb.setFont(font);
  fb.setTextSize(size);
  int w = fb.textWidth(text.c_str());
  if (w > maxW) fb.setTextSize(size * maxW / w);
  fb.setTextColor(c888(col));
  fb.setTextDatum(lgfx::textdatum_t::middle_center);
  fb.drawString(text.c_str(), cx, cy);
  fb.setTextSize(1);
}

void drawClockWords(const tm* t, uint32_t ms) {
  const Theme& th = THEMES[themeIdx];
  const RGB soft = mix(th.bg, th.ink, 0.55f);
  fb.fillScreen(c888(th.bg));

  // top line: weather left, next alarm right
  bool wxNow = t && wx.ok && wx.day == t->tm_yday;
  drawWx(16, 15, wxNow ? wxKind(wx.code) : WX_CLEAR, false, th.bg);
  if (wxNow) drawTemps(34, 14, th.ink, th.bg);
  if (alarmOn && alarmDays) {
    char a[8];
    snprintf(a, sizeof(a), "%02d:%02d", alarmH, alarmM);
    drawBell(246, 12, th.accent);
    label(a, 286, 15, th.ink);
  }
  if (!t) { bigText("Tap to set the time", 160, 120, &lgfx::fonts::FreeSansBold12pt7b, 1, 296, th.ink); return; }

  int h12 = t->tm_hour % 12 == 0 ? 12 : t->tm_hour % 12;
  String hour = ONES[h12];
  hour.toUpperCase();
  const char* part = t->tm_hour < 5 ? "at night" : t->tm_hour < 12 ? "in the morning" : t->tm_hour < 17 ? "in the afternoon"
                   : t->tm_hour < 21 ? "in the evening" : "at night";
  bigText(hour, 160, 76, &lgfx::fonts::FreeSansBold24pt7b, 1.7f, 300, th.ink);
  bigText(minuteWords(t->tm_min), 160, 140, &lgfx::fonts::FreeSansBold18pt7b, 1.15f, 300, th.accent);
  bigText(part, 160, 180, &lgfx::fonts::FreeSansBold12pt7b, 1, 300, soft);

  char d[32];
  strftime(d, sizeof(d), dateKnown ? "%A %d %B" : "%A", t);
  label(d, 160, 222, soft);
}

// ---------------- World clock ----------------
// A map of the world with the night side shaded, worked out from the date and
// time; the sun marks where it is overhead. Your town is the red dot, and three
// other cities show their time underneath. The map is made from Natural Earth
// (public domain) by tools/make_world_map.py.
#include "world_map.h"
struct City { const char* name; float lat, lon; const char* tz; };
const City CITIES[3] = {
  {"Cairo",    30.04f,  31.24f, "EET-2EEST,M4.5.5/0,M10.5.4/24"},
  {"New York", 40.71f, -74.01f, "EST5EDT,M3.2.0,M11.1.0"},
  {"Tokyo",    35.68f, 139.69f, "JST-9"},
};
int cityHM[3];                   // the cities' time, as hour * 100 + minute
long cityKey = -1;

// works the cities' clocks out once a minute, then puts our own time zone back
void cityTimes(time_t now) {
  if (now / 60 == cityKey) return;
  cityKey = now / 60;
  for (int i = 0; i < 3; i++) {
    setenv("TZ", CITIES[i].tz, 1); tzset();
    tm c; localtime_r(&now, &c);
    cityHM[i] = c.tm_hour * 100 + c.tm_min;
  }
  setenv("TZ", TZ_INFO, 1); tzset();
}

void drawClockWorld(const tm* t, uint32_t ms) {
  const Theme& th = THEMES[themeIdx];
  const RGB soft = mix(th.bg, th.ink, 0.55f);
  const RGB sea = {0x10, 0x3A, 0x63}, land = {0x46, 0xB0, 0x72}, seaN = {0x04, 0x0E, 0x1E}, landN = {0x14, 0x36, 0x2A};
  const int MY = 40;                                                // top of the map
  fb.fillScreen(c888(th.bg));
  time_t now = time(nullptr);

  // where the sun is overhead right now
  tm u; gmtime_r(&now, &u);
  float decDeg = -23.44f * cosf(2 * PI / 365 * (u.tm_yday + 10));
  float sunLon = (12 - (u.tm_hour + u.tm_min / 60.0f + u.tm_sec / 3600.0f)) * 15;
  float dec = decDeg * DEG_TO_RAD;
  static float cosLon[WORLD_W];
  for (int x = 0; x < WORLD_W; x++) cosLon[x] = cosf(((x + 0.5f) / WORLD_W * 360 - 180 - sunLon) * DEG_TO_RAD);
  for (int y = 0; y < WORLD_H; y++) {
    float lat = (90 - (y + 0.5f) / WORLD_H * 180) * DEG_TO_RAD;
    float a = sinf(lat) * sinf(dec), b = cosf(lat) * cosf(dec);
    uint16_t* row = &FB[(MY + y) * SW];
    for (int x = 0; x < WORLD_W; x++) {
      float day = constrain((a + b * cosLon[x] + 0.1f) * 5, 0.0f, 1.0f);   // soft edge between day and night
      float l = pgm_read_byte(&WORLD_LAND[y * WORLD_W + x]) / 255.0f;
      row[x] = pack(mix(mix(seaN, landN, l), mix(sea, land, l), day));
    }
  }
  auto mapX = [](float lon) { return (lon + 180) / 360 * WORLD_W; };
  auto mapY = [&](float lat) { return MY + (90 - lat) / 180 * WORLD_H; };
  float sx = fmodf(sunLon + 540, 360) - 180;
  drawSun(mapX(sx), mapY(decDeg), 4, ms / 3000.0f, SUN, SUNRAY, 0);
  for (int i = 0; i < 3; i++) disc(mapX(CITIES[i].lon), mapY(CITIES[i].lat), 2.2f, WHITE);
  disc(mapX(wxLon), mapY(wxLat), 3.2f + ((ms / 500) % 2), th.accent);   // home

  // top line: weather, time, next alarm
  bool wxNow = t && wx.ok && wx.day == t->tm_yday;
  drawWx(16, 15, wxNow ? wxKind(wx.code) : WX_CLEAR, false, th.bg);
  if (wxNow) drawTemps(34, 14, th.ink, th.bg);
  char b[8];
  if (t) { snprintf(b, sizeof(b), "%02d:%02d", t->tm_hour, t->tm_min); bigText(b, 160, 19, &lgfx::fonts::FreeSansBold18pt7b, 1, 130, th.ink); }
  else label("Tap to set the time", 160, 19, th.ink);
  if (alarmOn && alarmDays) {
    snprintf(b, sizeof(b), "%02d:%02d", alarmH, alarmM);
    drawBell(246, 12, th.accent);
    label(b, 286, 15, th.ink);
  }

  // bottom line: the other cities
  if (!t || !dateKnown) return;
  cityTimes(now);
  for (int i = 0; i < 3; i++) {
    int cx = 54 + i * 106;
    snprintf(b, sizeof(b), "%02d:%02d", cityHM[i] / 100, cityHM[i] % 100);
    label(CITIES[i].name, cx, 212, soft);
    label(b, cx, 231, th.ink);
  }
}

// ---------------- Block jump clock ----------------
// The hours and the minutes sit on two blocks above the ground. When one of
// them changes, the character runs under that block, jumps and bumps it, and
// the block shows the new number. The layout follows the jumping clockface of
// the Clockwise project (github.com/jnthas/cw-cf-0x01); the blocks, ground and
// sky are drawn here, and the character is whichever one is loaded.
const int BJ_X[2] = {84, 236};                                      // centres of the hour and the minute block
const int BJ_TOP = 58, BJ_W = 116, BJ_H = 66, BJ_GROUND = 216;
struct BlockJump {
  bool ready; int8_t shown[2]; int8_t todo[2]; int count, at, phase;
  uint32_t t0, lastMs, bumpMs[2]; float x; bool left, hit;
} bj;

void drawBlock(int i, int value, uint32_t ms) {
  uint32_t since = ms - bj.bumpMs[i];
  int hop = (bj.bumpMs[i] && since < 300) ? (int)(sinf(since / 300.0f * PI) * 14) : 0;
  int x = BJ_X[i] - BJ_W / 2, y = BJ_TOP - hop;
  rrect(x + 3, y + 5, BJ_W, BJ_H, 14, NAVY, 70);                    // shadow
  rrect(x, y, BJ_W, BJ_H, 14, {0xF4, 0xA2, 0x3C});                  // edge
  rrect(x + 4, y + 4, BJ_W - 8, BJ_H - 10, 11, {0xFF, 0xF4, 0xDD});  // face
  char b[4];
  snprintf(b, sizeof(b), "%02d", value);
  drawNumber(gMid, b, BJ_X[i], y + BJ_H / 2 - 2, NAVY);
}

void drawClockBlock(const tm* t, bool golden, uint32_t ms) {
  const Scene& sc = golden ? SC_GOLD : SC_DAY;
  float sec = ms / 1000.0f;
  sky(sc.skyTop, sc.skyBot);
  drawCloud(fmodf(40 + sec * 2.2f, SW + 80) - 60, 150, 0.9f, sc.cloud);
  drawCloud(fmodf(220 + sec * 1.4f, SW + 80) - 60, 168, 0.6f, sc.cloud);

  // ground: grass on top, soil with pebbles below
  fb.fillRect(0, BJ_GROUND, SW, SH - BJ_GROUND, c888({0x8A, 0x5A, 0x35}));
  fb.fillRect(0, BJ_GROUND, SW, 7, c888({0x4C, 0xB8, 0x4A}));
  for (int x = 6; x < SW; x += 22) disc(x, BJ_GROUND + 1, 5, {0x4C, 0xB8, 0x4A});
  for (int i = 0; i < 14; i++) disc((i * 53 + 17) % SW, BJ_GROUND + 13 + (i * 7) % 12, 1.6f, {0x6E, 0x45, 0x27});

  int now[2] = {t ? t->tm_hour : 0, t ? t->tm_min : 0};
  if (!bj.ready) { bj.shown[0] = now[0]; bj.shown[1] = now[1]; bj.x = 160; bj.phase = PJ_IDLE; bj.ready = true; bj.lastMs = ms; }
  float dt = min(0.2f, (ms - bj.lastMs) / 1000.0f);
  bj.lastMs = ms;

  // the character's turn: the blocks that are out of date, hours first
  int charH = 40;
#ifdef HAS_CHARACTER
  if (hasChar()) charH = CHARS[charIdx].sh;
#endif
  float peak = max(14, (BJ_GROUND - charH) - (BJ_TOP + BJ_H) + 6), jump = 0;
  if (bj.phase == PJ_IDLE) {
    bj.count = 0;
    for (int i = 0; i < 2; i++) if (bj.shown[i] != now[i]) bj.todo[bj.count++] = i;
    if (bj.count) { bj.at = 0; bj.phase = PJ_RUN; }
    else if (fabsf(bj.x - 160) > 1) bj.x += (bj.x < 160 ? 1 : -1) * min(fabsf(bj.x - 160), 90 * dt);   // back to the middle
  }
  if (bj.phase == PJ_RUN) {
    float goal = BJ_X[bj.todo[bj.at]];
    bj.left = goal < bj.x;
    float step = 140 * dt;
    if (fabsf(goal - bj.x) <= step) { bj.x = goal; bj.phase = PJ_JUMP; bj.t0 = ms; bj.hit = false; }
    else bj.x += bj.left ? -step : step;
  } else if (bj.phase == PJ_JUMP) {
    float u = (ms - bj.t0) / 520.0f;
    int d = bj.todo[bj.at];
    if (u >= 0.5f && !bj.hit) { bj.shown[d] = now[d]; bj.bumpMs[d] = ms; bj.hit = true; }   // bump: the block changes
    if (u >= 1) { u = 1; bj.at++; bj.phase = bj.at < bj.count ? PJ_RUN : PJ_IDLE; }
    jump = 4 * peak * u * (1 - u);
  }

  drawBlock(0, bj.shown[0], ms);
  drawBlock(1, bj.shown[1], ms);
  if ((ms / 500) % 2 == 0) { disc(160, BJ_TOP + 20, 4, NAVY); disc(160, BJ_TOP + 44, 4, NAVY); }

#ifdef HAS_CHARACTER
  if (hasChar()) drawChar(false, (int)bj.x, BJ_GROUND + 2 - (int)jump, bj.phase == PJ_IDLE ? 0 : ms, 255, bj.left);
  else
#endif
  drawSun(bj.x, BJ_GROUND - 20 - jump, 14, sec / 4, SUN, SUNRAY, bj.phase == PJ_JUMP ? 2 : 0);

  // top line: weather, date, next alarm
  bool wxNow = t && wx.ok && wx.day == t->tm_yday;
  drawWx(16, 15, wxNow ? wxKind(wx.code) : WX_CLEAR, false, sc.skyTop);
  if (wxNow) drawTemps(34, 14, WHITE, sc.skyTop);
  char d[24];
  if (t) strftime(d, sizeof(d), dateKnown ? "%a %d %b" : "%A", t);
  else snprintf(d, sizeof(d), "Tap to set the time");
  label(d, 160, 15, WHITE);
  if (alarmOn && alarmDays) {
    char a[8];
    snprintf(a, sizeof(a), "%02d:%02d", alarmH, alarmM);
    drawBell(246, 12, WHITE);
    label(a, 286, 15, WHITE);
  }
}

// touch areas
const Btn B_TAB_A = {0, 0, 64, 32}, B_TAB_C = {64, 0, 64, 32}, B_TAB_U = {128, 0, 64, 32}, B_TAB_M = {192, 0, 64, 32}, B_TAB_W = {256, 0, 64, 32};
const Btn B_WCANCEL = {80, 194, 160, 46}, B_WSET = {50, 106, 220, 46};
const Btn B_HUP = {60, 32, 80, 40},   B_HDN = {60, 121, 80, 40};
const Btn B_MUP = {180, 32, 80, 40},  B_MDN = {180, 121, 80, 40};
const Btn B_DAYS = {13, 161, 294, 33};                            // 7 chips, 42 px apart, Monday first
const Btn B_TOG = {12, 194, 144, 46}, B_OK = {164, 194, 144, 46};
const Btn B_SNOOZE = {10, 180, 190, 56}, B_STOP = {200, 180, 112, 56};
const Btn B_CHAR_MID = {105, 122, 110, 78}, B_CHAR_SKY = {0, 150, 86, 90};           // the character on the clock
const Btn B_CHAR_LOW = {0, 150, 320, 90};                                             // ... in the pixel theme: anywhere along the ground

bool hit(const Btn& b, int x, int y) { return x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h; }

void drawRoundBtn(float cx, float cy, bool up) {
  disc(cx, cy + 3, 16, SAND);
  disc(cx, cy, 16, WHITE);
  drawChevron(cx, cy, up, RED);
}

void drawSet() {
  for (int i = 0; i < SW * SH; i++) FB[i] = pack(CREAM);
  rrect(0, 0, SW, 30, 0, RED);
  rrect(setTab == 0 ? 2 : 66, 4, 60, 22, 11, WHITE);
  label("ALARM", 32, 16, setTab == 0 ? RED : WHITE);
  label("CLOCK", 96, 16, setTab == 1 ? RED : WHITE);
  label("MUSIC", 160, 16, WHITE);
  label("MORE", 224, 16, WHITE);
  label("WI-FI", 288, 16, WHITE);

  drawRoundBtn(100, 51, true);  drawRoundBtn(220, 51, true);
  drawRoundBtn(100, 141, false); drawRoundBtn(220, 141, false);
  char b[4];
  snprintf(b, sizeof(b), "%02d", setTab == 0 ? alarmH : clockH); drawNumber(gMid, b, 100, 96, NAVY);
  drawNumber(gMid, ":", 160, 96, NAVY);
  snprintf(b, sizeof(b), "%02d", setTab == 0 ? alarmM : clockM); drawNumber(gMid, b, 220, 96, NAVY);

  // weekdays, Monday first: the alarm's days, or today's weekday on the clock tab
  for (int i = 0; i < 7; i++) {
    int wd = (i + 1) % 7, x = 15 + i * 42;
    bool on = setTab == 0 ? (alarmDays >> wd) & 1 : wd == clockWd;
    rrect(x, 164, 38, 26, 13, !on ? SAND : setTab == 1 ? RED : isWeekend(wd) ? ORANGE : NAVY);
    label(DAY1[wd], x + 19, 177, on ? WHITE : DIM);
  }

  if (setTab == 0) {
    pill(16, 198, 134, 34, alarmOn ? GREEN : GREY, 0);
    label(alarmOn ? "ALARM ON" : "ALARM OFF", alarmOn ? 70 : 96, 215, WHITE);
    disc(alarmOn ? 133 : 33, 215, 12, WHITE);
  } else {
    label("Set the time", 83, 207, DIM);
    label("and today", 83, 224, DIM);
  }
  pill(170, 198, 134, 34, NAVY, 0);
  label("DONE", 237, 215, WHITE);
}

void drawRing(const tm* t, uint32_t ms) {
  const RGB bg = {0xFF, 0xD2, 0x3F}, ray = {0xFF, 0xC2, 0x1A}, body = {0xFF, 0x8A, 0x1F};
  float sec = (ms - ringStartMs) / 1000.0f;
  fb.fillScreen(c888(bg));
  for (int i = 0; i < 8; i++) {                                   // turning sunburst
    float a0 = sec * 0.5f + i * PI / 4, a1 = a0 + PI / 8;
    fb.fillTriangle(160, 110, 160 + cosf(a0) * 300, 110 + sinf(a0) * 300,
                    160 + cosf(a1) * 300, 110 + sinf(a1) * 300, c888(ray));
  }
  float bounce = fabsf(sinf(sec * 5.0f)) * 9;
#ifdef HAS_CHARACTER
  if (hasChar()) drawChar(true, 160, 122 - (int)bounce, ms);
  else
#endif
  drawSun(160, 68 - bounce, 30, sec * 1.2f, body, body, 2);

  char buf[8];
  if (t) snprintf(buf, sizeof(buf), "%02d:%02d", t->tm_hour, t->tm_min);
  else   snprintf(buf, sizeof(buf), "%02d:%02d", alarmH, alarmM);
  drawNumber(gSmall, buf, 160, 146, NAVY);
  if (t && wx.ok && wx.day == t->tm_yday) label(wxHint(), 160, 174, NAVY);   // what to wear today

  pill(16, 186, 178, 42, NAVY);
  label("SNOOZE", 105, 208, WHITE, MEDIUM);
  pill(204, 186, 100, 42, {0xC8, 0x1E, 0x1E});
  label("STOP", 254, 208, WHITE, MEDIUM);
}

// ---------------- Odometer, Pomodoro, Launch, Flip clock and Nixie themes ----------------
// Looks taken from the "Number Animations" demos on aicssanimations.com (mechanical
// odometer, Pomodoro focus timer, launch countdown, flip clock, Nixie tube counter);
// drawn from scratch for this screen, no code from those demos is used.
const RGB AC_BLUE = {0x3B, 0x82, 0xF6};
const RGB BLACK = {0, 0, 0};
bool themeBusy = false;                                            // something is moving: the main loop draws faster

static inline float easeOut(float u) { u = constrain(u, 0.0f, 1.0f); return 1 - powf(1 - u, 4); }
static inline float backOut(float u) {                              // overshoots a little, then settles
  u = constrain(u, 0.0f, 1.0f) - 1;
  return 1 + 2.2f * u * u * u + 1.2f * u * u;
}

// one digit mask centred on (cx, cy), squeezed vertically by sy around cy, only rows y0..y1-1
void glyphClip(const GlyphSet& g, int d, float cx, float cy, RGB col, int y0, int y1, float sy = 1, int alpha = 255) {
  const uint8_t* m = (d >= 0 && d <= 9) ? g.mask[d] : nullptr;
  if (!m || sy <= 0.02f || alpha <= 0) return;
  int ox = (int)lroundf(cx - g.w / 2.0f);
  y0 = max(y0, 0); y1 = min(y1, SH);
  for (int y = y0; y < y1; y++) {
    int r = (int)floorf((y + 0.5f - cy) / sy + g.h / 2.0f);
    if (r < 0 || r >= g.h) continue;
    const uint8_t* row = m + r * g.w;
    for (int i = 0; i < g.w; i++) if (row[i]) px(ox + i, y, col, alpha >= 255 ? row[i] : (row[i] * alpha) >> 8);
  }
}

void drawMask(const uint8_t* m, int w, int h, int ox, int oy, RGB col, int alpha) {
  if (!m || alpha <= 0) return;
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) { int a = m[y * w + x]; if (a) px(ox + x, oy + y, col, (a * alpha) >> 8); }
}

float digitAnim(DigitAnim& a, int d, uint32_t ms, uint32_t dur) {   // 0..1, 1 = settled
  if (a.cur < 0) { a.cur = a.prev = d; a.t0 = ms - dur; }
  if (d != a.cur) { a.prev = a.cur; a.cur = d; a.t0 = ms; }
  float u = (ms - a.t0) / (float)dur;
  if (u < 1) themeBusy = true;
  return min(u, 1.0f);
}

// digits and ':' centred on (cx, cy), each digit kept inside a window of 1.4 digit heights.
// mode 0: a new digit rolls up from below. mode 1: it drops in from above and bounces
void rollNumber(const GlyphSet& g, const char* s, DigitAnim* an, float cx, float cy, RGB col, RGB colonCol,
                uint32_t ms, int mode) {
  float gap = g.gap, adv = (g.w - 2) + gap, colonAdv = g.r * 2 + gap * 1.2f, total = -gap;
  for (const char* p = s; *p; p++) total += isdigit((uint8_t)*p) ? adv : colonAdv;
  float x = cx - total / 2, win = (g.h - 2) * 0.7f;
  int y0 = (int)(cy - win), y1 = (int)(cy + win), k = 0;
  for (const char* p = s; *p; p++) {
    if (isdigit((uint8_t)*p)) {
      int d = *p - '0';
      DigitAnim& a = an[k++];
      float u = digitAnim(a, d, ms, mode ? 380 : 420), dcx = x + (g.w - 2) / 2.0f;
      if (u >= 1) glyphClip(g, d, dcx, cy, col, y0, y1);
      else if (mode == 0) {
        float e = easeOut(u), pitch = g.h * 1.05f;
        glyphClip(g, a.prev, dcx, cy - e * pitch, col, y0, y1);
        glyphClip(g, d, dcx, cy + (1 - e) * pitch, col, y0, y1);
      } else {
        int in = (int)(min(1.0f, u * 2.5f) * 255);
        glyphClip(g, a.prev, dcx, cy + u * g.h * 0.5f, col, y0, y1, 1, 255 - in);
        glyphClip(g, d, dcx, cy - (1 - backOut(u)) * g.h * 0.6f, col, y0, y1, 1, in);
      }
      x += adv;
    } else {
      if (*p == ':') {
        float dy = (g.h - 2 - 2 * g.r) * 0.24f;
        disc(x + g.r, cy - dy, g.r, colonCol); disc(x + g.r, cy + dy, g.r, colonCol);
      }
      x += colonAdv;
    }
  }
}

// fades rows y0..y0+band and y1-band..y1 into the background: digits roll out of sight softly
void fadeRows(int x0, int x1, int y0, int y1, RGB bg, int band) {
  for (int i = 0; i < band; i++) {
    int a = 255 - 255 * i / band;
    for (int x = x0; x < x1; x++) { px(x, y0 + i, bg, a); px(x, y1 - 1 - i, bg, a); }
  }
}

// weather on the left, the date in the middle, the next alarm on the right
void themeTopLine(const tm* t, RGB ink, RGB soft, RGB bg) {
  bool wxNow = t && wx.ok && wx.day == t->tm_yday;
  drawWx(16, 15, wxNow ? wxKind(wx.code) : WX_CLEAR, false, bg);
  if (wxNow) drawTemps(34, 14, ink, bg);
  char b[24];
  if (t && dateKnown) { strftime(b, sizeof(b), "%a %d %b", t); label(b, 160, 14, ink); }
  else if (!t) label("Tap to set the time", 160, 14, ink);
  if (alarmOn && alarmDays) {
    snprintf(b, sizeof(b), "%02d:%02d", alarmH, alarmM);
    drawBell(248, 12, soft);
    label(b, 288, 15, ink);
  }
}

// ---- Odometer: hours, minutes and seconds on rolling drums ----
void odoDrum(float x, float y, float w, float h, DigitAnim& an, int d, uint32_t ms, bool hot) {
  RGB edge = hot ? mix(BLACK, AC_BLUE, 0.35f) : RGB{0x0A, 0x0A, 0x0A};
  RGB mid  = hot ? mix(AC_BLUE, WHITE, 0.12f) : RGB{0x2A, 0x2A, 0x2A};
  float u = digitAnim(an, d, ms, 600), e = u * u * (3 - 2 * u), pitch = h, cy = y + h / 2;
  RGB ink = hot ? WHITE : RGB{0xF4, 0xF4, 0xF5};
  // a cylinder: light in the middle, dark towards the top and bottom, digits shaded the same way.
  // The drum turns upwards; numbers are a whole drum apart, so only the one showing is seen
  float c0 = cy - e * pitch, c1 = cy + (1 - e) * pitch;              // centres of the old and the new number
  int ox = (int)lroundf(x + w / 2 - gOdo.w / 2.0f);
  for (int r = 0; r < (int)h; r++) {
    int py = (int)y + r;
    if (py < 0 || py >= SH) continue;
    float v = (r - h / 2) / (h / 2), shade = fabsf(v * v * v) * 0.92f;
    RGB bg = mix(mix(edge, mid, 1 - v * v), BLACK, shade), k = mix(ink, BLACK, shade);
    uint16_t pb = pack(bg), *row = &FB[py * SW + (int)x];
    for (int i = 0; i < (int)w; i++) row[i] = pb;
    for (int n = 0; n < 2; n++) {
      if (n == 0 && u >= 1) continue;
      const uint8_t* m = gOdo.mask[n ? d : an.prev];
      int gr = (int)floorf(py + 0.5f - (n ? c1 : c0) + gOdo.h / 2.0f);
      if (!m || gr < 0 || gr >= gOdo.h) continue;
      const uint8_t* mr = m + gr * gOdo.w;
      for (int i = 0; i < gOdo.w; i++) if (mr[i]) px(ox + i, py, k, mr[i]);
    }
  }
  fb.fillRect((int)x, (int)(cy - h * 0.12f), (int)w, 1, c888(mix(mid, WHITE, 0.08f)));   // faint highlight
}

void drawClockOdometer(const tm* t, uint32_t ms) {
  const Theme& th = THEMES[themeIdx];
  const RGB soft = {0x71, 0x71, 0x7A};
  themeBusy = false;
  fb.fillScreen(c888(th.bg));
  themeTopLine(t, th.ink, soft, th.bg);
  int v[6] = {0, 0, 0, 0, 0, 0};
  if (t) { v[0] = t->tm_hour / 10; v[1] = t->tm_hour % 10; v[2] = t->tm_min / 10; v[3] = t->tm_min % 10; v[4] = t->tm_sec / 10; v[5] = t->tm_sec % 10; }
  static DigitAnim an[6];
  const float W = 44, H = 158, Y = 44;                              // tall drums, the case nearly fills the screen
  const float X[6] = {10, 57, 115, 162, 220, 267};
  rrect(1, Y - 9, 318, H + 18, 8, {0x1C, 0x1C, 0x1F});              // the housing, with a thin light rim
  rrect(2, Y - 8, 316, H + 16, 7, {0x05, 0x05, 0x05});
  for (int i = 0; i < 6; i++) odoDrum(X[i], Y, W, H, an[i], v[i], ms, i == 5);
  for (int k = 0; k < 2; k++) {                                     // separators between the pairs
    float sx = k ? 213.5f : 108.5f;
    disc(sx, Y + H * 0.36f, 3, soft); disc(sx, Y + H * 0.64f, 3, soft);
  }
  label("HRS", 55, Y + H + 21, soft); label("MIN", 160, Y + H + 21, soft); label("SEC", 265, Y + H + 21, soft);
}

// ---- Pomodoro: 25 minutes of focus, then a break; tap the button to start or stop ----
enum { POMO_IDLE, POMO_FOCUS, POMO_BREAK };
const uint32_t POMO_FOCUS_MS = 25 * 60000UL, POMO_BREAK_MS = 5 * 60000UL, POMO_LONG_MS = 15 * 60000UL;
const Btn B_POMO = {70, 188, 180, 44};
int pomoMode = POMO_IDLE, pomoDone = 0, pomoChime = 0;           // pomoDone: focus sessions finished, of four
uint32_t pomoEndMs = 0, pomoLenMs = 0, pomoChimeMs = 0;

void pomoStart(uint32_t ms, int mode) {
  pomoMode = mode;
  pomoLenMs = mode == POMO_FOCUS ? POMO_FOCUS_MS : pomoDone >= 4 ? POMO_LONG_MS : POMO_BREAK_MS;
  pomoEndMs = ms + pomoLenMs;
}

void pomoTap(uint32_t ms) {
  if (pomoMode != POMO_IDLE) { pomoMode = POMO_IDLE; return; }
  if (pomoDone >= 4) pomoDone = 0;                                  // a new round of four
  pomoStart(ms, POMO_FOCUS);
}

// runs every loop, on any screen: ends a session and plays a little chime
void pomoUpdate(uint32_t ms) {
  if (pomoMode != POMO_IDLE && (int32_t)(ms - pomoEndMs) >= 0) {
    pomoChime = 3; pomoChimeMs = ms;
    if (pomoMode == POMO_FOCUS) { pomoDone++; pomoStart(ms, POMO_BREAK); }
    else pomoMode = POMO_IDLE;
  }
  if (pomoChime && ms - pomoChimeMs >= 260) { beep(pomoChime == 2 ? 2000 : 1600); pomoChime--; pomoChimeMs = ms; }
}

void drawClockPomodoro(const tm* t, uint32_t ms) {
  const Theme& th = THEMES[themeIdx];
  const RGB soft = {0x64, 0x74, 0x8B};
  RGB ac = pomoMode == POMO_BREAK ? RGB{0x22, 0xC5, 0x5E} : AC_BLUE;
  themeBusy = false;
  fb.fillScreen(c888(th.bg));
  char b[16];

  // top row: what is running, the clock, the four sessions
  const char* chip = pomoMode == POMO_FOCUS ? "Focus" : pomoMode == POMO_BREAK ? "Break" : "Ready";
  rrect(10, 8, 92, 26, 13, mix(th.bg, ac, 0.18f));
  float pulse = pomoMode ? 0.35f + 0.65f * (0.5f + 0.5f * cosf(ms / 2000.0f * 2 * PI)) : 1;
  disc(26, 21, 4.5f, ac, (int)(255 * pulse));
  label(chip, 64, 21, ac);
  if (pomoMode != POMO_IDLE && t) { snprintf(b, sizeof(b), "%02d:%02d", t->tm_hour, t->tm_min); label(b, 160, 21, soft, MEDIUM); }
  for (int i = 0; i < 4; i++) {
    float cx = 248 + i * 20;
    if (i < pomoDone + (pomoMode == POMO_FOCUS ? 1 : 0)) disc(cx, 21, 5, ac);
    else { disc(cx, 21, 5, mix(th.bg, th.ink, 0.3f)); disc(cx, 21, 3.8f, th.bg); }
  }

  // the big number: time left, or the clock while nothing runs
  uint32_t left = 0;
  if (pomoMode != POMO_IDLE) {
    left = (int32_t)(pomoEndMs - ms) > 0 ? pomoEndMs - ms : 0;
    uint32_t s = (left + 999) / 1000;
    snprintf(b, sizeof(b), "%02u:%02u", (unsigned)(s / 60), (unsigned)(s % 60));
  } else if (t) snprintf(b, sizeof(b), "%02d:%02d", t->tm_hour, t->tm_min);
  else snprintf(b, sizeof(b), "00:00");
  static DigitAnim an[4];
  const float cy = 100, win = (gBig.h - 2) * 0.7f;
  rollNumber(gBig, b, an, 160, cy, th.ink, mix(th.bg, th.ink, 0.35f), ms, 0);
  fadeRows(0, SW, (int)(cy - win), (int)(cy + win), th.bg, (int)(win * 0.3f));

  // progress, and the button
  if (pomoMode != POMO_IDLE) {
    float prog = 1 - left / (float)pomoLenMs;
    rrect(40, 160, 240, 6, 3, mix(th.bg, th.ink, 0.12f));
    rrect(40, 160, max(6.0f, 240 * prog), 6, 3, ac);
  } else label("25 min focus, then a 5 min break", 160, 163, soft);
  bool on = pomoMode != POMO_IDLE;
  rrect(B_POMO.x, B_POMO.y, B_POMO.w, B_POMO.h, 22, on ? mix(th.bg, th.ink, 0.12f) : ac);
  label(on ? "STOP" : "START FOCUS", 160, B_POMO.y + 22, on ? th.ink : WHITE, MEDIUM);
}

// ---- Launch: the clock, and a countdown to the next alarm ----
time_t nextAlarmTime(const tm& t) {
  if (snoozeUntil) return snoozeUntil;
  if (!alarmOn || !alarmDays) return 0;
  for (int i = 0; i <= 7; i++) {
    int wd = (t.tm_wday + i) % 7;
    bool later = i > 0 || t.tm_hour * 60 + t.tm_min < alarmH * 60 + alarmM;
    if (later && ((alarmDays >> wd) & 1)) {
      tm a = t; a.tm_mday += i; a.tm_hour = alarmH; a.tm_min = alarmM; a.tm_sec = 0; a.tm_isdst = -1;
      return mktime(&a);
    }
  }
  return 0;
}

void drawRocket(float x, float y, uint32_t ms, bool flame) {
  if (flame) { float f = 5 + 2.5f * sinf(ms / 45.0f); capsule(x - 13 - f, y, x - 10, y, 2.6f, ORANGE); }
  capsule(x - 10, y - 5, x - 13, y - 9, 1.6f, RED);                // fins
  capsule(x - 10, y + 5, x - 13, y + 9, 1.6f, RED);
  capsule(x - 10, y, x + 5, y, 4.6f, {0xE5, 0xE7, 0xEB});           // body
  disc(x + 7, y, 3.2f, RED);                                        // nose
  disc(x - 1, y, 1.9f, AC_BLUE);                                    // window
}

void drawClockLaunch(const tm* t, uint32_t ms) {
  const Theme& th = THEMES[themeIdx];
  const RGB soft = {0x64, 0x74, 0x8B};
  themeBusy = false;
  fb.fillScreen(c888(th.bg));
  themeTopLine(t, th.ink, soft, th.bg);
  char b[16];
  if (t) snprintf(b, sizeof(b), "%02d%c%02d", t->tm_hour, (ms / 500) % 2 ? ' ' : ':', t->tm_min);
  else snprintf(b, sizeof(b), "00:00");
  drawNumber(gMid, b, 160, 64, th.ink);

  time_t now = time(nullptr), launch = t ? nextAlarmTime(*t) : 0;
  long rem = launch > now ? (long)(launch - now) : 0;
  label(launch ? (snoozeUntil ? "T-MINUS  -  SNOOZE ENDS" : "T-MINUS  -  WAKE-UP") : "NO LAUNCH SCHEDULED", 160, 104, soft);
  int val[4] = {(int)(rem / 86400), (int)(rem / 3600 % 24), (int)(rem / 60 % 60), (int)(rem % 60)};
  static const char* const UNIT[4] = {"DAYS", "HRS", "MIN", "SEC"};
  static DigitAnim an[8];
  for (int i = 0; i < 4; i++) {
    float x = 12 + i * 76;
    rrect(x, 118, 68, 58, 8, mix(th.bg, AC_BLUE, 0.22f));
    rrect(x + 1, 119, 66, 56, 7, mix(th.bg, AC_BLUE, 0.12f));
    snprintf(b, sizeof(b), "%02d", min(val[i], 99));
    rollNumber(gSmall, b, an + 2 * i, x + 34, 147, AC_BLUE, AC_BLUE, ms, 1);
    label(UNIT[i], (int)x + 34, 190, soft);
  }

  // the rocket crosses the last twelve hours before the launch
  float prog = launch ? 1 - min(1.0f, rem / 43200.0f) : 0;
  rrect(30, 220, 260, 4, 2, mix(th.bg, th.ink, 0.15f));
  if (prog > 0) rrect(30, 220, 260 * prog, 4, 2, AC_BLUE);
  disc(294, 222, 4, launch ? AC_BLUE : soft);
  drawRocket(34 + 250 * prog, 222, ms, launch != 0);
}

// ---- Flip clock: cards whose top half falls over the hinge ----
void flipCard(const GlyphSet& g, float x, float y, float w, float h, DigitAnim& an, int d, uint32_t ms) {
  const RGB card = {0x1A, 0x2F, 0x54}, ink = {0xF8, 0xFA, 0xFC};
  float u = digitAnim(an, d, ms, 620), hinge = y + h / 2, cx = x + w / 2, hh = h / 2, r = h * 0.07f;
  int old = an.prev;
  rrect(x + 1, y + 3, w, h, r, BLACK, 110);                         // shadow
  rrect(x, y, w, h, r, card);
  glyphClip(g, d, cx, hinge, ink, (int)y, (int)hinge);              // top: already the new digit
  glyphClip(g, u < 1 ? old : d, cx, hinge, ink, (int)hinge, (int)(y + h));   // bottom: the old one until the flap lands
  if (u < 1) {
    if (u < 0.5f) {                                                 // the old top half falls towards us
      float e = u / 0.5f, s = cosf(e * e * PI / 2);
      RGB c = mix(card, BLACK, 0.45f * (1 - s)), k = mix(ink, BLACK, 0.45f * (1 - s));
      rrect(x, hinge - hh * s, w, hh * s, r * s, c);
      glyphClip(g, old, cx, hinge, k, (int)(hinge - hh * s), (int)hinge, s);
    } else {                                                        // and the new bottom half lands
      float e = (u - 0.5f) / 0.5f, s = min(1.0f, sinf(e * PI / 2) * 1.04f);
      RGB c = mix(card, BLACK, 0.3f * (1 - s)), k = mix(ink, BLACK, 0.3f * (1 - s));
      rrect(x, hinge, w, hh * s, r * s, c);
      glyphClip(g, d, cx, hinge, k, (int)hinge, (int)(hinge + hh * s), s);
    }
  }
  fb.fillRect((int)x, (int)hinge - 1, (int)w, 2, c888(mix(card, BLACK, 0.6f)));   // the hinge
}

void drawClockFlip(const tm* t, uint32_t ms) {
  const Theme& th = THEMES[themeIdx];
  const RGB soft = {0x64, 0x74, 0x8B};
  themeBusy = false;
  fb.fillScreen(c888(th.bg));
  themeTopLine(t, th.ink, soft, th.bg);
  int v[6] = {0, 0, 0, 0, 0, 0};
  if (t) { v[0] = t->tm_hour / 10; v[1] = t->tm_hour % 10; v[2] = t->tm_min / 10; v[3] = t->tm_min % 10; v[4] = t->tm_sec / 10; v[5] = t->tm_sec % 10; }
  static DigitAnim an[6];
  const float X[4] = {8, 80, 174, 246};
  for (int i = 0; i < 4; i++) flipCard(gBig, X[i], 42, 66, 122, an[i], v[i], ms);
  disc(160, 86, 5, AC_BLUE); disc(160, 120, 5, AC_BLUE);
  flipCard(gSmall, 116, 180, 42, 52, an[4], v[4], ms);               // seconds
  flipCard(gSmall, 162, 180, 42, 52, an[5], v[5], ms);
}

// ---- Nixie: glowing orange numbers in glass tubes ----
GlyphSet gNixie;
const int NIX_PAD = 9;
int nixGW = 0, nixGH = 0;
uint8_t* nixGlow[10];                                              // blurred digits: the glow around the lit one
uint8_t* nixAll = nullptr;                                         // all ten cathodes, faintly visible when unlit

void buildNixie() {
  buildGlyphs(gNixie, GLYPHS, 94, 2.4f, false, 1.1f);
  int w = gNixie.w, h = gNixie.h, W = w + 2 * NIX_PAD, H = h + 2 * NIX_PAD, R = 4;
  nixGW = W; nixGH = H;
  uint16_t* a = (uint16_t*)allocBig(W * H * 2);
  uint16_t* b = (uint16_t*)allocBig(W * H * 2);
  nixAll = (uint8_t*)allocBig(w * h);
  if (nixAll) memset(nixAll, 0, w * h);
  for (int d = 0; d < 10; d++) {
    nixGlow[d] = (uint8_t*)allocBig(W * H);
    const uint8_t* m = gNixie.mask[d];
    if (!a || !b || !nixGlow[d] || !m) continue;
    memset(a, 0, W * H * 2);
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++) {
        a[(y + NIX_PAD) * W + x + NIX_PAD] = m[y * w + x];
        if (nixAll) nixAll[y * w + x] = max(nixAll[y * w + x], m[y * w + x]);
      }
    for (int pass = 0; pass < 2; pass++) {                          // two box blurs, across then down
      for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
          int s = 0; for (int k = -R; k <= R; k++) { int q = x + k; if (q >= 0 && q < W) s += a[y * W + q]; }
          b[y * W + x] = s / (2 * R + 1);
        }
      for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
          int s = 0; for (int k = -R; k <= R; k++) { int q = y + k; if (q >= 0 && q < H) s += b[q * W + x]; }
          a[y * W + x] = s / (2 * R + 1);
        }
    }
    for (int i = 0; i < W * H; i++) nixGlow[d][i] = (uint8_t)min(255, a[i] * 3);
  }
  free(a); free(b);
}

void nixieTube(float x, float y, float w, float h, int d, float bright) {
  const RGB glow = {0xFF, 0x8A, 0x2B}, core = {0xFF, 0xE6, 0xC4};
  float cx = x + w / 2, cy = y + h / 2;
  rrect(x, y, w, h, 16, {0x0D, 0x09, 0x07});                        // the glass
  disc(cx, cy, w * 0.42f, glow, 18);
  drawMask(nixAll, gNixie.w, gNixie.h, (int)lroundf(cx - gNixie.w / 2.0f), (int)lroundf(cy - gNixie.h / 2.0f), {0x5A, 0x3C, 0x28}, 70);
  if (d >= 0) {
    drawMask(nixGlow[d], nixGW, nixGH, (int)lroundf(cx - nixGW / 2.0f), (int)lroundf(cy - nixGH / 2.0f), glow, (int)(200 * bright));
    glyphClip(gNixie, d, cx, cy, core, (int)y, (int)(y + h), 1, (int)(255 * bright));
  }
  for (int my = (int)y + 10; my < y + h - 8; my += 6)               // the anode mesh in front
    for (int mx = (int)x + 6 + ((my / 6) % 2) * 3; mx < x + w - 5; mx += 6) px(mx, my, BLACK, 110);
  capsule(x + 8, y + 18, x + 8, y + h - 18, 1.3f, WHITE, 26);      // a glint on the glass
}

uint16_t* nixCache[10][2];                                         // finished tubes: digit, flicker

void nixieTubeCached(int x, int y, int w, int h, int d, bool dim) {
  uint16_t*& c = nixCache[d][dim];
  if (c) { for (int r = 0; r < h; r++) memcpy(&FB[(y + r) * SW + x], c + r * w, w * 2); return; }
  nixieTube(x, y, w, h, d, dim ? 0.9f : 1.0f);                      // the case behind is the same at every x
  c = (uint16_t*)allocBig(w * h * 2);
  if (c) for (int r = 0; r < h; r++) memcpy(c + r * w, &FB[(y + r) * SW + x], w * 2);
}

void drawClockNixie(const tm* t, uint32_t ms) {
  const Theme& th = THEMES[themeIdx];
  const RGB soft = {0x9C, 0x7A, 0x5C};
  themeBusy = false;
  fb.fillScreen(c888(th.bg));
  themeTopLine(t, th.ink, soft, th.bg);
  rrect(4, 34, 312, 172, 10, {0x2A, 0x1D, 0x14});                  // the wooden case
  for (int r = 0; r < 164; r++) fb.fillRect(10, 38 + r, 300, 1, c888(mix({0x2A, 0x1D, 0x14}, {0x12, 0x0C, 0x08}, r / 163.0f)));
  int v[4] = {0, 0, 0, 0};
  if (t) { v[0] = t->tm_hour / 10; v[1] = t->tm_hour % 10; v[2] = t->tm_min / 10; v[3] = t->tm_min % 10; }
  // when the minute changes every tube runs through its numbers, then they land left to right
  static int shown = -1; static uint32_t scrambleMs = 0;
  int key = v[0] * 1000 + v[1] * 100 + v[2] * 10 + v[3];
  if (key != shown) { shown = key; scrambleMs = ms; }
  const int X[4] = {16, 84, 172, 240};
  for (int i = 0; i < 4; i++) {
    int d = v[i];
    if (ms - scrambleMs < 560 + i * 120u) { d = (int)(((ms / 70) * 7 + i * 3 + (ms / 70) % 5) % 10); themeBusy = true; }
    uint32_t f = (ms / 160) * 2654435761u + i * 40503u;            // a slight flicker
    nixieTubeCached(X[i], 44, 64, 154, d, (f >> 28) == 0);
  }
  if ((ms / 1000) % 2 == 0) { disc(160, 104, 4, {0xFF, 0x8A, 0x2B}); disc(160, 140, 4, {0xFF, 0x8A, 0x2B}); }
}

// ---------------- Touch calibration ----------------
// Tap four dots; a straight-line fit from the raw positions to the dots is saved.
const int CAL_PT[4][2] = {{30, 30}, {290, 30}, {290, 210}, {30, 210}};
int calStep = 0, calRaw[4][2];

void startCal() { screen = SCR_CAL; calStep = 0; }

void drawCal(uint32_t ms) {
  for (int i = 0; i < SW * SH; i++) FB[i] = pack(CREAM);
  label("Tap the red dot", 160, 108, NAVY, MEDIUM);
  char b[8];
  snprintf(b, sizeof(b), "%d / 4", calStep + 1);
  label(b, 160, 136, DIM);
  disc(CAL_PT[calStep][0], CAL_PT[calStep][1], 16, SAND);
  disc(CAL_PT[calStep][0], CAL_PT[calStep][1], 9 + 2 * sinf(ms / 200.0f), RED);
}

void calTap() {
  calRaw[calStep][0] = rawX; calRaw[calStep][1] = rawY;
  Serial.printf("CAL %d raw %d %d\n", calStep, rawX, rawY);
  if (++calStep < 4) return;
  TouchCal best = tcal;
  float bestSpan = 0;
  for (int sw = 0; sw < 2; sw++) {                                // try both ways round, keep the wider spread
    float u[4], v[4];
    for (int i = 0; i < 4; i++) { u[i] = calRaw[i][sw ? 1 : 0]; v[i] = calRaw[i][sw ? 0 : 1]; }
    float du = (u[1] + u[2] - u[0] - u[3]) / 2, dv = (v[2] + v[3] - v[0] - v[1]) / 2;
    if (fabsf(du) < 80 || fabsf(dv) < 60 || fabsf(du * dv) <= bestSpan) continue;
    bestSpan = fabsf(du * dv);
    best.swap = sw;
    best.ax = (CAL_PT[1][0] - CAL_PT[0][0]) / du; best.bx = CAL_PT[0][0] - best.ax * (u[0] + u[3]) / 2;
    best.ay = (CAL_PT[3][1] - CAL_PT[0][1]) / dv; best.by = CAL_PT[0][1] - best.ay * (v[0] + v[1]) / 2;
  }
  bool ok = bestSpan > 0;
  for (int i = 0; i < 4 && ok; i++) {
    int x, y;
    mapTouch(best, calRaw[i][0], calRaw[i][1], x, y);
    ok = abs(x - CAL_PT[i][0]) < 40 && abs(y - CAL_PT[i][1]) < 40;
  }
  Serial.printf("CAL %s swap %d x %.4f %.1f y %.4f %.1f\n", ok ? "ok" : "failed", best.swap, best.ax, best.bx, best.ay, best.by);
  if (!ok) { calStep = 0; return; }                               // taps did not match the dots: again
  tcal = best;
  prefs.putBool("tsw", tcal.swap); prefs.putFloat("tax", tcal.ax); prefs.putFloat("tbx", tcal.bx);
  prefs.putFloat("tay", tcal.ay); prefs.putFloat("tby", tcal.by); prefs.putInt("trot", lcdRot);
  screen = SCR_CLOCK;
  beep(1300);
}

// colour bars drawn straight on the LCD, to check LCD_INVERT / LCD_BGR / LCD_ROTATION
void drawDiag() {
  lcd.fillRect(0, 0, 107, SH, (uint32_t)0xFF0000u);
  lcd.fillRect(107, 0, 106, SH, (uint32_t)0x00FF00u);
  lcd.fillRect(213, 0, 107, SH, (uint32_t)0x0000FFu);
  lcd.setFont(&lgfx::fonts::FreeSansBold12pt7b);
  lcd.setTextColor((uint32_t)0xFFFFFFu);
  lcd.setTextDatum(lgfx::textdatum_t::middle_center);
  lcd.drawString("RED", 53, 120); lcd.drawString("GREEN", 160, 120); lcd.drawString("BLUE", 266, 120);
  lcd.setTextDatum(lgfx::textdatum_t::top_left);
  lcd.drawString("top left", 6, 6);
  delay(6000);
}

// ---------------- Wi-Fi setup from a phone ----------------
// The clock opens its own Wi-Fi network with a small web page, where you pick
// your home Wi-Fi and type its password. Both are saved in flash.
WebServer web(80);
DNSServer dns;
bool portal = false;
uint32_t portalStartMs = 0, portalDoneMs = 0;
char apPass[9] = "";
String wifiSsid, wifiPass;

void wifiConnect() {
  if (!wifiSsid.length()) return;
  WiFi.mode(WIFI_STA);
  WiFi.begin(wifiSsid.c_str(), wifiPass.c_str());
  configTzTime(TZ_INFO, "pool.ntp.org", "time.google.com");
}

String htmlEscape(String t) {
  t.replace("&", "&amp;"); t.replace("<", "&lt;"); t.replace("\"", "&quot;");
  return t;
}

void handleSettingsPage();

void handleRoot() {
  if (!portal) { handleSettingsPage(); return; }
  String page = F("<!doctype html><meta name=viewport content='width=device-width,initial-scale=1'>"
                  "<title>Alarm clock Wi-Fi</title><style>body{font-family:sans-serif;max-width:22em;margin:2em auto;padding:0 1em}"
                  "input,button{font-size:1.1em;width:100%;padding:.6em;margin:.3em 0 1em;box-sizing:border-box}"
                  "button{background:#d92b2b;color:#fff;border:0;border-radius:2em}</style>"
                  "<h2>Alarm clock Wi-Fi</h2><form method=post action=/save>"
                  "<label>Wi-Fi name<input name=s list=n required></label><datalist id=n>");
  int n = WiFi.scanComplete();
  for (int i = 0; i < n; i++) page += "<option value=\"" + htmlEscape(WiFi.SSID(i)) + "\">";
  page += F("</datalist><label>Password<input name=p type=password></label><button>Save</button></form>");
  web.send(200, "text/html", page);
}

void handleSave() {
  wifiSsid = web.arg("s"); wifiPass = web.arg("p");
  prefs.putString("ssid", wifiSsid); prefs.putString("pass", wifiPass);
  web.send(200, "text/html", F("<!doctype html><meta name=viewport content='width=device-width,initial-scale=1'>"
                               "<p style='font-family:sans-serif;margin:2em'>Saved. The clock is now joining your Wi-Fi. You can close this page."));
  portalDoneMs = millis() + 1500;
}

// ---------------- Settings page on the home Wi-Fi ----------------
// Opened from the clock (alarm setup > WI-FI > SETTINGS PAGE). The clock shows
// its address and a PIN; the page asks for the PIN before it saves anything.
// Holds the weather place and the voice assistant's Azure details.
bool settingsOn = false;
uint32_t settingsStartMs = 0;
char settingsPin[7] = "";
String azEndpoint, azKey, azStt, azChat, azTts;
String schedUrl, schedToken;                       // the family schedule on the Raspberry Pi
String azName = "Clocky", azVoice = AZURE_VOICE;   // the assistant's name and its Azure Speech voice
String azVoiceAr = AZURE_VOICE_AR;                 // the voice for answers in Arabic
String listenerAges;                               // who listens, for the stories, e.g. "9 and 12" (settings page)
String wakeWords = "Good morning! Time to wake up!";   // what Clocky says when the alarm sound is its voice

String field(const char* labelText, const char* name, const String& value, const char* type = "text", const char* hint = "") {
  return String("<label>") + labelText + "<input name=" + name + " type=" + type + " value=\"" + htmlEscape(value) +
         "\" placeholder=\"" + hint + "\"></label>";
}

void handleSettingsPage() {
  if (!settingsOn) { web.send(403, "text/plain", "Open the settings page from the clock first."); return; }
  String page = F("<!doctype html><meta name=viewport content='width=device-width,initial-scale=1'>"
                  "<title>Alarm clock settings</title><style>body{font-family:sans-serif;max-width:26em;margin:2em auto;padding:0 1em}"
                  "input,button{font-size:1.05em;width:100%;padding:.55em;margin:.3em 0 1em;box-sizing:border-box}"
                  "button{background:#d92b2b;color:#fff;border:0;border-radius:2em}h3{margin-top:1.6em}p{color:#666}</style>"
                  "<h2>Alarm clock settings</h2><form method=post action=/settings>");
  page += field("PIN shown on the clock", "pin", "", "text", "6 digits");
  page += F("<h3>Voice assistant keys (Azure AI Foundry)</h3>");
  page += field("Endpoint", "ep", azEndpoint, "text", "https://my-resource.openai.azure.com");
  page += field("Key", "key", "", "password", azKey.length() ? "saved - leave empty to keep it" : "not set");
  page += field("Speech-to-text deployment", "stt", azStt);
  page += field("Chat deployment", "chat", azChat);
  page += field("Text-to-speech deployment (optional)", "tts", azTts);
  page += F("<h3>Family schedule (Raspberry Pi)</h3><p>Clocky only asks it when a child asks about school or sport.</p>");
  page += field("Address", "scu", schedUrl, "text", "http://pi.local:8080");
  page += field("Token", "sct", "", "password", schedToken.length() ? "saved - leave empty to keep it" : "not set");
  page += F("<h3>Music</h3>");
  page += field("Radio station (an MP3 stream address)", "rad", radioUrl, "text", RADIO_URL);
  page += F("<h3>Things that need a keyboard</h3><p>Theme, alarm sound and the volumes are set on the clock: tap it, then MORE.</p>");
  page += field("Assistant's name", "nm", azName);
  page += field("Voice (an Azure Speech voice name)", "vc", azVoice, "text", AZURE_VOICE);
  page += field("Voice for Arabic answers", "va2", azVoiceAr, "text", AZURE_VOICE_AR);
  page += field("Wake-up words (when the alarm sound is the voice)", "ww", wakeWords);
  page += field("Ages of the children who listen (for bedtime stories)", "ag", listenerAges, "text", "e.g. 9 and 12");
  page += field("Weather place: latitude", "lat", String(wxLat, 4));
  page += field("Weather place: longitude", "lon", String(wxLon, 4));
  page += F("<button>Save</button></form>");
  web.send(200, "text/html", page);
}

void handleSettingsSave() {
  if (!settingsOn || web.arg("pin") != settingsPin) {
    web.send(403, "text/html", F("<p style='font-family:sans-serif;margin:2em'>Wrong PIN. Go back and type the PIN shown on the clock."));
    return;
  }
  wxLat = web.arg("lat").toFloat(); wxLon = web.arg("lon").toFloat();
  if (web.hasArg("th")) { themeIdx = constrain(web.arg("th").toInt(), 0, THEME_COUNT - 1); prefs.putUChar("theme2", themeIdx); }
  if (web.hasArg("as")) { alarmSound = constrain(web.arg("as").toInt(), 0, TUNE_COUNT); prefs.putUChar("a_snd", alarmSound); }
  if (web.hasArg("ww")) { wakeWords = web.arg("ww"); wakeWords.trim(); prefs.putString("a_words", wakeWords); }
  if (web.hasArg("ag")) { listenerAges = web.arg("ag"); listenerAges.trim(); prefs.putString("ages", listenerAges); }
  if (web.hasArg("vv")) volVoice = constrain(web.arg("vv").toInt(), 0, 100) / 100.0f;
  if (web.hasArg("va")) volAlarm = constrain(web.arg("va").toInt(), 0, 100) / 100.0f;
  if (web.hasArg("nm")) { azName = web.arg("nm"); azName.trim(); if (!azName.length()) azName = "Clocky"; }
  if (web.hasArg("vc")) { azVoice = web.arg("vc"); azVoice.trim(); if (!azVoice.length()) azVoice = AZURE_VOICE; }
  if (web.hasArg("va2")) { azVoiceAr = web.arg("va2"); azVoiceAr.trim(); if (!azVoiceAr.length()) azVoiceAr = AZURE_VOICE_AR; }
  azEndpoint = web.arg("ep"); azStt = web.arg("stt"); azChat = web.arg("chat"); azTts = web.arg("tts");
  azEndpoint.trim(); azStt.trim(); azChat.trim(); azTts.trim();
  if (web.arg("key").length()) azKey = web.arg("key");               // empty = keep the saved key
  if (web.hasArg("rad")) { radioUrl = web.arg("rad"); radioUrl.trim(); if (!radioUrl.length()) radioUrl = RADIO_URL; prefs.putString("radio", radioUrl); }
  if (web.hasArg("scu")) { schedUrl = web.arg("scu"); schedUrl.trim(); prefs.putString("sc_url", schedUrl); }
  if (web.arg("sct").length()) { schedToken = web.arg("sct"); schedToken.trim(); prefs.putString("sc_tok", schedToken); }
  prefs.putFloat("lat", wxLat); prefs.putFloat("lon", wxLon);
  prefs.putFloat("vol_v", volVoice); prefs.putFloat("vol_a", volAlarm);
  prefs.putString("az_name", azName); prefs.putString("az_voice", azVoice); prefs.putString("az_voice_ar", azVoiceAr);
  prefs.putString("az_ep", azEndpoint); prefs.putString("az_key", azKey);
  prefs.putString("az_stt", azStt); prefs.putString("az_chat", azChat); prefs.putString("az_tts", azTts);
  wx.day = -1; wxTryMs = 0;                                           // fetch the weather again for the new place
  web.send(200, "text/html", F("<p style='font-family:sans-serif;margin:2em'>Saved. You can close this page."));
}

void webRoutes() {
  static bool done = false;
  if (done) return;
  web.on("/", handleRoot); web.on("/save", HTTP_POST, handleSave);
  web.on("/settings", HTTP_POST, handleSettingsSave);
  web.onNotFound(handleRoot);
  done = true;
}

void startSettings() {
  snprintf(settingsPin, sizeof(settingsPin), "%06lu", (unsigned long)(esp_random() % 1000000UL));
  webRoutes();
  web.begin();
  settingsOn = true; settingsStartMs = millis();
  Serial.printf("Settings page: http://%s  PIN %s\n", WiFi.localIP().toString().c_str(), settingsPin);
}

void stopSettings() {
  web.stop();
  settingsOn = false;
}

void startPortal() {
  snprintf(apPass, sizeof(apPass), "%08lu", (unsigned long)(esp_random() % 100000000UL));
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP("AlarmClock", apPass);
  WiFi.scanNetworks(true);                                // in the background, for the list on the page
  dns.start(53, "*", WiFi.softAPIP());                    // every address leads to the page
  webRoutes();
  web.begin();
  portal = true; portalStartMs = millis(); portalDoneMs = 0;
  Serial.printf("Wi-Fi setup: join AlarmClock, password %s, open 192.168.4.1\n", apPass);
}

void stopPortal() {
  web.stop(); dns.stop();
  WiFi.softAPdisconnect(true);
  portal = false;
}

void drawWifi() {
  const auto L = lgfx::textdatum_t::middle_left;
  for (int i = 0; i < SW * SH; i++) FB[i] = pack(CREAM);
  rrect(0, 0, SW, 30, 0, RED);
  label("WI-FI", 14, 16, WHITE, SMALL, L);
  if (settingsOn) {
    char b[40];
    label("On your Wi-Fi, open this address:", 160, 50, NAVY);
    snprintf(b, sizeof(b), "http://%s", WiFi.localIP().toString().c_str());
    label(b, 160, 82, RED, MEDIUM);
    snprintf(b, sizeof(b), "PIN  %s", settingsPin);
    label(b, 160, 118, NAVY, MEDIUM);
    label("Closes by itself after 10 minutes", 160, 154, DIM);
    pill(93, 198, 134, 34, NAVY, 0);
    label("CLOSE", 160, 215, WHITE);
  } else if (portal) {
    char b[32];
    label("1. On your phone, join the Wi-Fi", 14, 50, NAVY, SMALL, L);
    label("AlarmClock", 34, 75, RED, MEDIUM, L);
    snprintf(b, sizeof(b), "password  %s", apPass);
    label(b, 34, 100, NAVY, SMALL, L);
    label("2. Open  192.168.4.1", 14, 128, NAVY, SMALL, L);
    label("3. Pick your home Wi-Fi there", 14, 154, NAVY, SMALL, L);
    pill(93, 198, 134, 34, NAVY, 0);
    label("CANCEL", 160, 215, WHITE);
  } else {
    bool on = WiFi.status() == WL_CONNECTED;
    label(on ? "Connected to" : wifiSsid.length() ? "Not connected to" : "Wi-Fi is not set up", 160, 52, DIM);
    if (wifiSsid.length()) label(wifiSsid.c_str(), 160, 78, NAVY, MEDIUM);
    if (on) {
      pill(60, 112, 200, 34, RED, 0);
      label("SETTINGS PAGE", 160, 129, WHITE);
      label("Weather place and voice assistant", 160, 166, DIM);
    } else {
      label("Wi-Fi sets the time and date,", 160, 132, DIM);
      label("also after a power cut", 160, 150, DIM);
    }
    pill(16, 198, 134, 34, GREEN, 0);
    label("SET UP", 83, 215, WHITE);
    pill(170, 198, 134, 34, NAVY, 0);
    label("BACK", 237, 215, WHITE);
  }
}

// welcome screen while the clock joins Wi-Fi and fetches the time
uint32_t splashStartMs = 0;
bool splashHold = false;         // serial "scr splash": keep it up until a tap, to look at it

void drawSplash(uint32_t ms) {
  float sec = ms / 1000.0f;
  fb.fillScreen((uint32_t)0x000000u);
#ifdef HAS_CHARACTER
  if (hasChar()) drawChar(true, 160, 138, ms);
  else
#endif
  drawSun(160, 84 + sinf(sec * 3) * 3, 30, sec * 1.2f, SUN, SUNRAY, (ms % 2400) < 160 ? 1 : 0);

  bool joined = WiFi.status() == WL_CONNECTED;
  label(joined ? "Getting the time" : "Joining Wi-Fi", 160, 172, WHITE, MEDIUM);
  for (int i = 0; i < 3; i++)                                     // three dots that light up in turn
    disc(144 + i * 16, 200, 3.5f, (int)(ms / 350) % 3 == i ? WHITE : RGB{0x4A, 0x4F, 0x5C});
}

// ---------------- Voice assistant (Azure AI Foundry) ----------------
// Hold a finger on the clock and ask something; let go to send it. The
// recording goes to your Azure resource three times over: speech to text,
// a chat model for the answer, text to speech. The answer is shown, and
// spoken when the text-to-speech deployment works. Nothing is recorded
// unless a finger is held on the clock.
#define REC_MAX_S 8
#define AZURE_API_VERSION "2025-03-01-preview"
int16_t* recBuf = nullptr;       // the question, 16 kHz mono
int recLen = 0;
String askText, answerText;
uint32_t answerShownMs = 0;

// the assistant's settings are saved (it then still needs Wi-Fi to work)
bool azSetUp() {
  return azEndpoint.length() && azKey.length() && azStt.length() && azChat.length();
}

// Clocky can be used right now. Without this, holding the screen does nothing
bool azReady() {
  return (WiFi.status() == WL_CONNECTED || (powerSave && wifiSsid.length())) && azEndpoint.length() && azKey.length() && azStt.length() && azChat.length();
}

String jsonEscape(const String& in) {
  String out;
  for (size_t i = 0; i < in.length(); i++) {
    char c = in[i];
    if (c == '"' || c == '\\') { out += '\\'; out += c; }
    else if (c == '\n') out += "\\n";
    else if ((uint8_t)c < 0x20) out += ' ';
    else out += c;
  }
  return out;
}

// the text value of the first "key" in a JSON reply, with its escapes undone
String jsonString(const String& body, const char* key) {
  int i = body.indexOf(String("\"") + key + "\"");
  if (i < 0) return "";
  i = body.indexOf(':', i);
  if (i < 0) return "";
  i++;
  while (i < (int)body.length() && body[i] == ' ') i++;
  if (i >= (int)body.length() || body[i] != '"') return "";
  String out;
  for (i++; i < (int)body.length() && body[i] != '"'; i++) {
    char c = body[i];
    if (c != '\\') { out += c; continue; }
    c = body[++i];
    if (c == 'n') out += '\n';
    else if (c == 't') out += ' ';
    else if (c == 'u') {                                            // \uXXXX -> UTF-8
      uint32_t u = strtoul(body.substring(i + 1, i + 5).c_str(), nullptr, 16);
      i += 4;
      if (u < 0x80) out += (char)u;
      else if (u < 0x800) { out += (char)(0xC0 | (u >> 6)); out += (char)(0x80 | (u & 0x3F)); }
      else { out += (char)(0xE0 | (u >> 12)); out += (char)(0x80 | ((u >> 6) & 0x3F)); out += (char)(0x80 | (u & 0x3F)); }
    } else out += c;
  }
  return out;
}

// collects a reply's bytes in memory
class BufStream : public Stream {
public:
  uint8_t* buf; size_t cap, len = 0;
  BufStream(size_t n) : cap(n) { buf = (uint8_t*)allocBig(n); }
  ~BufStream() { free(buf); }
  size_t write(uint8_t b) override { return write(&b, 1); }
  size_t write(const uint8_t* d, size_t n) override {
    if (!buf) return 0;
    n = min(n, cap - len); memcpy(buf + len, d, n); len += n;
    return n;
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  void flush() override {}
};

// POST to the Azure resource; the reply goes into `out` (binary) or `text`
int azPost(const char* what, const String& path, const char* type, uint8_t* body, size_t len, String* text, BufStream* out) {
  NetUse use;
  NetworkClientSecure client;
  client.useBuiltinCACertBundle();                                  // checks the server's certificate
  HTTPClient http;
  http.setTimeout(30000);
  // HTTP/1.0: the reply comes without chunks. HTTPClient reads a chunked reply's chunk sizes with a loop that
  // never yields; while Azure is still making the speech it spins on core 0 and the task watchdog restarts the clock
  http.useHTTP10(true);
  if (!http.begin(client, azEndpoint + path)) return -1;
  http.addHeader("api-key", azKey);
  http.addHeader("Content-Type", type);
  int code = http.POST(body, len);
  if (code == 200 && out) http.writeToStream(out);
  else {
    String t = http.getString();
    if (code != 200) Serial.printf("Azure %s: HTTP %d %s\n", what, code, t.substring(0, 300).c_str());
    if (text) *text = t;
  }
  http.end();
  return code;
}

// speech to text
String azTranscribe() {
  static const char B[] = "----clock7d1a";
  String head = String("--") + B + "\r\nContent-Disposition: form-data; name=\"model\"\r\n\r\n" + azStt + "\r\n--" + B +
                "\r\nContent-Disposition: form-data; name=\"file\"; filename=\"q.wav\"\r\nContent-Type: audio/wav\r\n\r\n";
  String tail = String("\r\n--") + B + "--\r\n";
  uint32_t pcm = recLen * 2;
  size_t len = head.length() + 44 + pcm + tail.length();
  uint8_t* body = (uint8_t*)allocBig(len);
  if (!body) return "";
  uint8_t* q = body;
  memcpy(q, head.c_str(), head.length()); q += head.length();
  uint32_t w[11] = {0x46464952, 36 + pcm, 0x45564157, 0x20746D66, 16, 0x00010001, SR, SR * 2, 0x00100002, 0x61746164, pcm};
  memcpy(q, w, 44); q += 44;                                        // WAV header: 16-bit mono
  memcpy(q, recBuf, pcm); q += pcm;
  memcpy(q, tail.c_str(), tail.length());
  // the address with the deployment's name in it first; some resources only take the newer /v1 address
  String reply, type = String("multipart/form-data; boundary=") + B;
  int code = azPost("speech-to-text", "/openai/deployments/" + azStt + "/audio/transcriptions?api-version=" AZURE_API_VERSION,
                    type.c_str(), body, len, &reply, nullptr);
  if (code == 404) code = azPost("speech-to-text", "/openai/v1/audio/transcriptions", type.c_str(), body, len, &reply, nullptr);
  free(body);
  return code == 200 ? jsonString(reply, "text") : "";
}

// Clocky remembers the last few turns, so it can keep a game or a chat going.
// After five quiet minutes it starts fresh.
#define MEM_TURNS 6
String memAsk[MEM_TURNS], memAnswer[MEM_TURNS];
int memCount = 0;
uint32_t memMs = 0;

// the answer to a question
// ---------------- Family schedule (a Raspberry Pi on the home network) ----------------
// Clocky only asks the Pi when a child asks about school or sport: the chat model
// gets a get_schedule tool and calls it when it needs it. Nothing is fetched otherwise.
bool schedReady() { return schedUrl.length() && schedToken.length(); }

String urlPart(const String& in) {                                   // for a query string
  String out;
  for (size_t i = 0; i < in.length(); i++) {
    char c = in[i];
    if (isalnum((uint8_t)c) || c == '-' || c == '_' || c == '.') out += c;
    else { char h[4]; snprintf(h, sizeof(h), "%%%02X", (uint8_t)c); out += h; }
  }
  return out;
}

// GET a path from the Pi; returns the HTTP code, the reply text in `text`
int schedGet(const String& path, String& text) {
  NetUse use;
  NetworkClient client;
  HTTPClient http;
  http.setConnectTimeout(3000); http.setTimeout(4000);
  String base = schedUrl; while (base.endsWith("/")) base.remove(base.length() - 1);
  Serial.printf("schedule: GET %s\n", path.c_str());
  if (!http.begin(client, base + path)) return -1;
  http.addHeader("X-Clocky-Token", schedToken);
  int code = http.GET();
  text = code > 0 ? http.getString() : "";
  http.end();
  if (code != 200) Serial.printf("schedule: HTTP %d %s\n", code, text.substring(0, 120).c_str());
  return code;
}

// how many letters must change to turn one name into the other (case ignored)
int nameDistance(String a, String b) {
  a.toLowerCase(); b.toLowerCase();
  int n = b.length(), row[32];
  if (n > 30 || a.length() > 30) return 99;
  for (int j = 0; j <= n; j++) row[j] = j;
  for (size_t i = 1; i <= a.length(); i++) {
    int diag = row[0]; row[0] = i;
    for (int j = 1; j <= n; j++) {
      int up = row[j];
      row[j] = min(min(row[j] + 1, row[j - 1] + 1), diag + (a[i - 1] == b[j - 1] ? 0 : 1));
      diag = up;
    }
  }
  return row[n];
}

// what the tools tell the chat model. `path` has no child yet; speech-to-text often spells
// a name differently (Sarah for Sara), so an unknown name is retried with the closest one
String schedAnswer(const String& path, const String& child, const char* badRequest) {
  String text;
  int code = schedGet(child.length() ? path + "&child=" + urlPart(child) : path, text);
  if (code == 404) {
    String kids;
    if (schedGet("/clocky/kids", kids) != 200) return "There is no child called " + child + ".";
    kids.trim();
    String best; int bestD = 99;
    for (int i = 0; i <= (int)kids.length();) {
      int e = kids.indexOf(',', i); if (e < 0) e = kids.length();
      String k = kids.substring(i, e); k.trim();
      int d = nameDistance(child, k);
      if (k.length() && d < bestD) { bestD = d; best = k; }
      i = e + 1;
    }
    if (bestD > 2 || bestD * 2 > (int)child.length())
      return "There is no child called " + child + ". The children are: " + kids + ". Ask who is asking.";
    Serial.printf("schedule: %s -> %s\n", child.c_str(), best.c_str());
    code = schedGet(path + "&child=" + urlPart(best), text);
  }
  if (code == 200) return text;
  if (code == 400) return badRequest;
  return "The schedule could not be checked right now.";
}

// get_schedule: one day's school hours, lessons, exams, homework due and sport
String fetchSchedule(const String& day, const String& child) {
  return schedAnswer("/clocky/schedule?day=" + urlPart(day.length() ? day : "today"), child,
                     "That day was not understood. Use today, tomorrow, a weekday name or a date like 2026-12-24.");
}

// get_upcoming: exams and unfinished homework in the next `days` days
String fetchUpcoming(int days, const String& child) {
  return schedAnswer("/clocky/upcoming?days=" + String(constrain(days > 0 ? days : 7, 1, 14)), child,
                     "Use a number of days from 1 to 14.");
}

// who the stories are for: the ages from the settings page, or older children in general
String storyAudience() { return listenerAges.length() ? "children aged " + listenerAges : String("children aged about 10 to 14"); }

String azChatAnswer(const String& question) {
  if (memCount && millis() - memMs > 300000) memCount = 0;
  time_t now = time(nullptr); tm t; localtime_r(&now, &t);
  char when[40]; strftime(when, sizeof(when), "%A %d %B, %H:%M", &t);
  String sys = "You are " + azName + ", a cheerful 8-year-old kid who lives inside this bedside alarm clock and is the friend of "
               "the child who owns it. Talk the way a kind, playful 8-year-old talks: simple words, short sentences. If asked, "
               "your name is " + azName + " and you are 8 years old. Answer in the language of the question, in one or two short "
               "sentences (a story can be longer, see below). If the question is in Arabic, answer in Egyptian Arabic, the everyday dialect people speak in Egypt. You love playing "
               "talking games when asked: riddles, guess the animal, a quiz, counting or word games. Explain the game in one sentence, "
               "then play it one step at a time: ask one thing, wait for the answer, say if it was right, keep score if the game has "
               "one, and follow the earlier messages to know where the game is. When the child says goodbye or good night, or wants to "
               "stop talking or playing, say a short goodbye and put [BYE] at the very end of your reply. "
               "When asked for a bedtime story, tell one made-up story of about 200 to 300 words written for " + storyAudience() + ": "
               "a real plot with characters their age, adventure, mystery, friendship or humour, nothing babyish, that slows down "
               "and ends calm and peaceful, in the language they asked in, and put [STORY] at the very end. "
               "You can play sounds on the clock: relaxing music from the radio, lullaby melodies, rain, ocean waves or soft noise. "
               "When the child asks for music or sounds, for example to relax or to fall asleep, answer with one short friendly sentence "
               "and put [PLAY x N] at the very end, where x is radio, lullaby, rain, ocean or noise (radio when they just say music), or a kind of radio such as jazz, classical, kids, "
               "lullaby, quran, arabic, chill or folk, or card for the music files on the clock's memory card (card shuffle to mix them), "
               "or the singer or band they asked for, written in English letters even when you answer in Arabic, like [PLAY amr diab 30] "
               "(the clock looks for a radio station that plays them, so say you will find one rather than promise their songs), and N "
               "is the minutes they asked for, 30 if they did not say, at most 120. For the next or previous song or station, put [PLAY next] or [PLAY prev] "
               "(no minutes). To stop the music, put [STOP MUSIC] at the end. "
               "You can set timers and reminders on the clock. For a timer, or to be reminded in some minutes, put [TIMER N what] at "
               "the very end, where N is the minutes (a decimal like 0.5 for 30 seconds) and what is a few words about it, or nothing. "
               "To be reminded at a time of day, put [REMIND HH:MM what] with a 24-hour time. To cancel them all, put [CANCEL TIMERS]. "
               "Say in one short sentence what you set. "
               "Keep everything suitable for " + storyAudience() + ". No lists, no emojis, no markdown. It is ";
  sys += when; sys += ".";
  if (wx.ok && wx.day == t.tm_yday) {
    sys += " Today's weather: "; sys += String(wx.tmin, 0); sys += " to "; sys += String(wx.tmax, 0);
    sys += " C, "; sys += wxHint(); sys += ".";
  }
  sys += " Timers and reminders set now: "; sys += remList(); sys += ".";
  if (homeReady()) sys += " The family's own songs are on the home music server, and the clock can play songs from YouTube through it: "
                          "[PLAY home] plays the family's songs, and a singer or song name, like [PLAY tyla 30], is looked for "
                          "in the family's songs first, then on YouTube, then on the radio, so you may promise their songs.";
  sys += " The listeners are " + storyAudience() + ". Never play songs or singers known for explicit lyrics, sex, drugs, violence "
         "or other adult themes: then leave out [PLAY], say kindly that it is not for kids, and offer something else.";
  bool tool = schedReady();
  if (tool) sys += " You can look up the children's school day, lessons, exams, homework and sport with get_schedule (one day) "
                   "and get_upcoming (exams and homework in the coming days). Use them only when a child asks about school, "
                   "lessons, exams, tests, homework, sport, activities or plans; you do not know their names or schedule otherwise. "
                   "Tell them only the part they asked about, in your own short words, and cheer them on for exams.";
  static const char TOOLS[] = ",\"tools\":[{\"type\":\"function\",\"function\":{\"name\":\"get_schedule\",\"description\":"
    "\"One day for the children: school hours, lessons, exams that day, homework due that day, and sport.\",\"parameters\":{\"type\":\"object\",\"properties\":{"
    "\"day\":{\"type\":\"string\",\"description\":\"today, tomorrow, an English weekday name (monday..sunday) or a date YYYY-MM-DD\"},"
    "\"child\":{\"type\":\"string\",\"description\":\"the child's first name if you know who is asking; leave it out for every child\"}},"
    "\"required\":[\"day\"]}}},"
    "{\"type\":\"function\",\"function\":{\"name\":\"get_upcoming\",\"description\":"
    "\"Exams and unfinished homework in the next days, including late homework. For questions like any exams this week or what homework is left.\","
    "\"parameters\":{\"type\":\"object\",\"properties\":{"
    "\"days\":{\"type\":\"integer\",\"description\":\"how many days ahead, 1 to 14, today counts as day 1; 7 if not said\"},"
    "\"child\":{\"type\":\"string\",\"description\":\"the child's first name if you know who is asking; leave it out for every child\"}}}}}]";
  for (int withEffort = 1; withEffort >= 0; withEffort--) {         // older models refuse reasoning_effort: then without it
    String msgs = "\"messages\":[{\"role\":\"system\",\"content\":\"" + jsonEscape(sys) + "\"}";
    for (int i = 0; i < memCount; i++)                                // what was said before, oldest first
      msgs += ",{\"role\":\"user\",\"content\":\"" + jsonEscape(memAsk[i]) + "\"},{\"role\":\"assistant\",\"content\":\"" +
              jsonEscape(memAnswer[i]) + "\"}";
    msgs += ",{\"role\":\"user\",\"content\":\"" + jsonEscape(question) + "\"}";
    String reply;
    int code = 0;
    for (int round = 0; round < 3; round++) {
      String body = "{\"model\":\"" + jsonEscape(azChat) + "\"," + msgs + "],\"max_completion_tokens\":1500";   // room for a story
      if (tool) body += TOOLS;
      body += withEffort ? ",\"reasoning_effort\":\"low\"}" : "}";
      code = azPost("chat", "/openai/v1/chat/completions", "application/json", (uint8_t*)body.c_str(), body.length(), &reply, nullptr);
      // run the tools the model asked for, then ask again
      int tc = reply.indexOf("\"tool_calls\"");
      if (code == 200 && tool && tc >= 0 && reply.indexOf("\"arguments\"", tc) >= 0) {
        // the arguments and the id of each call, in order; every call gets its answer
        String calls, results;
        for (int a = reply.indexOf("\"arguments\"", tc), d = tc, n = 0; a >= 0 && n < 4; a = reply.indexOf("\"arguments\"", a + 1), n++) {
          String args = jsonString(reply.substring(a), "arguments");
          d = reply.indexOf("\"id\"", d + 1);
          String id = d >= 0 ? jsonString(reply.substring(d), "id") : String("call") + n;
          String day = jsonString(args, "day"), child = jsonString(args, "child");
          bool upcoming = args.indexOf("\"day\"") < 0;                // get_schedule always has a day, get_upcoming never
          int days = 7, k = args.indexOf("\"days\"");
          if (k >= 0) { k = args.indexOf(':', k); while (k >= 0 && k < (int)args.length() && !isdigit((uint8_t)args[k])) k++; days = atoi(args.c_str() + k); }
          String got = upcoming ? fetchUpcoming(days, child) : fetchSchedule(day, child);
          Serial.printf("schedule: %s %s %s -> %s\n", upcoming ? "upcoming" : "day", upcoming ? String(days).c_str() : day.c_str(),
                        child.c_str(), got.c_str());
          calls += String(n ? "," : "") + "{\"id\":\"" + jsonEscape(id) + "\",\"type\":\"function\",\"function\":{\"name\":\"" +
                   (upcoming ? "get_upcoming" : "get_schedule") + "\",\"arguments\":\"" + jsonEscape(args) + "\"}}";
          results += ",{\"role\":\"tool\",\"tool_call_id\":\"" + jsonEscape(id) + "\",\"content\":\"" + jsonEscape(got) + "\"}";
        }
        msgs += ",{\"role\":\"assistant\",\"content\":null,\"tool_calls\":[" + calls + "]}" + results;
        continue;
      }
      break;
    }
    if (code == 200) {
      String answer = jsonString(reply, "content");
      if (answer.length()) {                                          // remember this turn; the oldest one drops out
        if (memCount == MEM_TURNS) {
          for (int i = 1; i < MEM_TURNS; i++) { memAsk[i - 1] = memAsk[i]; memAnswer[i - 1] = memAnswer[i]; }
          memCount--;
        }
        memAsk[memCount] = question; memAnswer[memCount] = answer; memCount++;
        memMs = millis();
      }
      return answer;
    }
    if (code != 400) break;
  }
  return "";
}

// true when the text has Arabic letters (UTF-8 bytes D8..DB start one)
bool isArabic(const String& t) {
  for (size_t i = 0; i < t.length(); i++) { uint8_t c = t[i]; if (c >= 0xD8 && c <= 0xDB) return true; }
  return false;
}

// plain letters for the screen's font: accents dropped, other scripts skipped
String toAscii(const String& in) {
  static const char* const FROM[] = {"\xC3\xA5", "\xC3\xA4", "\xC3\xB6", "\xC3\x85", "\xC3\x84", "\xC3\x96", "\xC3\xA9", "\xC3\xA8",
                                     "\xC3\xBC", "\xC3\x9C", "\xC3\xA1", "\xC3\xA0", "\xC3\xB1", "\xC3\xA7", "\xE2\x80\x99", "\xE2\x80\x93", "\xE2\x80\x94"};
  static const char TO[] = "aaoAAOeeuUaanc'--";
  String out;
  for (size_t i = 0; i < in.length();) {
    uint8_t c = in[i];
    if (c < 0x80) { out += (c == '\n') ? ' ' : (char)c; i++; continue; }
    int n = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : 2;
    for (unsigned k = 0; k < sizeof(TO) - 1; k++)
      if (in.substring(i, i + n) == FROM[k]) { out += TO[k]; break; }
    i += n;
  }
  return out;
}

// text broken into lines that fit the screen, top-left at (x, y)
void drawWrapped(const String& text, int x, int y, int maxW, int maxLines, RGB col, Size size) {
  String t = toAscii(text), line;
  int lines = 0, lineH = size == SMALL ? 20 : 26;
  fb.setFont(size == SMALL ? &lgfx::fonts::FreeSansBold9pt7b : &lgfx::fonts::FreeSansBold12pt7b);
  for (int i = 0; i <= (int)t.length() && lines < maxLines;) {
    int sp = t.indexOf(' ', i);
    if (sp < 0) sp = t.length();
    String word = t.substring(i, sp), tryLine = line.length() ? line + " " + word : word;
    if (fb.textWidth(tryLine.c_str()) > maxW && line.length()) {
      label(line.c_str(), x, y + lines * lineH, col, size, lgfx::textdatum_t::middle_left);
      lines++; line = word;
    } else line = tryLine;
    i = sp + 1;
  }
  if (line.length() && lines < maxLines) label(line.c_str(), x, y + lines * lineH, col, size, lgfx::textdatum_t::middle_left);
}

// Robot face shown while the assistant listens, thinks and talks: two rounded
// eyes and a mouth on black. level is 0..1: how loud the voice is right now.
enum { FACE_LISTEN, FACE_THINK, FACE_TALK };

void drawFace(int mode, float level, uint32_t ms) {
  if (xTaskGetCurrentTaskHandle() == clkLoopTask) wdtFeed();      // listening, thinking and talking draw this: loop() is alive
  const Theme& th = THEMES[themeIdx];
  const RGB glow = th.face;
  fb.fillScreen(c888(th.bg));
  bool blink = (ms % 3400) < 130;
  float ew = 72, eh = 84, ex = 0, ey = 0, mw = 56, mh = 8;
  if (mode == FACE_LISTEN) { ew = 76; eh = 88 + level * 10; mw = 22; mh = 12; }                    // wide eyes, small round mouth
  else if (mode == FACE_THINK) { eh = 52; ex = sinf(ms / 450.0f) * 20; ey = -14; mw = 30; mh = 6; blink = false; }   // eyes wander
  else { eh = 80 - level * 8; mw = 70; mh = 8 + level * 44; }                                       // mouth follows the voice
  if (blink) eh = 8;
  for (int side = -1; side <= 1; side += 2)
    rrect(160 + side * 62 - ew / 2 + ex, 92 + ey - eh / 2, ew, eh, min(24.0f, eh / 2), glow);
  rrect(160 - mw / 2 + ex * 0.4f, 186 - mh / 2, mw, mh, min(14.0f, mh / 2), glow);
  if (mode == FACE_LISTEN) label(listenHint, 160, 228, mix(th.bg, th.ink, 0.45f));
  fb.pushSprite(0, 0);
}

void drawAnswer() {
  fb.fillScreen((uint32_t)0x000000u);
  drawWrapped(askText, 12, 16, 296, 2, RGB{0x9A, 0xA0, 0xAC}, SMALL);
  rrect(12, 50, 296, 2, 1, RGB{0x4A, 0x4F, 0x5C});
  drawWrapped(answerText, 12, 72, 296, 8, WHITE, SMALL);
}

// Fetches the spoken answer into `speech`. With a text-to-speech deployment it
// uses that; otherwise, or when that fails, the Azure Speech voices that come
// with the same resource.
BufStream* speech = nullptr;
int speechRate = 16000;

SemaphoreHandle_t speechMux = nullptr;                              // one fetch at a time: they all fill `speech`
bool azFetchSpeechLocked(const String& text, bool story);
bool azFetchSpeech(const String& text, bool story = false) {
  if (!speechMux) return azFetchSpeechLocked(text, story);
  xSemaphoreTake(speechMux, portMAX_DELAY);
  bool ok = azFetchSpeechLocked(text, story);
  xSemaphoreGive(speechMux);
  return ok;
}

bool azFetchSpeechLocked(const String& text, bool story) {
  NetUse use;
  if (!audioOk) return false;
  delete speech;
  speech = new BufStream(constrain((int)text.length() * 3500, 24000 * 2 * 30, 24000 * 2 * 110));   // 30 s, more for a story
  if (azTts.length()) {
    String body = "{\"model\":\"" + jsonEscape(azTts) + "\",\"input\":\"" + jsonEscape(text) + "\",\"voice\":\"alloy\",\"response_format\":\"pcm\"}";
    int code = azPost("text-to-speech", "/openai/deployments/" + azTts + "/audio/speech?api-version=" AZURE_API_VERSION,
                      "application/json", (uint8_t*)body.c_str(), body.length(), nullptr, speech);
    if (code == 404) code = azPost("text-to-speech", "/openai/v1/audio/speech", "application/json", (uint8_t*)body.c_str(), body.length(), nullptr, speech);
    if (code == 200 && speech->len >= 4800) { speechRate = 24000; return true; }
    speech->len = 0;
  }

  // Azure Speech: same resource name and key, different address
  String host = azEndpoint;
  int dot = host.indexOf('.');
  if (dot < 0) return false;
  host = host.substring(0, dot) + ".cognitiveservices.azure.com";
  String safe = text;
  safe.replace("&", "&amp;"); safe.replace("<", "&lt;"); safe.replace(">", "&gt;");
  // Arabic answers get the Arabic voice, raised in pitch to sound younger (Azure has no Egyptian child voice)
  bool arabic = isArabic(text);
  const String& voice = arabic ? azVoiceAr : azVoice;
  String ssml = "<speak version='1.0' xml:lang='" + voice.substring(0, 5) + "'><voice name='" + voice + "'>" +
                (arabic ? "<prosody pitch='+18%' rate='" + String(story ? "-8%" : "+4%") + "'>" + safe + "</prosody>"
                        : story ? "<prosody rate='-12%'>" + safe + "</prosody>" : safe) + "</voice></speak>";   // stories slowly
  NetworkClientSecure client;
  client.useBuiltinCACertBundle();
  HTTPClient http;
  http.setTimeout(30000);
  if (!http.begin(client, host + "/tts/cognitiveservices/v1")) return false;
  http.addHeader("Ocp-Apim-Subscription-Key", azKey);
  http.addHeader("Content-Type", "application/ssml+xml");
  http.addHeader("X-Microsoft-OutputFormat", "raw-16khz-16bit-mono-pcm");
  http.setUserAgent("alarm-clock");
  http.useHTTP10(true);                                             // no chunks: see azPost
  int code = http.POST((uint8_t*)ssml.c_str(), ssml.length());
  if (code == 200) http.writeToStream(speech);
  else Serial.printf("Azure Speech: HTTP %d %s\n", code, http.getString().substring(0, 300).c_str());
  http.end();
  speechRate = 16000;
  return code == 200 && speech->len >= 3200;
}

// Plays the fetched speech while the face talks. A touch stops it.
// Returns 0 = played to the end, 1 = stopped by a tap, 2 = stopped and the finger stays down (a new question)
int speakWithFace(float volume, bool face) {
  const int16_t* src = (const int16_t*)speech->buf;
  int n = speech->len / 2;
  float step = (float)speechRate / SR;
  int total = (int)(n / step), peak = 1, result = 0;
  for (int i = 0; i < n; i++) peak = max(peak, abs(src[i]));
  float gain = min(4.0f, 31000.0f / peak) * volume, level = 0;      // quiet speech is raised to full level
  Serial.printf("Speaking %u bytes\n", (unsigned)speech->len);
  digitalWrite(PIN_AMP_EN, LOW);
  for (int done = 0, block = 0; done < total; block++) {
    wdtFeed();                                                      // playing can take a minute: still alive
    int m = min(256, total - done), loud = 0;
    for (int i = 0; i < m; i++) {
      float pos = (done + i) * step;
      int k = (int)pos;
      float f = pos - k;
      int16_t v = (int16_t)constrain((src[k] * (1 - f) + src[min(k + 1, n - 1)] * f) * gain, -32767.0f, 32767.0f);
      abuf[i * 2] = v; abuf[i * 2 + 1] = v;
      loud = max(loud, abs(src[k]));
    }
    i2s.write((uint8_t*)abuf, m * 4);
    done += m;
    level = max(level * 0.6f, min(1.0f, (float)loud / peak));
    if (block % 5 == 4) {                                           // about every 80 ms: move the mouth, look for a touch
      if (face) drawFace(FACE_TALK, level, millis());
      int x, y;
      if (readTouch(x, y) || digitalRead(PIN_BTN) == LOW) { result = 1; break; }   // a touch or the button stops it
    }
  }
  silence(60);
  digitalWrite(PIN_AMP_EN, HIGH);
  if (result == 1 && face) {                                        // still held after half a second: they want to ask again
    uint32_t t0 = millis();
    int x, y;
    while (millis() - t0 < 500) { if (!readTouch(x, y) && digitalRead(PIN_BTN) != LOW) return 1; delay(30); }
    return 2;
  }
  return 0;
}

// shared ending of a recording: too short is no question; a quiet voice is made loud enough
bool finishRecording() {
  if (recLen < SR / 2) return false;                                // under half a second: not a question
  long mean = 0; int peak = 1;
  for (int i = 0; i < recLen; i++) mean += recBuf[i];
  mean /= recLen;
  for (int i = 0; i < recLen; i++) peak = max(peak, abs(recBuf[i] - (int)mean));
  float gain = min(24.0f, 20000.0f / peak);                         // make a quiet voice loud enough
  for (int i = 0; i < recLen; i++) recBuf[i] = (int16_t)constrain((recBuf[i] - mean) * gain, -32000.0f, 32000.0f);
  return true;
}

// records while a finger is on the screen, or for `fixedMs` when that is set
bool recordQuestion(uint32_t fixedMs) {
  static int16_t chunk[1600 * 2];                                   // 100 ms, stereo
  if (!recBuf) recBuf = (int16_t*)allocBig(SR * REC_MAX_S * 2);
  if (!recBuf) return false;
  recLen = 0;
  drawFace(FACE_LISTEN, 0, millis());
  i2s.readBytes((char*)chunk, sizeof(chunk));                       // drop what was waiting
  uint32_t start = millis();
  int quiet = 0;
  while (recLen < SR * REC_MAX_S) {
    size_t got = i2s.readBytes((char*)chunk, sizeof(chunk)) / 4;
    int peak = 0;
    for (size_t i = 0; i < got && recLen < SR * REC_MAX_S; i++) { recBuf[recLen++] = chunk[i * 2]; peak = max(peak, abs(chunk[i * 2])); }
    drawFace(FACE_LISTEN, min(1.0f, peak / 4000.0f), millis());     // the eyes react to the voice
    if (fixedMs) { if (millis() - start >= fixedMs) break; continue; }
    int x, y;
    quiet = (readTouch(x, y) || digitalRead(PIN_BTN) == LOW) ? 0 : quiet + 1;   // screen or button still held
    if (quiet >= 2) break;                                          // finger lifted
  }
  return finishRecording();
}

// Listens without a finger on the screen, right after Clocky has spoken: waits up
// to 7 s for a voice, then records until it has been quiet for a good second.
// "A voice" is anything clearly louder than the room. How loud the room is, is
// remembered from one time to the next, so talking straight away still counts.
// Returns 1 = got a question, 0 = nobody spoke, -1 = a touch cancelled it
float roomNoise = 8;

int recordHandsFree() {
  static int16_t chunk[1600 * 2];                                   // 100 ms, stereo
  if (!recBuf) recBuf = (int16_t*)allocBig(SR * REC_MAX_S * 2);
  if (!recBuf) return 0;
  recLen = 0;
  listenHint = "I am listening";
  drawFace(FACE_LISTEN, 0, millis());
  delay(250);                                                       // let the speaker's last sound die away
  i2s.readBytes((char*)chunk, sizeof(chunk));                       // drop what was waiting
  float quietest = 1e9f, loudest = 0, limit = 0;
  int started = -1, quiet = 0, voiced = 0, result = 0;
  uint32_t t0 = millis();
  for (int n = 0; recLen < SR * REC_MAX_S; n++) {
    size_t got = i2s.readBytes((char*)chunk, sizeof(chunk)) / 4;
    long mean = 0; double sum = 0;
    for (size_t i = 0; i < got; i++) mean += chunk[i * 2];
    mean = got ? mean / (long)got : 0;
    for (size_t i = 0; i < got && recLen < SR * REC_MAX_S; i++) {
      int v = chunk[i * 2] - (int)mean;
      sum += (double)v * v;
      recBuf[recLen++] = chunk[i * 2];
    }
    float loudness = got ? sqrtf(sum / got) : 0;
    drawFace(FACE_LISTEN, min(1.0f, loudness / 400), millis());
    int x, y;
    if (readTouch(x, y) || digitalRead(PIN_BTN) == LOW) { result = -1; break; }
    if (n == 0) continue;                                           // the amplifier switching off can click
    quietest = min(quietest, loudness); loudest = max(loudest, loudness);
    limit = max(18.0f, min(quietest, roomNoise * 2) * 2.5f + 4);
    bool voice = loudness > limit;
    if (started < 0) {
      if (voice) { started = max(0, recLen - (int)got - SR * 3 / 10); voiced = 1; quiet = 0; }   // keep a little from before
      else if (millis() - t0 > 7000) break;
    } else {
      if (voice) { voiced++; quiet = 0; } else quiet++;
      if (quiet >= 12) {
        if (voiced >= 3) { result = 1; break; }
        started = -1;                                               // a click or a bump, not a voice: keep waiting
      }
    }
  }
  if (started >= 0 && voiced >= 3 && result == 0) result = 1;       // still talking when the 8 seconds ran out
  if (quietest < roomNoise * 3) roomNoise = constrain(0.7f * roomNoise + 0.3f * quietest, 3.0f, 60.0f);
  Serial.printf("Listen: room %.0f, limit %.0f, loudest %.0f, voice for %d00 ms -> %s\n", roomNoise, limit, loudest, voiced,
                result == 1 ? "question" : result < 0 ? "cancelled" : "nobody spoke");
  if (result != 1) return result;
  recLen -= max(0, quiet - 3) * 1600;                               // drop the silence at the end
  recLen -= started;
  memmove(recBuf, recBuf + started, recLen * 2);
  return finishRecording() ? 1 : 0;
}

// The three requests run in their own task, so the face can keep moving meanwhile.
volatile bool azBusy = false;
bool azTyped = false, azSpoken = false, azQuietFail = false;
bool azBye = false;              // Clocky's last reply was a goodbye: the conversation is over
bool azStory = false;            // ... was a bedtime story: told slowly, and no listening afterwards
bool azCommand = false;          // ... set a timer or reminder, or started or stopped music: no listening afterwards

void azWorker(void*) {
  azSpoken = false; azBye = false; azStory = false; azCommand = false;
  if (!azTyped) { askText = azTranscribe(); Serial.printf("Heard: %s\n", askText.c_str()); }
  if (!askText.length() && azQuietFail) answerText = "";            // heard nothing useful after an answer: just stop
  else {
    if (!askText.length()) answerText = "I did not catch that. Hold the screen and try again.";
    else {
      answerText = azChatAnswer(askText);
      if (!answerText.length()) answerText = "I could not get an answer just now.";
      int bye = answerText.indexOf("[BYE]");                        // the model marks a goodbye this way
      azBye = bye >= 0;
      if (azBye) { answerText.remove(bye, 5); answerText.trim(); }
      int story = answerText.indexOf("[STORY]");                    // ... and a bedtime story
      azStory = story >= 0;
      if (azStory) answerText.remove(story, 7);
      size_t before = answerText.length();
      musicFromReply(answerText);                                   // [PLAY rain 20] or [STOP MUSIC]
      remFromReply(answerText);                                     // [TIMER 10 pizza], [REMIND 19:30 ...]
      azCommand = answerText.length() != before;                    // something was taken out: it was an order
    }
    Serial.printf("Answer: %s%s\n", answerText.c_str(), azBye ? " (goodbye)" : "");
    azSpoken = azFetchSpeech(answerText, azStory);
  }
  azBusy = false;
  vTaskDelete(nullptr);
}

// The whole exchange. `typed` skips the recording (serial "ask"), fixedMs records without a finger
// (serial "hear"). After Clocky has spoken it listens for a reply by itself, when that is switched on.
// while Clocky listens and talks the music waits; music it was asked for starts afterwards
struct MusicWhileTalking {
  MusicWhileTalking() { musicPause = true; }
  ~MusicWhileTalking() {
    musicPause = false;
    if (pendingMusic >= 0) { pendingMusic = MUSIC_OFF; musicApply(pendingCmd, 30); }
  }
};

// ---------------- Wake word: "Sophia", "Hey Buddy" or "Hey Nova" (ESP-SR WakeNet, on the clock itself) ----------------
// A task listens to the mic all the time for the word chosen under MORE; nothing leaves the clock until it is
// heard. Then Clocky listens hands-free, as after an answer. The task leaves the mic alone while Clocky records
// or talks (they read it) and while the alarm rings. The models are in the "model" partition (srmodels.bin).
static const char* const WAKE_NAMES[] = {"Off", "Sophia", "Hey Buddy", "Hey Nova"};
static const char* const WAKE_KEYS[] = {nullptr, "sophia", "heybuddy", "heynova"};   // in the model names
const int WAKE_CHOICES = 4;
volatile uint8_t wakeWord = 0;                                      // the choice under MORE, saved
volatile bool wakeAvailable = false;                                // the models are in flash: only then MORE shows the choice
volatile bool wakeHeard = false;                                    // set by the task, taken by loop()
volatile bool wakeHold = false, wakeIdle = true;                    // loop() wants the mic / the task is not using it
volatile bool assistantHandsFree = false;                           // the next runAssistant() starts by listening hands-free
uint32_t wakeCount = 0;
float wakeLastDb = 0;

void wakeTask(void*) {
  static int16_t st[1024 * 2];                                      // stereo from the codec; the mic is the left channel
  // an empty or never written partition (an older partition table, or no srmodels.bin flashed) means no wake word
  const esp_partition_t* part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "model");
  uint32_t count = 0;
  if (!part || esp_partition_read(part, 0, &count, 4) != ESP_OK || count == 0 || count > 32) { wakeIdle = true; vTaskDelete(nullptr); }
  srmodel_list_t* models = esp_srmodel_init("model");
  if (!models || !models->num || !esp_srmodel_filter(models, ESP_WN_PREFIX, nullptr)) {
    Serial.println("wake: no wake word models in the \"model\" partition"); wakeIdle = true; vTaskDelete(nullptr);
  }
  wakeAvailable = true;
  const esp_afe_sr_iface_t* afe = nullptr;
  esp_afe_sr_data_t* data = nullptr;
  int16_t* mono = nullptr;
  int loaded = 0, chunk = 0;
  for (;;) {
    int want = wakeWord;
    bool hold = want == 0 || wakeHold || ringing || !audioOk;
    if (hold || want != loaded) {
      wakeIdle = true;
      if (want != loaded && data) { afe->destroy(data); data = nullptr; loaded = 0; free(mono); mono = nullptr; }
      if (hold) { vTaskDelay(pdMS_TO_TICKS(50)); continue; }
      char* name = esp_srmodel_filter(models, ESP_WN_PREFIX, WAKE_KEYS[want]);
      afe_config_t* cfg = afe_config_init("M", models, AFE_TYPE_SR, AFE_MODE_LOW_COST);
      if (!name || !cfg) { Serial.printf("wake: no model for %s\n", WAKE_NAMES[want]); wakeWord = 0; if (cfg) afe_config_free(cfg); continue; }
      cfg->wakenet_init = true; cfg->wakenet_model_name = name; cfg->wakenet_model_name_2 = nullptr;
      cfg->wakenet_mode = DET_MODE_90;
      cfg->aec_init = false; cfg->se_init = false; cfg->ns_init = false; cfg->vad_init = false; cfg->agc_init = false;
      cfg->memory_alloc_mode = AFE_MEMORY_ALLOC_MORE_PSRAM;
      cfg->afe_perferred_core = 1; cfg->afe_perferred_priority = 1;
      afe = esp_afe_handle_from_config(cfg);
      data = afe ? afe->create_from_config(cfg) : nullptr;
      afe_config_free(cfg);
      if (!data) { Serial.printf("wake: could not start %s\n", WAKE_NAMES[want]); wakeWord = 0; continue; }
      chunk = afe->get_feed_chunksize(data);
      mono = (int16_t*)malloc(chunk * sizeof(int16_t));
      loaded = want;
      Serial.printf("wake: listening for \"%s\" (%s, %d-sample frames, free internal %u KB)\n", WAKE_NAMES[want], name, chunk,
                    (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024));
    }
    wakeIdle = false;
    size_t got = i2s.readBytes((char*)st, min(chunk, 1024) * 4) / 4;
    for (size_t i = 0; i < got; i++) mono[i] = st[i * 2];
    if ((int)got < chunk) continue;                                  // a short read: wait for a whole frame
    afe->feed(data, mono);
    afe_fetch_result_t* r = afe->fetch(data);
    if (r && r->wakeup_state == WAKENET_DETECTED && !wakeHold) {
      wakeCount++; wakeLastDb = r->data_volume;
      Serial.printf("wake: heard \"%s\" (#%u, %.0f dBFS)\n", WAKE_NAMES[loaded], (unsigned)wakeCount, r->data_volume);
      wakeHeard = true;
    }
  }
}

// Clocky records or talks: the wake task lets go of the mic first
struct WakeAway {
  WakeAway() { wakeHold = true; for (int i = 0; i < 40 && !wakeIdle; i++) delay(5); }
  ~WakeAway() { wakeHold = false; wakeHeard = false; }
};

void runAssistant(const char* typed, uint32_t fixedMs) {
  MusicWhileTalking music;
  WakeAway wakeAway;
  cpuSpeed(240);                                                     // recording, TLS and playback need the speed
  netWake();                                                         // Wi-Fi connects while the question is asked
  int how = 0;
  bool handsFree = assistantHandsFree;                               // woken by the wake word: listen at once
  assistantHandsFree = false;
  for (int turn = 0; turn < 12; turn++) {
    if (typed) askText = typed;
    else if (handsFree) {
      int got = recordHandsFree();
      if (got < 0) { screen = SCR_CLOCK; return; }                  // cancelled by a touch
      if (got == 0 && turn == 0) { screen = SCR_CLOCK; return; }    // woken, but nobody asked anything
      if (got == 0) break;                                          // nobody answered: show the last answer
    } else {
      listenHint = "Let go when you are done";
      if (!recordQuestion(fixedMs)) { screen = SCR_CLOCK; return; }
    }
    azTyped = typed != nullptr; azQuietFail = handsFree; azBusy = true;
    xTaskCreatePinnedToCore(azWorker, "azure", 16384, nullptr, 1, nullptr, 0);
    while (azBusy) { drawFace(FACE_THINK, 0, millis()); delay(25); }
    if (!answerText.length()) { screen = SCR_CLOCK; return; }
    how = azSpoken ? speakWithFace(volVoice, true) : 0;
    delete speech; speech = nullptr;
    typed = nullptr; fixedMs = 0;
    if (azBye) { memCount = 0; screen = SCR_CLOCK; return; }        // goodbye: back to the clock, and start fresh next time
    if (azStory || azCommand || pendingMusic >= 0) { screen = SCR_CLOCK; return; }   // after a story or an order: quiet, no listening
    if (how == 2) { handsFree = false; continue; }                  // finger still down: listen to the next question
    if (how == 0 && azSpoken && autoListen) { handsFree = true; continue; }   // listen for a reply
    break;
  }
  // afterwards the answer stays on the screen as text, when this screen can show its letters
  String shown = toAscii(answerText);
  shown.trim();
  if (how == 0 && shown.length() >= answerText.length() / 2) { screen = SCR_ANSWER; answerShownMs = millis(); }
  else screen = SCR_CLOCK;
}

// ---------------- Timers and reminders ----------------
// Set by asking Clocky: "set a timer for 10 minutes", "remind me at 19:30 to pack my bag".
// Its reply carries [TIMER 10 pizza] or [REMIND 19:30 pack my bag]; [CANCEL TIMERS] clears
// them. When one is due the clock chimes, shows it and Clocky says it. Kept over a restart.
struct Reminder { time_t at; bool timer; char text[96]; };
const int REM_MAX = 6;
Reminder rems[REM_MAX];
int remCount = 0;
Reminder remDue;                                                   // the one on the screen now
uint32_t remShownMs = 0, remChimeMs = 0;

void remSave() { prefs.putBytes("rems", rems, sizeof(Reminder) * remCount); prefs.putUChar("rem_n", remCount); }
void remLoad() {
  remCount = min((int)prefs.getUChar("rem_n", 0), REM_MAX);
  if (remCount && prefs.getBytes("rems", rems, sizeof(Reminder) * remCount) != sizeof(Reminder) * remCount) remCount = 0;
}

void remAdd(time_t at, bool timer, const String& what) {
  if (remCount == REM_MAX) { for (int i = 1; i < REM_MAX; i++) rems[i - 1] = rems[i]; remCount--; }   // the oldest goes
  Reminder& r = rems[remCount++];
  r.at = at; r.timer = timer;
  strlcpy(r.text, what.c_str(), sizeof(r.text));
  remSave();
  Serial.printf("reminder: %s \"%s\" in %ld s\n", timer ? "timer" : "reminder", r.text, (long)(at - time(nullptr)));
}

// for Clocky's instructions: what is set now
String remList() {
  if (!remCount) return "none";
  String s;
  time_t now = time(nullptr);
  for (int i = 0; i < remCount; i++) {
    char b[160]; tm t; localtime_r(&rems[i].at, &t);
    long left = max(0L, (long)(rems[i].at - now));
    snprintf(b, sizeof(b), "%s%s \"%s\" at %02d:%02d (%ld min %ld s left)", i ? "; " : "", rems[i].timer ? "timer" : "reminder",
             rems[i].text, t.tm_hour, t.tm_min, left / 60, left % 60);
    s += b;
  }
  return s;
}

// [TIMER 10 pizza], [TIMER 0.5], [REMIND 19:30 pack my bag], [CANCEL TIMERS]: acted on and taken out of the text
void remFromReply(String& text) {
  time_t now = time(nullptr);
  int i;
  if ((i = text.indexOf("[CANCEL TIMERS]")) >= 0) { remCount = 0; remSave(); text.remove(i, 15); }
  while ((i = text.indexOf("[TIMER")) >= 0 || (i = text.indexOf("[REMIND")) >= 0) {
    bool timer = text.startsWith("[TIMER", i);
    int j = text.indexOf(']', i); if (j < 0) j = text.length() - 1;
    String cmd = text.substring(i + (timer ? 6 : 7), j); cmd.trim();
    int sp = cmd.indexOf(' ');
    String when = sp > 0 ? cmd.substring(0, sp) : cmd, what = sp > 0 ? cmd.substring(sp + 1) : String("");
    what.trim();
    if (timer) {
      float minutes = when.toFloat();
      if (minutes > 0) remAdd(now + (time_t)(minutes * 60 + 0.5f), true, what);
    } else {
      int colon = when.indexOf(':');
      if (colon > 0) {
        tm t; localtime_r(&now, &t);
        t.tm_hour = when.substring(0, colon).toInt(); t.tm_min = when.substring(colon + 1).toInt(); t.tm_sec = 0; t.tm_isdst = -1;
        time_t at = mktime(&t);
        if (at <= now) { t.tm_mday++; t.tm_isdst = -1; at = mktime(&t); }   // that time has passed today: tomorrow
        remAdd(at, false, what);
      }
    }
    text.remove(i, j + 1 - i);
  }
  text.trim();
}

// the screen while one is due
void drawRemind(uint32_t ms) {
  const RGB bg = {0x14, 0x1B, 0x33}, ink = {0xFF, 0xF4, 0xD6}, soft = {0x9A, 0xA6, 0xC8};
  fb.fillScreen(c888(bg));
  float pulse = 0.5f + 0.5f * sinf(ms / 300.0f);
  disc(160, 62, 30 + 6 * pulse, ORANGE, 60);
  disc(160, 62, 30, ORANGE);
  drawBell(160, 60, WHITE);
  label(remDue.timer ? "TIME'S UP!" : "REMINDER", 160, 114, ORANGE, MEDIUM);
  String what = toAscii(remDue.text); what.trim();
  if (what.length()) bigText(what, 160, 152, &lgfx::fonts::FreeSansBold18pt7b, 1, 300, ink);
  label("Tap or press the button", 160, 214, soft);
}

// says it out loud (the music waits meanwhile). The speech is fetched by a task (the request can take
// 30 s), and loop() plays it once it is ready, so the clock keeps running meanwhile.
String remSpeakText;
volatile bool remSpeakBusy = false, remSpeakReady = false;

void remSpeakWorker(void*) {
  bool ok = false;
  if (speechMux) xSemaphoreTake(speechMux, portMAX_DELAY);
  if (!ringing && screen == SCR_REMIND) ok = azFetchSpeechLocked(remSpeakText, false);   // not worth it any more when the alarm took over (checked after the wait: the alarm's own speech may have held the lock)
  if (ok && (ringing || screen != SCR_REMIND)) { delete speech; speech = nullptr; ok = false; }   // nobody will play it
  if (speechMux) xSemaphoreGive(speechMux);
  remSpeakReady = ok;
  remSpeakBusy = false;
  vTaskDelete(nullptr);
}

void remSpeak() {
  if (!audioOk || !azReady() || remSpeakBusy || ringing) return;
  String what = remDue.text;
  String say = remDue.timer ? (what.length() ? String("Time's up! ") + what + "!" : String("Time's up!")) : String("Reminder: ") + what + ".";
  if (isArabic(what)) say = remDue.timer ? String("\xD8\xA7\xD9\x84\xD9\x88\xD9\x82\xD8\xAA \xD8\xAE\xD9\x84\xD8\xB5! ") + what : what;   // "time is up!"
  remSpeakText = say; remSpeakReady = false; remSpeakBusy = true;
  if (xTaskCreatePinnedToCore(remSpeakWorker, "remspeak", 12288, nullptr, 1, nullptr, 0) != pdPASS) remSpeakBusy = false;
}

// every loop on the reminder screen: plays the speech when the task has fetched it
void remSpeakPlay() {
  if (!remSpeakReady || ringing) return;
  remSpeakReady = false;
  if (!speech || screen != SCR_REMIND) return;
  bool was = musicPause; musicPause = true;
  speakWithFace(volVoice, false);
  delete speech; speech = nullptr;
  musicPause = was;
}

// every loop: is one due? Returns true when it just went off
bool remCheck(time_t now, bool tOk, uint32_t ms) {
  if (!tOk || !remCount || ringing) return false;
  for (int i = 0; i < remCount; i++)
    if (now >= rems[i].at) {
      remDue = rems[i];
      for (int k = i + 1; k < remCount; k++) rems[k - 1] = rems[k];
      remCount--; remSave();
      if (now - remDue.at > 600) return false;                     // missed by more than 10 minutes (switched off): skip it
      screen = SCR_REMIND; remShownMs = ms; remChimeMs = 0;
      return true;
    }
  return false;
}

// ---------------- Settings on the clock: theme, alarm sound, volumes ----------------
// Seven rows, each with a left and a right arrow. Saved when you press DONE.
const Btn B_MORE_DONE = {80, 200, 160, 40};

void saveMore() {
  prefs.putUChar("theme2", themeIdx); prefs.putUChar("a_snd", alarmSound);
  prefs.putFloat("vol_v", volVoice); prefs.putFloat("vol_a", volAlarm);
  prefs.putBool("auto_l", autoListen);
  prefs.putUChar("wake_w", wakeWord);
  prefs.putUChar("dim_min", dimMin);
  prefs.putBool("p_save", powerSave);
  previewTune = -1;
}

void drawSideArrow(float cx, float cy, int dir) {
  disc(cx, cy + 2, 11, SAND);
  disc(cx, cy, 11, WHITE);
  capsule(cx - dir * 3, cy - 5, cx + dir * 3, cy, 2, RED);
  capsule(cx + dir * 3, cy, cx - dir * 3, cy + 5, 2, RED);
}

void drawMore() {
  const auto L = lgfx::textdatum_t::middle_left;
  static const char* const NAMES[8] = {"Theme", "Alarm", "Voice vol", "Alarm vol", "Listen", "Dim after", "Power", "Wake word"};
  for (int i = 0; i < SW * SH; i++) FB[i] = pack(CREAM);
  rrect(0, 0, SW, 30, 0, RED);
  label("SETTINGS", 14, 16, WHITE, SMALL, L);
  const int rows = wakeAvailable ? 8 : 7, gap = wakeAvailable ? 21 : 24;   // the wake word row only with its models
  for (int r = 0; r < rows; r++) {
    int y = 30 + gap / 2 + r * gap;
    if (r == 7) {
      label(NAMES[r], 14, y, DIM, SMALL, L);
      drawSideArrow(122, y, -1); drawSideArrow(294, y, 1);
      label(WAKE_NAMES[wakeWord], 208, y, wakeWord ? NAVY : DIM);
      continue;
    }
    label(NAMES[r], 14, y, DIM, SMALL, L);
    drawSideArrow(122, y, -1);
    drawSideArrow(294, y, 1);
    if (r == 0) label(THEMES[themeIdx].name, 208, y, NAVY);
    else if (r == 1) label(alarmSound < TUNE_COUNT ? TUNES[alarmSound].name : (azName + "'s voice").c_str(), 208, y, NAVY);
    else if (r == 4) {
      if (azSetUp()) label(autoListen ? "After answers" : "Only when held", 208, y, NAVY);
      else label("Not set up", 208, y, DIM);
    }
    else if (r == 5) {
      char m[12];
      if (dimMin) snprintf(m, sizeof(m), "%d min", dimMin); else snprintf(m, sizeof(m), "Never");
      label(m, 208, y, NAVY);
    }
    else if (r == 6) label(powerSave ? "Saver" : "Normal", 208, y, NAVY);
    else {                                                            // volume bar
      float v = r == 2 ? volVoice : volAlarm;
      rrect(150, y - 5, 116, 10, 5, SAND);
      if (v > 0.01f) rrect(150, y - 5, max(10.0f, 116 * v), 10, 5, GREEN);
    }
  }
  pill(93, 204, 134, 30, NAVY, 0);
  label("DONE", 160, 219, WHITE);
}

// ---------------- Alarm control ----------------
// With the voice as alarm sound, Clocky says something new every 15 seconds or so,
// between rounds of the tune: first a cheerful good morning with the day and the
// weather, then playful nudges, then more insistent (but kind). The wake-up words from
// the settings page are worked in. If nobody stops the alarm within RING_TIMEOUT_MIN it
// snoozes and rings again, up to three times.
volatile bool wakeBusy = false, wakeReady = false;
uint32_t lastWakeMs = 0;
int wakeRound = 0, autoSnoozes = 0;

String wakeMessage(int round) {
  time_t now = time(nullptr); tm t; localtime_r(&now, &t);
  char when[40]; strftime(when, sizeof(when), "%A %d %B, %H:%M", &t);
  String info = String("It is ") + when + ".";
  if (wx.ok && wx.day == t.tm_yday)
    info += " Weather today: " + String(wx.tmin, 0) + " to " + String(wx.tmax, 0) + " C, " + wxHint() + ".";
  info += " Timers and reminders: " + remList() + ".";
  if (wakeWords.length()) info += " The parent's wake-up message, to work in using your own words: " + wakeWords;
  String sys = "You are " + azName + ", the friendly voice of a bedside alarm clock, waking up " + storyAudience() + ". "
               "Write only what you say out loud: one to three short sentences, no emojis, no lists. Use the language of the "
               "parent's message, English if there is none. Never mention how many times you have called. ";
  sys += round == 0 ? "This is the first call: a cheerful good morning that mentions the day, the weather and one fun or useful thing about today."
       : round < 3  ? "They are still in bed: a playful, encouraging nudge to get up, different from what you said before."
                    : "They are still not up: be more insistent but kind, say the time, and give a funny reason to get up right now.";
  String body = "{\"model\":\"" + jsonEscape(azChat) + "\",\"messages\":[{\"role\":\"system\",\"content\":\"" + jsonEscape(sys) +
                "\"},{\"role\":\"user\",\"content\":\"" + jsonEscape(info) +
                "\"}],\"max_completion_tokens\":500,\"reasoning_effort\":\"low\"}";
  String reply;
  if (azPost("wake", "/openai/v1/chat/completions", "application/json", (uint8_t*)body.c_str(), body.length(), &reply, nullptr) == 200) {
    String say = jsonString(reply, "content");
    say.trim();
    if (say.length()) return say;
  }
  return wakeWords.length() ? wakeWords : String("Good morning! Time to wake up!");
}

// makes the next message while the alarm rings; the loop plays it and asks for another
void wakeWorker(void*) {
  int fails = 0;
  while (ringing && fails < 3) {
    if (!wakeReady) {
      String say = wakeMessage(wakeRound++);
      Serial.printf("Wake: %s\n", say.c_str());
      if (ringing) wakeReady = azFetchSpeech(say);
      if (!wakeReady) { fails++; vTaskDelay(pdMS_TO_TICKS(3000)); }
    }
    vTaskDelay(pdMS_TO_TICKS(200));
  }
  wakeBusy = false;
  vTaskDelete(nullptr);
}

void stopPortal();
void stopSettings();
void startRinging() {
  musicStop();
  pendingMusic = MUSIC_OFF;                                         // music Clocky was going to start after speaking
  previewTune = -1;
  remSpeakReady = false;
  // the alarm can start on any screen: tidy up what that screen had going
  if (screen == SCR_SET) { clockEdited = false; saveAlarm(); }      // keep the alarm edits, drop the unfinished clock edit
  else if (screen == SCR_MORE) saveMore();
  if (portal) { stopPortal(); wifiConnect(); }                      // the Wi-Fi setup page and the settings page close
  if (settingsOn) stopSettings();
  if (screen == SCR_CAL) calStep = 0;
  screen = SCR_RING;
  ringStartMs = millis();
  ringMute = false; wakeReady = false; lastWakeMs = 0;
  wakeRound = autoSnoozes ? 3 : 0;                                  // rung before and still asleep: straight to insistent
  if (alarmSound == SOUND_VOICE && azReady() && !wakeBusy) {
    wakeBusy = true;
    xTaskCreatePinnedToCore(wakeWorker, "wake", 16384, nullptr, 1, nullptr, 0);
  }
  ringing = audioOk;
  Serial.println("Alarm!");
}

void stopRinging(bool snooze) {
  ringing = false;
  ringMute = false; wakeReady = false;
  rgbLedWrite(PIN_RGB, 0, 0, 0);
  snoozeUntil = snooze ? time(nullptr) + SNOOZE_MINUTES * 60 : 0;
  screen = SCR_CLOCK;
}

void openSet(const tm& t, bool tOk) {
  screen = SCR_SET; setTab = 0; clockEdited = false;
  lastInputMs = millis();
  clockH = tOk ? t.tm_hour : 12; clockM = tOk ? t.tm_min : 0;
  clockWd = tOk ? t.tm_wday : 1;
}

void closeSet() {
  saveAlarm(); snoozeUntil = 0; lastTriggerKey = -1;
  if (clockEdited) {
    time_t now = time(nullptr);
    tm t; localtime_r(&now, &t);
    bool keepDate = timeValid(now) && dateKnown && t.tm_wday == clockWd;
    if (!keepDate) { t.tm_year = 126; t.tm_mon = 0; t.tm_mday = 4 + clockWd; }   // 4 Jan 2026 is a Sunday
    t.tm_hour = clockH; t.tm_min = clockM; t.tm_sec = 0; t.tm_isdst = -1;
    setClock(mktime(&t), keepDate);
  }
  alarmArmedAt = time(nullptr);                                     // an alarm time that is already past (just edited) does not ring
  screen = SCR_CLOCK;
}

// ---------------- Serial commands ----------------
void sendShot() {
  Serial.printf("SHOT %d %d\n", SW, SH);
  const uint8_t* p = (const uint8_t*)FB;
  size_t len = SW * SH * 2, sent = 0;
  uint32_t start = millis();
  while (sent < len && millis() - start < 8000) {
    size_t n = Serial.write(p + sent, min((size_t)1024, len - sent));
    sent += n;
    if (!n) delay(2);
  }
  Serial.flush();
}

bool fpsLog = false;
uint32_t fpsN = 0, fpsDraw = 0, fpsPush = 0, fpsGapMax = 0, fpsMs = 0;

void handleCommand(char* line) {
  char* arg = strchr(line, ' ');
  if (arg) *arg++ = 0;
  if (!strcmp(line, "shot")) sendShot();
  else if (!strcmp(line, "time") && arg) { setClock(atol(arg), true); Serial.println("ok"); }
  else if (!strcmp(line, "scr") && arg) {
    time_t now = time(nullptr); tm t; localtime_r(&now, &t);
    if (!strcmp(arg, "wifi")) screen = SCR_WIFI;
    else if (!strcmp(arg, "more")) { screen = SCR_MORE; lastInputMs = millis(); }
    else if (!strcmp(arg, "splash")) { screen = SCR_SPLASH; splashHold = true; }
    else if (!strcmp(arg, "portal")) { screen = SCR_WIFI; startPortal(); }
    else if (!strcmp(arg, "settings")) { screen = SCR_WIFI; startSettings(); }
    else if (!strcmp(arg, "ring")) startRinging();
    else if (!strcmp(arg, "music")) { screen = SCR_MUSIC; lastInputMs = millis(); }
    else { if (screen == SCR_RING) stopRinging(false);
           if (portal) stopPortal();
           if (settingsOn) stopSettings();
           splashHold = false;
           if (!strcmp(arg, "set")) openSet(t, timeValid(now)); else screen = SCR_CLOCK; }
    Serial.println("ok");
  }
  else if (!strcmp(line, "night") && arg) { forceNight = !strcmp(arg, "auto") ? -1 : atoi(arg); Serial.println("ok"); }
  else if (!strcmp(line, "alarm") && arg) {
    int h, m;
    if (sscanf(arg, "%d %d", &h, &m) == 2) { alarmH = h % 24; alarmM = m % 60; alarmOn = true; saveAlarm(); lastTriggerKey = -1; alarmArmedAt = time(nullptr); }
    Serial.println("ok");
  }
  else if (!strcmp(line, "days") && arg) { alarmDays = atoi(arg) & 0x7F; saveAlarm(); Serial.println("ok"); }
  else if (!strcmp(line, "rot") && arg) { lcdRot = atoi(arg) & 7; lcd.setRotation(lcdRot); Serial.println("ok"); }
  else if (!strcmp(line, "cal")) { startCal(); Serial.println("ok"); }
  else if (!strcmp(line, "theme") && arg) { themeIdx = constrain(atoi(arg), 0, THEME_COUNT - 1); prefs.putUChar("theme2", themeIdx); Serial.println("ok"); }
  else if (!strcmp(line, "ask") && arg) { if (azReady()) runAssistant(arg, 0); else Serial.println("assistant: not set up or no Wi-Fi"); }
  else if (!strcmp(line, "hear") && arg) { if (azReady()) runAssistant(nullptr, atoi(arg) * 1000UL); else Serial.println("assistant: not set up or no Wi-Fi"); }
  else if (!strcmp(line, "face") && arg) {                          // draw the robot face once and send it as a picture
    int mode = 0; float level = 0;
    sscanf(arg, "%d %f", &mode, &level);
    drawFace(mode, level, 1000);
    sendShot();
  }
  else if (!strcmp(line, "mic")) { if (audioOk) micTest(); else Serial.println("mic: audio chip not found"); }
  else if (!strcmp(line, "wx") && arg) {
    int code, rain; float lo, hi;
    time_t now = time(nullptr); tm t; localtime_r(&now, &t);
    if (sscanf(arg, "%d %f %f %d", &code, &lo, &hi, &rain) == 4) wx = {true, t.tm_yday, code, lo, hi, rain};
    Serial.println("ok");
  }
#ifdef HAS_CHARACTER
  else if (!strcmp(line, "char") && arg) { charIdx = constrain(atoi(arg), 0, CHAR_COUNT); prefs.putUChar("char", charIdx); Serial.println("ok"); }
  else if (!strcmp(line, "rotate") && arg) { rotateMs = atol(arg) * 1000UL; lastRotateMs = millis(); Serial.println("ok"); }
#endif
  else if (!strcmp(line, "diag")) { drawDiag(); Serial.println("ok"); }
  else if (!strcmp(line, "pomo")) { pomoTap(millis()); Serial.println(pomoMode ? "pomodoro: focus" : "pomodoro: stopped"); }
  else if (!strcmp(line, "music")) {                               // music [radio|jazz|classical|...|lullaby|rain|ocean|noise|card|next|prev|shuffle|list|stop] [minutes]
    String a = arg ? arg : ""; a.toLowerCase();
    if (a.startsWith("stop")) musicStop();
    else if (a.startsWith("pause")) musicHeld = musicKind >= 0;
    else if (a.startsWith("resume")) musicHeld = false;
    else if (a.startsWith("vol")) { if (a.indexOf(' ') > 0) musicSetVolume(a.substring(a.indexOf(' ') + 1).toInt() / 100.0f); }   // music vol 70
    else if (a.startsWith("list")) { for (int i = 0; i < STATION_COUNT; i++) Serial.printf("  %2d %s: %s (%s)\n", i, STATIONS[i].key, STATIONS[i].name, STATIONS[i].words); }
    else if (a.length()) musicApply(parsePlayCmd(a.c_str()), 30);          // music jazz 30 | music card shuffle | music next | music list
    Serial.printf("music: %s%s, %d min left, volume %d%%, buffered %.1f s, ran dry %u times, free PSRAM %u KB\n", musicKind >= 0 ? MUSIC_NAMES[musicKind] : "off",
                  musicHeld ? " (paused)" : "", musicMinutesLeft(), (int)lroundf(volVoice * 100), (radioHead - radioTail) / (float)SR,
                  (unsigned)radioUnderruns, (unsigned)(ESP.getFreePsram() / 1024));
  }
  else if (!strcmp(line, "wake")) { Serial.print("wake: "); Serial.println(wakeMessage(arg ? atoi(arg) : 0)); }   // what Clocky would say
  else if (!strcmp(line, "timer")) {                               // timer [minutes [what]]: set one, or list them
    if (arg) { const char* w = strchr(arg, ' '); remAdd(time(nullptr) + (time_t)(atof(arg) * 60 + 0.5f), true, w ? String(w + 1) : String("")); }
    Serial.printf("timers: %s\n", remList().c_str());
  }
  else if (!strcmp(line, "psave")) {                               // psave [0|1]: the power saver, and is Wi-Fi on?
    if (arg) { powerSave = atoi(arg) != 0; prefs.putBool("p_save", powerSave); }
    Serial.printf("power saver %s, Wi-Fi %s\n", powerSave ? "on" : "off",
                  netUp() ? "connected" : WiFi.getMode() == WIFI_OFF ? "off" : "connecting");
  }
  else if (!strcmp(line, "fps")) { fpsLog = !fpsLog; Serial.printf("fps log %s\n", fpsLog ? "on" : "off"); }
  else if (!strcmp(line, "ww")) {                                   // ww [0-3]: the wake word (0 = off), and how often it was heard
    if (arg) { wakeWord = constrain(atoi(arg), 0, WAKE_CHOICES - 1); prefs.putUChar("wake_w", wakeWord); }
    Serial.printf("wake word: %s%s, heard %u times, last at %.0f dBFS, mic %s\n", WAKE_NAMES[wakeWord],
                  wakeAvailable ? "" : " (no models in flash)", (unsigned)wakeCount, wakeLastDb, wakeIdle ? "free" : "in use");
  }
  else if (!strcmp(line, "sched")) {                                // sched [day] [child]: ask the Pi like the tool does
    char day[24] = "today", child[24] = "";
    if (arg) sscanf(arg, "%23s %23s", day, child);
    Serial.printf("schedule %s: %s\n", schedReady() ? "set up" : "NOT set up", fetchSchedule(day, child).c_str());
  }
  else if (!strcmp(line, "upcoming")) {                             // upcoming [days] [child]: like the get_upcoming tool
    int days = 7; char child[24] = "";
    if (arg) sscanf(arg, "%d %23s", &days, child);
    Serial.printf("schedule %s: %s\n", schedReady() ? "set up" : "NOT set up", fetchUpcoming(days, child).c_str());
  }
  else if (!strcmp(line, "btn")) {                                 // watch the top button for 20 s
    Serial.printf("btn: IO%d=%d (1 = released)\n", PIN_BTN, digitalRead(PIN_BTN));
    int last = digitalRead(PIN_BTN), changes = 0;
    for (uint32_t t0 = millis(); millis() - t0 < 20000; delay(5)) {
      int v = digitalRead(PIN_BTN);
      if (v != last) { Serial.printf("btn: %s at %lu ms\n", v ? "released" : "PRESSED", millis() - t0); last = v; changes++; }
    }
    Serial.printf("btn: done, %d changes\n", changes);
  }
  else Serial.println("?");
}

// Microphone test: records half a second and reports how loud it was and the
// main pitch, first in quiet, then while the alarm tune plays from the speaker.
void micMeasure(const char* what) {
  const int frames = SR / 2;
  int16_t* buf = (int16_t*)allocBig(frames * 4);
  if (!buf) { Serial.println("mic: no memory"); return; }
  i2s.readBytes((char*)buf, SR / 10 * 4);                         // drop what was waiting
  size_t got = i2s.readBytes((char*)buf, frames * 4) / 4;
  double sum = 0, mean = 0;
  int peak = 0, crossings = 0;
  for (size_t i = 0; i < got; i++) mean += buf[i * 2];
  mean = got ? mean / got : 0;
  for (size_t i = 0; i < got; i++) {
    int v = buf[i * 2] - (int)mean;
    sum += (double)v * v;
    peak = max(peak, abs(v));
    if (i && ((buf[i * 2] - mean) >= 0) != ((buf[(i - 1) * 2] - mean) >= 0)) crossings++;
  }
  Serial.printf("mic %s: %u samples, loudness %.0f, peak %d, about %d Hz\n", what, (unsigned)got,
                got ? sqrt(sum / got) : 0.0, peak, got ? (int)(crossings * (long)SR / (2 * got)) : 0);
  free(buf);
}

void micTest() {
  micMeasure("quiet");
  ringStartMs = millis() - 30000;                                 // full volume straight away
  ringing = true;
  delay(250);
  micMeasure("while the speaker plays");
  ringing = false;
}

void pollSerial() {
  static char line[240];
  static int len = 0;
  while (Serial.available()) {
    char ch = Serial.read();
    if (ch == '\n' || ch == '\r') { if (len) { line[len] = 0; len = 0; handleCommand(line); } }
    else if (len < (int)sizeof(line) - 1) line[len++] = ch;
  }
}

// ---------------- Setup ----------------
void setup() {
  Serial.begin(115200);
  clkLoopTask = xTaskGetCurrentTaskHandle();
  speechMux = xSemaphoreCreateMutex();
  if (esp_reset_reason() != ESP_RST_POWERON && rtcMagic == ALARM_RTC_MAGIC) {   // a restart, not a power cut: remember what already rang
    lastTriggerKey = rtcLastKey; snoozeUntil = (time_t)rtcSnoozeUntil;
  }
  rtcMagic = ALARM_RTC_MAGIC;

  pinMode(PIN_AMP_EN, OUTPUT); digitalWrite(PIN_AMP_EN, HIGH);   // amp off
  if (PIN_BTN_GND >= 0) { pinMode(PIN_BTN_GND, OUTPUT); digitalWrite(PIN_BTN_GND, LOW); }
  pinMode(PIN_BTN, INPUT_PULLUP);
  rgbLedWrite(PIN_RGB, 0, 0, 0);

  prefs.begin("alarm", false);
  alarmH  = prefs.getInt("h", 7);
  alarmM  = prefs.getInt("m", 0);
  alarmOn = prefs.getBool("on", true);
  alarmDays = prefs.getUChar("days", 0x3E);
#ifdef HAS_CHARACTER
  charIdx = min((int)prefs.getUChar("char", 0), CHAR_COUNT);
#endif
  // touch: values measured on an ES3C28P, unless a calibration for this rotation is saved
  tcal = (LCD_ROTATION == 3) ? TouchCal{true, 1.03f, -5, -1.229f, 258} : TouchCal{true, -1.03f, 324, 1.229f, -19};
  if (prefs.isKey("tax") && prefs.getInt("trot", -1) == LCD_ROTATION)
    tcal = {prefs.getBool("tsw", true), prefs.getFloat("tax"), prefs.getFloat("tbx"), prefs.getFloat("tay"), prefs.getFloat("tby")};

  lcd.init();
  lcd.setRotation(LCD_ROTATION);
  lcd.setBrightness(0);
  lcd.fillScreen((uint32_t)0x000000u);

  // frame buffer first, while the memory is still in one piece
  fb.setColorDepth(16);
  fb.setPsram(true);
  if (!fb.createSprite(SW, SH)) { fb.setPsram(false); fb.createSprite(SW, SH); }
  FB = (uint16_t*)fb.getBuffer();
  if (!FB) {
    lcd.setBrightness(BRIGHT_DAY);
    lcd.drawString("Not enough memory for the screen", 10, 10);
    Serial.println("Frame buffer allocation failed");
    for (;;) delay(1000);
  }
  buildGlyphs(gBig, GLYPHS, 70, 6.5f, false, 1.1f);
  buildGlyphs(gMid, GLYPHS, 46, 4.5f, false, 1.1f);
  buildGlyphs(gSmall, GLYPHS, 36, 3.6f, false, 1.1f);
  buildGlyphs(gHuge, BLOCKY, 84, 9, true, 0.7f);
  buildNixie();
  buildGlyphs(gOdo, GLYPHS, 96, 5.5f, false, 1.1f, 0.5f);       // the odometer's tall, narrow digits

  // touch and audio codec share one I2C bus
  pinMode(PIN_TP_RST, OUTPUT);
  digitalWrite(PIN_TP_RST, LOW); delay(10); digitalWrite(PIN_TP_RST, HIGH); delay(200);
  Wire.begin(PIN_TP_SDA, PIN_TP_SCL, 400000);
  Wire.beginTransmission(FT6336_ADDR);
  touchOk = (Wire.endTransmission() == 0);

  i2s.setPins(PIN_I2S_BCLK, PIN_I2S_WS, PIN_I2S_DOUT, PIN_I2S_DIN, PIN_I2S_MCLK);
  if (i2s.begin(I2S_MODE_STD, SR, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO)) {
    audioOk = es8311Init();
  }
  Serial.printf("Touch %s, audio %s, PSRAM %s\n", touchOk ? "ok" : "NOT found",
                audioOk ? "ok" : "NOT found", psramFound() ? "yes" : "no");
  if (audioOk) xTaskCreatePinnedToCore(audioTask, "audio", 4096, nullptr, 2, nullptr, 0);
  if (touchOk) xTaskCreatePinnedToCore(touchTask, "touch", 3072, nullptr, 3, nullptr, 0);   // after the codec: they share the bus
  if (audioOk) xTaskCreatePinnedToCore(wakeTask, "wake", 8192, nullptr, 1, nullptr, 1);     // the wake word, beside loop()

  // Wi-Fi: what was set up from the phone, else what config.h says
  setenv("TZ", TZ_INFO, 1); tzset();
  sntp_set_time_sync_notification_cb(onNtpSync);
  wifiSsid = prefs.getString("ssid", "");
  wifiPass = prefs.getString("pass", "");
  wxLat = prefs.getFloat("lat", WEATHER_LAT); wxLon = prefs.getFloat("lon", WEATHER_LON);
  azEndpoint = prefs.getString("az_ep", ""); azKey = prefs.getString("az_key", "");
  azStt = prefs.getString("az_stt", ""); azChat = prefs.getString("az_chat", ""); azTts = prefs.getString("az_tts", "");
  azName = prefs.getString("az_name", "Clocky"); azVoice = prefs.getString("az_voice", AZURE_VOICE);
  azVoiceAr = prefs.getString("az_voice_ar", AZURE_VOICE_AR);
  radioUrl = prefs.getString("radio", RADIO_URL);
  radioStation = constrain((int)prefs.getChar("stn", -1), -1, STATION_COUNT - 1); localShuffle = prefs.getBool("shuf", false);
  listenerAges = prefs.getString("ages", "");
  remLoad();
  schedUrl = prefs.getString("sc_url", ""); schedToken = prefs.getString("sc_tok", "");
  volVoice = prefs.getFloat("vol_v", VOLUME_MAX); volAlarm = prefs.getFloat("vol_a", VOLUME_MAX);
  // "theme2" since the list shrank to two; an old choice of Pixel jump (then number 5) is kept
  themeIdx = prefs.isKey("theme2") ? prefs.getUChar("theme2", 0) : (prefs.getUChar("theme", 0) == 5 ? THEME_PIXEL : 0);
  themeIdx = constrain(themeIdx, 0, THEME_COUNT - 1);
  alarmSound = min((int)prefs.getUChar("a_snd", 0), TUNE_COUNT);
  autoListen = prefs.getBool("auto_l", true);
  wakeWord = min((int)prefs.getUChar("wake_w", 0), WAKE_CHOICES - 1);   // the wake word: off until chosen under MORE
  dimMin = prefs.getUChar("dim_min", 5);
  powerSave = prefs.getBool("p_save", false);
  wakeWords = prefs.getString("a_words", wakeWords);
  if (!wifiSsid.length() && strlen(WIFI_SSID) && strcmp(WIFI_SSID, "YourWiFi")) { wifiSsid = WIFI_SSID; wifiPass = WIFI_PASS; }
  wifiConnect();
  if (wifiSsid.length()) { screen = SCR_SPLASH; splashStartMs = millis(); }

  beep(1200);
  wdtFeed(); wdtOn = true;
  xTaskCreatePinnedToCore(wdtTask, "wdt", 3072, nullptr, 3, nullptr, 0);
}

// ---------------- Loop ----------------
void loop() {
  pollSerial();
  if (portal) dns.processNextRequest();
  if (portal || settingsOn) web.handleClient();
  wdtFeed();
  uint32_t ms = millis();
  if (wxDone) { wx = wxNew; wxDone = false; }                        // a finished weather fetch, copied in on this task
  time_t now = time(nullptr);
  bool tOk = timeValid(now);
  tm t; localtime_r(&now, &t);
  bool night = forceNight >= 0 ? forceNight : (tOk && isNight(t));
  bool golden = tOk && isGolden(t);

  // ---- top button: short press / long press ----
  static bool btnPrev = false, longFired = false, btnWoke = false;
  static uint32_t btnDownMs = 0;
  bool btn = digitalRead(PIN_BTN) == LOW;
  bool shortPress = false, longPress = false;
  if (btn && !btnPrev) {                                             // the press started: was the screen dimmed or asleep?
    btnDownMs = ms; longFired = false;
    btnWoke = dimActive || (screen == SCR_CLOCK && night && ms > boostUntilMs);
  }
  if (btn && !longFired && ms - btnDownMs > 600) { longPress = true; longFired = true; }
  if (!btn && btnPrev && !longFired && ms - btnDownMs > 30) shortPress = true;
  btnPrev = btn;

  // ---- touch: press edge + auto-repeat ----
  static bool touchPrev = false;
  static uint32_t touchDownMs = 0, lastRepeat = 0;
  static uint32_t seenPresses = 0;
  static Screen pressScreen = SCR_CLOCK;                             // the screen a press started on
  static bool pressWoke = false;                                     // that press only woke the dimmed screen
  int tx = 0, ty = 0;
  bool touch = readTouch(tx, ty);
  bool tap = false, repeat = false;
  if (tPresses != seenPresses) {                                     // a new press, even one that is already over
    seenPresses = tPresses; tap = true; tx = tPressX; ty = tPressY; touchDownMs = ms; lastRepeat = ms;
    pressScreen = screen;
    pressWoke = dimActive;
  }
  if (touch && touchPrev && ms - touchDownMs > 500 && ms - lastRepeat > 110) { repeat = true; lastRepeat = ms; }
  static int lastTx = 0, lastTy = 0;
  bool touchUp = (!touch && touchPrev) || (tap && !touch);           // finger lifted (a quick tap is down and up at once)
  uint32_t heldMs = ms - touchDownMs;
  if (touch || tap) { lastTx = tx; lastTy = ty; } else { tx = lastTx; ty = lastTy; }
  touchPrev = touch;
  if (touch || btn) lastInputMs = ms;

  // ---- alarm trigger ----
  // From every screen (not only the idle ones), and catching up when loop() was busy or blocked
  // through the alarm minute: see alarm_logic.h
  {
    AlarmCtx ac = {tOk, screen == SCR_RING, alarmOn, alarmDays, alarmH, alarmM, now, t.tm_wday, t.tm_hour, t.tm_min,
                   lastTriggerKey, snoozeUntil, alarmArmedAt};
    AlarmDecision ad = alarmDecide(ac);
    if (ad.action == ALARM_RING) {
      lastTriggerKey = ad.key; snoozeUntil = 0;
      if (alarmIsWeekend(ad.alarmWday)) { alarmDays &= ~(1 << ad.alarmWday); saveAlarm(); }   // weekend days ring once
      startRinging();
    } else if (ad.action == ALARM_RING_SNOOZE) {
      snoozeUntil = 0; startRinging();
    }
    rtcLastKey = lastTriggerKey; rtcSnoozeUntil = (int32_t)snoozeUntil;   // kept over a watchdog restart
  }

  // ---- power saver: Wi-Fi off when nothing has used it for 30 s (once the time is known) ----
  if (screen == SCR_WIFI || portal || settingsOn) netWake();
  if (!powerSave && !portal && wifiSsid.length() && WiFi.getMode() == WIFI_OFF) wifiConnect();   // switched back off
  if (powerSave && WiFi.getMode() != WIFI_OFF && !netBusy && !ringing && dateKnown && ms - netUseMs > 30000) {
    WiFi.disconnect(true); WiFi.mode(WIFI_OFF);
  }

  // ---- timers and reminders ----
  if (screen != SCR_RING) remCheck(now, tOk, ms);

  // ---- brightness ----
  int bright = powerSave ? BRIGHT_SAVE : BRIGHT_DAY;
  bool screenOff = powerSave && screen == SCR_CLOCK && night && ms > boostUntilMs;   // dark at night until touched
  if (screen == SCR_CLOCK && night && ms > boostUntilMs) bright = screenOff ? 0 : BRIGHT_NIGHT;
  dimActive = screen == SCR_CLOCK && dimMin && ms - lastInputMs > dimMin * 60000UL && ms > boostUntilMs;
  if (dimActive) bright = min(bright, BRIGHT_DIM);                  // no one has touched it for a while
  static int lastBright = -1;
  if (bright != lastBright) { lcd.setBrightness(bright); lastBright = bright; }

  bool redraw = tap || repeat || shortPress || longPress;
  uint32_t frameMs = 66;

  // heard on the clock (also dimmed or asleep), Clocky's answer or the MUSIC screen
  if (wakeHeard) {
    wakeHeard = false;
    if ((screen == SCR_CLOCK || screen == SCR_ANSWER || screen == SCR_MUSIC) && !ringing && azReady()) {
      lastInputMs = ms; if (night) boostUntilMs = ms + 10000;
      lcd.setBrightness(powerSave ? BRIGHT_SAVE : BRIGHT_DAY); lastBright = -1;   // the face must show
      beep(1700);
      assistantHandsFree = true;
      runAssistant(nullptr, 0);
      return;
    }
  }

  switch (screen) {
    case SCR_CLOCK: {
      // top button: a short press on a dimmed or sleeping screen only wakes it, otherwise it
      // cancels a snooze; holding it talks to Clocky (when Clocky is set up), even from standby
      if (shortPress && btnWoke) { if (night) boostUntilMs = ms + 10000; }
      else if (shortPress && musicKind >= 0) { musicStop(); beep(900); }
      else if (shortPress) { if (snoozeUntil) { snoozeUntil = 0; beep(900); } else beep(); }
      else if (longPress && azReady()) { if (night) boostUntilMs = ms + 10000; beep(1700); runAssistant(nullptr, 0); break; }
      else if (longPress && btnWoke) { if (night) boostUntilMs = ms + 10000; }
      // holding a finger on the clock asks the assistant; a short tap does the rest. Only a press
      // that started on the clock counts: lifting the finger after DONE elsewhere is not a new tap
      bool mine = pressScreen == SCR_CLOCK && !pressWoke;
      if (mine && touch && heldMs > 600 && azReady() && !(night && ms > boostUntilMs)) { beep(1700); runAssistant(nullptr, 0); break; }
      if (mine && touchUp && heldMs < 600) {
        if (night && ms > boostUntilMs) boostUntilMs = ms + 10000;
        else if (musicKind >= 0 && hit(barBtn(BAR_ALL), tx, ty)) {   // the music bar
          if (hit(barBtn(BAR_NAME), tx, ty)) { screen = SCR_MUSIC; lastInputMs = ms; beep(); break; }
          if (hit(barBtn(BAR_VDN), tx, ty)) musicSetVolume(volVoice - 0.1f);
          else if (hit(barBtn(BAR_VUP), tx, ty)) musicSetVolume(volVoice + 0.1f);
          else if (hit(barBtn(BAR_PAUSE), tx, ty)) musicHeld = !musicHeld;
          else musicStop();
          beep(1700);
        }
#ifdef HAS_CHARACTER
        else if ((themeIdx == 0 || themeIdx == THEME_PIXEL || themeIdx == THEME_BLOCK || themeIdx == THEME_SKY) &&   // the others have no character
                 hit(themeIdx == THEME_SKY ? B_CHAR_SKY : (themeIdx == THEME_PIXEL || themeIdx == THEME_BLOCK) ? B_CHAR_LOW : B_CHAR_MID, tx, ty)) {   // next character, then none
          charIdx = (charIdx + 1) % (CHAR_COUNT + 1);
          prefs.putUChar("char", charIdx);
          lastRotateMs = ms;
          beep(1700);
        }
#endif
        else if (themeIdx == THEME_POMO && hit(B_POMO, tx, ty)) { pomoTap(ms); beep(1700); }
        else { openSet(t, tOk); beep(); }
      }
#ifdef HAS_CHARACTER
      // the characters take turns; choosing "none" by tapping stops that
      if (rotateMs && CHAR_COUNT > 1 && hasChar() && ms - lastRotateMs >= rotateMs) {
        charIdx = (charIdx + 1) % CHAR_COUNT;
        lastRotateMs = ms;
      }
#endif
      // weather: once a day, right after the date changes or the clock starts; a failed try waits 10 minutes
      if (tOk && dateKnown && !wxBusy && (WiFi.status() == WL_CONNECTED || (powerSave && wifiSsid.length())) && wx.day != t.tm_yday &&
          (!wxTryMs || ms - wxTryMs > 600000)) {
        wxTryMs = ms | 1;
        wxYday = t.tm_yday; wxBusy = true;                        // in a task: loop() must not wait for Wi-Fi or the web
        if (xTaskCreatePinnedToCore(wxWorker, "weather", 8192, nullptr, 1, nullptr, 0) != pdPASS) wxBusy = false;
      }
      // redraw only as often as something on the face moves (a new second always redraws, below)
      bool sleeping = night && ms > boostUntilMs;
      frameMs = (sleeping || themeIdx == THEME_WORLD) ? 1000                      // the map changes slowly
              : (themeIdx == THEME_BLOCK || (hasChar() && themeIdx == 0)) ? 66      // the character moves
              : themeIdx == 0 ? 200                                               // the sun bobs
              : (themeIdx == THEME_POMO && pomoMode != POMO_IDLE) ? 100           // the pulsing dot
              : 500;                                                              // colons blink twice a second
      if (themeIdx == THEME_PIXEL && pixBusy && !(night && ms > boostUntilMs)) frameMs = 0;   // as smooth as the screen allows
      if (themeIdx >= THEME_ODO && themeBusy && !(night && ms > boostUntilMs)) frameMs = 0;
      break;
    }

    case SCR_SET: {
      int& h = setTab == 0 ? alarmH : clockH;
      int& m = setTab == 0 ? alarmM : clockM;
      bool changed = false;
      if (tap || repeat) {
        if (hit(B_HUP, tx, ty)) { h = (h + 1) % 24; changed = true; }
        if (hit(B_HDN, tx, ty)) { h = (h + 23) % 24; changed = true; }
        if (hit(B_MUP, tx, ty)) { m = (m + 1) % 60; changed = true; }
        if (hit(B_MDN, tx, ty)) { m = (m + 59) % 60; changed = true; }
      }
      if (changed) { if (setTab == 1) clockEdited = true; else alarmArmedAt = time(nullptr); if (tap) beep(1800); }   // an edit in progress must not ring at once
      if (tap && hit(B_TAB_A, tx, ty)) { setTab = 0; beep(); }
      if (tap && hit(B_TAB_C, tx, ty)) { setTab = 1; beep(); }
      if (touch && heldMs > 6000 && ty < 30) { startCal(); beep(700); break; }   // long hold on the red bar: recalibrate touch
      if (tap && hit(B_TAB_W, tx, ty)) { closeSet(); screen = SCR_WIFI; beep(); break; }
      if (tap && hit(B_TAB_M, tx, ty)) { closeSet(); screen = SCR_MORE; beep(); break; }
      if (tap && hit(B_TAB_U, tx, ty)) { closeSet(); screen = SCR_MUSIC; lastInputMs = ms; beep(); break; }
      if (tap && setTab == 0 && hit(B_TOG, tx, ty)) { alarmOn = !alarmOn; alarmArmedAt = time(nullptr); beep(); }
      if (tap && hit(B_DAYS, tx, ty)) {
        int wd = ((tx - B_DAYS.x) / 42 + 1) % 7;
        if (setTab == 0) { alarmDays ^= 1 << wd; alarmArmedAt = time(nullptr); }
        else { clockWd = wd; clockEdited = true; }
        beep(1700);
      }
      bool done = (tap && hit(B_OK, tx, ty)) || shortPress || (ms - lastInputMs > 20000);
      if (done) { closeSet(); beep(1300); }
      frameMs = 250;
      break;
    }

    case SCR_RING: {
      if (wakeReady && speech && (!lastWakeMs || ms - lastWakeMs > 15000)) {   // Clocky's turn
        ringMute = true;
        delay(250);                                                   // let the current note end
        speakWithFace(volAlarm, false);                               // a touch cuts it short; the tap is then handled below
        ringMute = false;
        lastWakeMs = millis();
        wakeReady = false;                                            // the worker makes the next one
        break;
      }
      float p = (sinf(ms / 180.0f) + 1) * 0.5f;                         // LED pulse
      rgbLedWrite(PIN_RGB, 255 * p, 120 * p, 0);
      bool ringTouchOk = ms - ringStartMs > 800;                        // a finger already on the screen (e.g. on the settings) must not dismiss it
      if (tap && ringTouchOk && hit(B_SNOOZE, tx, ty)) { stopRinging(true); autoSnoozes = 0; }
      else if (ringTouchOk && (shortPress || longPress || tap)) { stopRinging(false); autoSnoozes = 0; }   // the top button, STOP, or a tap anywhere else
      else if (ms - ringStartMs > RING_TIMEOUT_MIN * 60000UL) {     // nobody came: snooze and ring again, three times
        bool again = autoSnoozes < 3;
        stopRinging(again);
        autoSnoozes = again ? autoSnoozes + 1 : 0;
      }
      frameMs = 40;
      break;
    }

    case SCR_CAL: {
      if (tap) { beep(); calTap(); }
      frameMs = 100;
      break;
    }

    case SCR_SPLASH: {                                                // until the time is known, at most 25 s
      if (tap || shortPress || (!splashHold && (tOk || ms - splashStartMs > 25000))) { screen = SCR_CLOCK; splashHold = false; }
      break;
    }

    case SCR_ANSWER: {                                                // the assistant's answer, until a tap or 20 s
      if (tap || shortPress || ms - answerShownMs > 20000) screen = SCR_CLOCK;
      frameMs = 500;
      break;
    }

    case SCR_REMIND: {
      if (!remChimeMs || ms - remChimeMs > 20000) {                   // chime now and every 20 s; Clocky says it once
        bool first = !remChimeMs;
        remChimeMs = ms;
        drawRemind(ms); fb.pushSprite(0, 0);
        bool was = musicPause; musicPause = true;
        for (int k = 0; k < 3; k++) { beep(k == 1 ? 2000 : 1600); delay(260); }
        musicPause = was;
        if (first) remSpeak();
        lastInputMs = millis();
      }
      remSpeakPlay();
      if (tap || shortPress || ms - remShownMs > 120000) { screen = SCR_CLOCK; beep(1300); }
      frameMs = 100;
      break;
    }
    case SCR_MUSIC: {
      if (tap) {
        for (int k = 0; k < MUSIC_KINDS; k++)
          if (hit(musicBtn(k), tx, ty)) { musicStart(k, MUSIC_TIMES[musicTimeIdx]); beep(1700); }
        for (int k = 0; k < 5; k++)
          if (hit(musicTimeBtn(k), tx, ty)) {
            musicTimeIdx = k; beep(1700);
            if (musicKind >= 0) musicEndMs = millis() + MUSIC_TIMES[k] * 60000UL;   // a new time for what plays
          }
        if (hit(B_MUSIC_PREV, tx, ty)) { musicStep(-1); beep(1700); }
        if (hit(B_MUSIC_NEXT, tx, ty)) { musicStep(1); beep(1700); }
        if (musicKind == MUSIC_LOCAL && hit(B_MUSIC_SHUF, tx, ty)) { musicSetShuffle(!localShuffle); beep(1700); }
        if (hit(B_MUSIC_STOP, tx, ty)) { musicStop(); beep(900); }
        if (musicKind >= 0 && hit(B_MUSIC_PAUSE, tx, ty)) { musicHeld = !musicHeld; beep(1700); }
        if (hit(B_MUSIC_VDN, tx, ty)) { musicSetVolume(volVoice - 0.1f); beep(1700); }
        if (hit(B_MUSIC_VUP, tx, ty)) { musicSetVolume(volVoice + 0.1f); beep(1700); }
      }
      if ((tap && hit(B_MUSIC_DONE, tx, ty)) || shortPress || ms - lastInputMs > 30000) { screen = SCR_CLOCK; beep(1300); }
      frameMs = 1000;
      break;
    }
    case SCR_MORE: {
      int dir = (tx >= 100 && tx < 146) ? -1 : (tx >= 270) ? 1 : 0;
      if (tap && dir && ty >= 30 && ty < 198) {
        int row = (ty - 30) / (wakeAvailable ? 21 : 24);              // the same rows as drawMore()
        if (row == 7 && wakeAvailable) wakeWord = (wakeWord + dir + WAKE_CHOICES) % WAKE_CHOICES;
        else if (row == 0) themeIdx = (themeIdx + dir + THEME_COUNT) % THEME_COUNT;
        else if (row == 1) {
          alarmSound = (alarmSound + dir + TUNE_COUNT + 1) % (TUNE_COUNT + 1);
          if (alarmSound == SOUND_VOICE && !azSetUp())                // no assistant: skip its voice
            alarmSound = (alarmSound + dir + TUNE_COUNT + 1) % (TUNE_COUNT + 1);
          previewTune = alarmSound < TUNE_COUNT ? (int)alarmSound : -1;     // hear the tune
        } else if (row == 4) { if (azSetUp()) autoListen = !autoListen; }
        else if (row == 5) {
          const int n = sizeof(DIM_CHOICES);
          int k = 0;
          while (k < n - 1 && DIM_CHOICES[k] != dimMin) k++;
          dimMin = DIM_CHOICES[(k + dir + n) % n];
        }
        else if (row == 6) powerSave = !powerSave;
        else {
          float& v = row == 2 ? volVoice : volAlarm;
          v = constrain(lroundf(v * 10) + dir, 0L, 10L) / 10.0f;
        }
        if (row != 1 || alarmSound == SOUND_VOICE) beep(1700);
      }
      if ((tap && hit(B_MORE_DONE, tx, ty)) || shortPress || ms - lastInputMs > 30000) { saveMore(); screen = SCR_CLOCK; beep(1300); }
      frameMs = 150;
      break;
    }

    case SCR_WIFI: {
      if (portal) {
        if (portalDoneMs && ms > portalDoneMs) { stopPortal(); wifiConnect(); screen = SCR_CLOCK; beep(1300); }
        else if ((tap && hit(B_WCANCEL, tx, ty)) || ms - portalStartMs > 300000) {
          stopPortal(); wifiConnect(); screen = SCR_CLOCK; beep();
        }
      } else if (settingsOn) {
        if ((tap && hit(B_WCANCEL, tx, ty)) || ms - settingsStartMs > 600000) { stopSettings(); beep(); }
      } else {
        if (tap && WiFi.status() == WL_CONNECTED && hit(B_WSET, tx, ty)) { startSettings(); beep(1700); }
        else if (tap && hit(B_TOG, tx, ty)) { startPortal(); beep(1700); }
        else if ((tap && hit(B_OK, tx, ty)) || shortPress || ms - lastInputMs > 30000) { screen = SCR_CLOCK; beep(); }
      }
      frameMs = 250;
      break;
    }
  }

  pomoUpdate(ms);                                                   // the Pomodoro timer runs on every screen

  // every new second is drawn on time. Frames are drawn at full speed, then the processor
  // waits at 80 MHz while the clock face is idle
  static int lastSec = -1;
  if (tOk && t.tm_sec != lastSec) { lastSec = t.tm_sec; if (screen == SCR_CLOCK) redraw = true; }
  musicService();
  uint32_t idleMhz = screen == SCR_CLOCK && !ringing && frameMs != 0 && !portal && !settingsOn && !musicUsesRing(musicKind) ? 80 : 240;
  if (wakeWord && wakeAvailable) idleMhz = 240;                                      // the wake word cannot keep up at 80 MHz
  cpuSpeed(idleMhz);

  // ---- draw ----
  static uint32_t lastFrame = 0;
  static Screen lastScreen = SCR_RING;
  if (screenOff && !redraw) {}                                       // nothing to draw on a dark screen
  else if (redraw || screen != lastScreen || frameMs == 0 || ms / frameMs != lastFrame / frameMs) {   // on the beat, so blinks stay even
    if (fpsLog) fpsGapMax = max(fpsGapMax, ms - lastFrame);
    lastFrame = ms; lastScreen = screen;
    cpuSpeed(240);
    uint32_t drawUs = micros();
    if (screen == SCR_CLOCK) {
      if (night && ms > boostUntilMs) drawClockSleep(tOk ? &t : nullptr);
      else if (themeIdx == THEME_PIXEL) drawClockPixel(tOk ? &t : nullptr, ms);
      else if (themeIdx == THEME_WORDS) drawClockWords(tOk ? &t : nullptr, ms);
      else if (themeIdx == THEME_WORLD) drawClockWorld(tOk ? &t : nullptr, ms);
      else if (themeIdx == THEME_BLOCK) drawClockBlock(tOk ? &t : nullptr, golden, ms);
      else if (themeIdx == THEME_ODO) drawClockOdometer(tOk ? &t : nullptr, ms);
      else if (themeIdx == THEME_POMO) drawClockPomodoro(tOk ? &t : nullptr, ms);
      else if (themeIdx == THEME_LAUNCH) drawClockLaunch(tOk ? &t : nullptr, ms);
      else if (themeIdx == THEME_FLIP) drawClockFlip(tOk ? &t : nullptr, ms);
      else if (themeIdx == THEME_NIXIE) drawClockNixie(tOk ? &t : nullptr, ms);
      else if (themeIdx != THEME_SKY) drawClockDark(tOk ? &t : nullptr, night, ms);
      else                  drawClock(tOk ? &t : nullptr, night, golden, ms);
      if (musicKind >= 0 && !(night && ms > boostUntilMs)) drawMusicBar();   // not on the dark night face
    }
    else if (screen == SCR_SET)  drawSet();
    else if (screen == SCR_CAL)  drawCal(ms);
    else if (screen == SCR_WIFI) drawWifi();
    else if (screen == SCR_SPLASH) drawSplash(ms);
    else if (screen == SCR_ANSWER) drawAnswer();
    else if (screen == SCR_MORE) drawMore();
    else if (screen == SCR_MUSIC) drawMusic();
    else if (screen == SCR_REMIND) drawRemind(ms);
    else                         drawRing(tOk ? &t : nullptr, ms);
    uint32_t pushUs = micros();
    fb.pushSprite(0, 0);
    cpuSpeed(idleMhz);
    if (fpsLog) {                                                   // serial "fps": how long frames take
      fpsDraw += pushUs - drawUs; fpsPush += micros() - pushUs; fpsN++;
      if (ms - fpsMs >= 1000) {
        Serial.printf("fps: %u frames, draw %u ms, push %u ms, longest gap %u ms, zoom %.2f phase %d\n", fpsN,
                      fpsDraw / max((uint32_t)1, fpsN) / 1000, fpsPush / max((uint32_t)1, fpsN) / 1000, fpsGapMax, pj.zoom, pj.phase);
        fpsN = fpsDraw = fpsPush = fpsGapMax = 0; fpsMs = ms;
      }
    }
  }

  delay(5);
}
