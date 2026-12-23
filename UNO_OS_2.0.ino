/*
 =====================================================================
  UNO OS 2.0  -  smartwatch-style OS for Arduino Uno R3
  Hardware : 16x2 I2C LCD (0x27), SSD1306 128x64 I2C OLED (0x3C),
             joystick + SW, buttons A/B, touch pad, pot, LDR, DHT11,
             HC-SR04, RGB LED (common anode), passive buzzer
  Libraries: NONE needed - I2C, LCD, OLED, DHT11 and buzzer drivers are
             all built in (LCD backpack address: 0x27, see LCD_ADDR)

  MAIN MENU (2x2 tiles):  Settings | Modules | Games | Random
     Settings : Time, Temp Format, Click Sound, Display Power
     Modules  : RGB Lighting, Radar, Light Meter, Sound Mixer
     Games    : LCD Games (Space Run, Jumper, Catcher)
                OLED Games (Maze Runner, Survivor, Street Uno, X-Wing,
                            Pong Solo, Zombie Escape)

  WIRING (unchanged from the previous firmware)
     D2 joystick SW | D3 button A | D4 button B | D5 HC-SR04 TRIG | D6 ECHO
     D7 DHT11 | D8 touch pad | D9/D10/D11 RGB R/G/B (common anode) | D12 buzzer
     A0/A1 joystick X/Y | A2 pot | A3 LDR | A4/A5 SDA/SCL (LCD + OLED)

  CONTROLS
     Joystick ........ move highlight / change values
     A, SW, TAP ...... select / open            (TAP = touch pad, once)
     B, DOUBLE-TAP ... back one level (like Android Back)
     HOLD TOUCH 2 s .. jump to the main menu from anywhere
     In a game: double-tap / hold A+B / hold SW 1 s all leave the game
     The touch pad is a single sensor, so gestures are: tap, double-tap, hold.

  BUILD NOTE: this firmware is tuned to fit the Uno's flash.  If your IDE says
  "Sketch too big", clear another bit in GAMES_ENABLED below - disabled games
  are removed from the menus automatically.
 =====================================================================
*/

// ---- games compiled in (bit = game id) -------------------------------
//  All 11 are included.  Flash is nearly full (about 99%): if your IDE ever says
//  "Sketch too big", clear a bit below and that game disappears from the menus.
//  Approximate flash each game costs:  Maze 2.0 KB, Street Uno 1.9 KB,
//  X-Wing 1.8 KB, Pong 1.0 KB, Catcher 0.6 KB.
//    bit:  0 Space Run, 1 Jumper, 2 Random, 3 Catcher, 4 Maze, 5 Survivor,
//          6 Street Uno, 7 X-Wing, 8 Pong, 9 Zombie, 10 Radar
//  0x7FF = everything   |   0x7EF = everything except Maze Runner

// ---- size tuning: this firmware uses ~99% of the Uno's flash.  These per-file
//      optimizer switches (Arduino AVR core 1.8.x / avr-gcc 7.3) trade a little
//      speed for ~1.5 KB of flash.  They change no behaviour.
#pragma GCC optimize ("no-inline-functions")
#pragma GCC optimize ("no-tree-forwprop")
#pragma GCC optimize ("no-reorder-blocks")
#pragma GCC optimize ("no-tree-loop-optimize")
#pragma GCC optimize ("no-strict-aliasing")
#pragma GCC optimize ("no-tree-coalesce-vars")
#pragma GCC optimize ("no-tree-reassoc")
#pragma GCC optimize ("no-tree-tail-merge")
#pragma GCC optimize ("no-optimize-sibling-calls")
#pragma GCC optimize ("no-partial-inlining")
#pragma GCC optimize ("no-tree-sink")
#pragma GCC optimize ("no-move-loop-invariants")
#pragma GCC optimize ("no-gcse")
#pragma GCC optimize ("no-tree-loop-im")
#pragma GCC optimize ("no-tree-dominator-opts")
#pragma GCC optimize ("no-rerun-cse-after-loop")

#ifndef GAMES_ENABLED
#define GAMES_ENABLED 0x7FF
#endif
#define ON(id) ((GAMES_ENABLED >> (id)) & 1)

// ---- game ids ----
#define G_SPACE  0
#define G_JUMPER 1
#define G_RANDOM 2
#define G_CATCH  3
#define G_MAZE   4
#define G_SURV   5
#define G_FIGHT  6
#define G_XWING  7
#define G_PONG   8
#define G_ZOMB   9
#define G_RADAR  10
#define IS_OLED_GAME(id) ((id) > G_CATCH)

// ---- pins ----
#define TRIG_PIN   5          // PD5
#define ECHO_PIN   6          // PD6
#define DHT_BIT    7          // PD7
#define PIN_VRX    A0
#define PIN_VRY    A1
#define PIN_POT    A2
#define PIN_LIGHT  A3
#define BUZZER_PIN 12         // PB4 (Timer2 driven, see tone())
// SW=D2 A=D3 B=D4 (PORTD, pull-ups)   TOUCH=D8 (PINB0)   RGB=D9,D10,D11

#define K_SW 1
#define K_A  2
#define K_B  4
#define K_T  8


// ==========================================
// BUILT-IN DRIVERS : TWI (I2C), text output, HD44780-over-PCF8574 LCD
// ==========================================
void dly(uint16_t ms) { uint16_t t = (uint16_t)millis(); while ((uint16_t)((uint16_t)millis() - t) < ms) ; }
#define LCD_ADDR  0x27        // change to 0x3F if your LCD backpack uses that address
bool twiWait() { uint16_t n = 60000; while (!(TWCR & _BV(TWINT))) if (!--n) return false; return true; }
void twiInit() {
  // a module can be left holding SDA low after a reset/upload: clock SCL until it lets go
  PORTC &= ~0x30; DDRC &= ~0x30;
  for (uint8_t i = 0; i < 9; i++) { DDRC |= 0x20; delayMicroseconds(6); DDRC &= ~0x20; delayMicroseconds(6); }
  PORTC |= 0x30; TWSR = 0; TWBR = 72; TWCR = _BV(TWEN);
}
void twiSpeed(bool fast) { TWBR = fast ? 12 : 72; }          // 400 kHz (OLED) / 100 kHz (LCD)
void twiStop() { TWCR = _BV(TWINT) | _BV(TWSTO) | _BV(TWEN); uint16_t n = 20000; while ((TWCR & _BV(TWSTO)) && --n) ; }
bool twiStart(uint8_t addr) {                                 // true when the device ACKs
  uint16_t n = 20000; while ((TWCR & _BV(TWSTO)) && --n) ;
  TWCR = _BV(TWINT) | _BV(TWSTA) | _BV(TWEN);
  bool ok = twiWait();
  if (ok) { TWDR = addr << 1; TWCR = _BV(TWINT) | _BV(TWEN); ok = twiWait() && (TWSR & 0xF8) == 0x18; }
  if (!ok) { twiStop(); }
  return ok;
}
void twiPut(uint8_t b) { TWDR = b; TWCR = _BV(TWINT) | _BV(TWEN); twiWait(); }

// minimal text output (replaces Arduino's Print: smaller, same print() calls)
struct Out {
  virtual size_t write(uint8_t c) = 0;
  __attribute__((noinline)) void unum(uint16_t v) { char b[5]; uint8_t n = 0; do { b[n++] = '0' + v % 10; v /= 10; } while (v); while (n) write(b[--n]); }
  __attribute__((noinline)) void snum(int16_t v) { if (v < 0) { write('-'); v = -v; } unum(v); }
  void print(char c) { write(c); }
  __attribute__((noinline)) void print(const char* s) { while (*s) write(*s++); }
  __attribute__((noinline)) void print(const __FlashStringHelper* f) { PGM_P p = (PGM_P)f; char c; while ((c = pgm_read_byte(p++))) write(c); }
  void print(unsigned char v) { unum(v); }
  void print(int v) { snum(v); }
  void print(unsigned v) { unum(v); }
};

#define SSD1306_BLACK 0
#define SSD1306_WHITE 1
#define SSD1306_INVERSE 2
#define SSD1306_SWITCHCAPVCC 0x02
#define OLED_ADDR 0x3C

struct Lcd : Out {                                           // 16x2 HD44780 behind a PCF8574
  static uint8_t bl;
  static bool bad;                                           // set when an I2C error may have desynchronised the LCD
  static void pulse(uint8_t v) { twiPut(v); twiPut(v | 4); twiPut(v); }            // one E pulse
  static void nib(uint8_t v) {                               // one raw nibble (RS=0)
    twiSpeed(false);
    if (!twiStart(LCD_ADDR)) return;
    pulse(v | bl); twiStop();
  }
  static void send(uint8_t v, uint8_t rs) {
    twiSpeed(false);
    if (!twiStart(LCD_ADDR)) { bad = true; return; }         // no ACK: re-initialise the LCD soon
    pulse((v & 0xF0) | bl | rs);
    pulse((v << 4) | bl | rs);
    twiStop();
  }
  // Datasheet "initialise by instruction": works from ANY state, so it also heals a desynchronised LCD
  static void resync() {
    nib(0x30); dly(5); nib(0x30); dly(5); nib(0x30); dly(1); nib(0x20); dly(1);
    send(0x28, 0); send(0x0C, 0); send(0x06, 0); send(0x02, 0); dly(2);   // 4-bit/2-line, display on, entry mode, home
    bad = false;
  }
  static void init() { dly(50); resync(); clear(); }
  static void clear() { send(0x01, 0); dly(2); }
  static void setCursor(uint8_t c, uint8_t r) { send(0x80 | (c + (r ? 0x40 : 0)), 0); }
  static void backlight()   { bl = 8; send(0, 0); }
  static void noBacklight() { bl = 0; send(0, 0); }
  virtual size_t write(uint8_t c) { send(c, 1); return 1; }
};
uint8_t Lcd::bl = 8; bool Lcd::bad = false;
Lcd lcd;

// small shared helpers (the Arduino abs/min/max/constrain macros evaluate their arguments twice)
__attribute__((noinline)) int16_t iabs(int16_t v) { return v < 0 ? -v : v; }
__attribute__((noinline)) int16_t imin(int16_t a, int16_t b) { return a < b ? a : b; }
__attribute__((noinline)) int16_t imax(int16_t a, int16_t b) { return a > b ? a : b; }
__attribute__((noinline)) int16_t clampi(int16_t v, int16_t lo, int16_t hi) { return v < lo ? lo : (v > hi ? hi : v); }

// ==========================================
// OledLite : compact SSD1306 128x64 I2C driver (no Adafruit libs)
// ==========================================
const uint8_t font5x7[][5] PROGMEM = {
  {0x00, 0x00, 0x00, 0x00, 0x00},
  {0x00, 0x00, 0x5F, 0x00, 0x00},
  {0x00, 0x07, 0x00, 0x07, 0x00},
  {0x14, 0x7F, 0x14, 0x7F, 0x14},
  {0x24, 0x2A, 0x7F, 0x2A, 0x12},
  {0x23, 0x13, 0x08, 0x64, 0x62},
  {0x36, 0x49, 0x56, 0x20, 0x50},
  {0x00, 0x08, 0x07, 0x03, 0x00},
  {0x00, 0x1C, 0x22, 0x41, 0x00},
  {0x00, 0x41, 0x22, 0x1C, 0x00},
  {0x2A, 0x1C, 0x7F, 0x1C, 0x2A},
  {0x08, 0x08, 0x3E, 0x08, 0x08},
  {0x00, 0x80, 0x70, 0x30, 0x00},
  {0x08, 0x08, 0x08, 0x08, 0x08},
  {0x00, 0x00, 0x60, 0x60, 0x00},
  {0x20, 0x10, 0x08, 0x04, 0x02},
  {0x3E, 0x51, 0x49, 0x45, 0x3E},
  {0x00, 0x42, 0x7F, 0x40, 0x00},
  {0x72, 0x49, 0x49, 0x49, 0x46},
  {0x21, 0x41, 0x49, 0x4D, 0x33},
  {0x18, 0x14, 0x12, 0x7F, 0x10},
  {0x27, 0x45, 0x45, 0x45, 0x39},
  {0x3C, 0x4A, 0x49, 0x49, 0x31},
  {0x41, 0x21, 0x11, 0x09, 0x07},
  {0x36, 0x49, 0x49, 0x49, 0x36},
  {0x46, 0x49, 0x49, 0x29, 0x1E},
  {0x00, 0x00, 0x14, 0x00, 0x00},
  {0x00, 0x40, 0x34, 0x00, 0x00},
  {0x00, 0x08, 0x14, 0x22, 0x41},
  {0x14, 0x14, 0x14, 0x14, 0x14},
  {0x00, 0x41, 0x22, 0x14, 0x08},
  {0x02, 0x01, 0x59, 0x09, 0x06},
  {0x3E, 0x41, 0x5D, 0x59, 0x4E},
  {0x7C, 0x12, 0x11, 0x12, 0x7C},
  {0x7F, 0x49, 0x49, 0x49, 0x36},
  {0x3E, 0x41, 0x41, 0x41, 0x22},
  {0x7F, 0x41, 0x41, 0x41, 0x3E},
  {0x7F, 0x49, 0x49, 0x49, 0x41},
  {0x7F, 0x09, 0x09, 0x09, 0x01},
  {0x3E, 0x41, 0x41, 0x51, 0x73},
  {0x7F, 0x08, 0x08, 0x08, 0x7F},
  {0x00, 0x41, 0x7F, 0x41, 0x00},
  {0x20, 0x40, 0x41, 0x3F, 0x01},
  {0x7F, 0x08, 0x14, 0x22, 0x41},
  {0x7F, 0x40, 0x40, 0x40, 0x40},
  {0x7F, 0x02, 0x1C, 0x02, 0x7F},
  {0x7F, 0x04, 0x08, 0x10, 0x7F},
  {0x3E, 0x41, 0x41, 0x41, 0x3E},
  {0x7F, 0x09, 0x09, 0x09, 0x06},
  {0x3E, 0x41, 0x51, 0x21, 0x5E},
  {0x7F, 0x09, 0x19, 0x29, 0x46},
  {0x26, 0x49, 0x49, 0x49, 0x32},
  {0x03, 0x01, 0x7F, 0x01, 0x03},
  {0x3F, 0x40, 0x40, 0x40, 0x3F},
  {0x1F, 0x20, 0x40, 0x20, 0x1F},
  {0x3F, 0x40, 0x38, 0x40, 0x3F},
  {0x63, 0x14, 0x08, 0x14, 0x63},
  {0x03, 0x04, 0x78, 0x04, 0x03},
  {0x61, 0x59, 0x49, 0x4D, 0x43},
  {0x00, 0x7F, 0x41, 0x41, 0x41},
  {0x02, 0x04, 0x08, 0x10, 0x20},
  {0x00, 0x41, 0x41, 0x41, 0x7F},
  {0x04, 0x02, 0x01, 0x02, 0x04},
  {0x40, 0x40, 0x40, 0x40, 0x40},
  {0x00, 0x03, 0x07, 0x08, 0x00},
  {0x20, 0x54, 0x54, 0x78, 0x40},
  {0x7F, 0x28, 0x44, 0x44, 0x38},
  {0x38, 0x44, 0x44, 0x44, 0x28},
  {0x38, 0x44, 0x44, 0x28, 0x7F},
  {0x38, 0x54, 0x54, 0x54, 0x18},
  {0x00, 0x08, 0x7E, 0x09, 0x02},
  {0x18, 0xA4, 0xA4, 0x9C, 0x78},
  {0x7F, 0x08, 0x04, 0x04, 0x78},
  {0x00, 0x44, 0x7D, 0x40, 0x00},
  {0x20, 0x40, 0x40, 0x3D, 0x00},
  {0x7F, 0x10, 0x28, 0x44, 0x00},
  {0x00, 0x41, 0x7F, 0x40, 0x00},
  {0x7C, 0x04, 0x78, 0x04, 0x78},
  {0x7C, 0x08, 0x04, 0x04, 0x78},
  {0x38, 0x44, 0x44, 0x44, 0x38},
  {0xFC, 0x18, 0x24, 0x24, 0x18},
  {0x18, 0x24, 0x24, 0x18, 0xFC},
  {0x7C, 0x08, 0x04, 0x04, 0x08},
  {0x48, 0x54, 0x54, 0x54, 0x24},
  {0x04, 0x04, 0x3F, 0x44, 0x24},
  {0x3C, 0x40, 0x40, 0x20, 0x7C},
  {0x1C, 0x20, 0x40, 0x20, 0x1C},
  {0x3C, 0x40, 0x30, 0x40, 0x3C},
  {0x44, 0x28, 0x10, 0x28, 0x44},
  {0x4C, 0x90, 0x90, 0x90, 0x7C},
  {0x44, 0x64, 0x54, 0x4C, 0x44}
};

const uint8_t oledInitSeq[] PROGMEM = {
  0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40, 0x8D, 0x14, 0x20, 0x00,
  0xA1, 0xC8, 0xDA, 0x12, 0x81, 0xCF, 0xD9, 0xF1, 0xDB, 0x40, 0xA4, 0xA6, 0x2E, 0xAF
};

class OledLite : public Out {
 public:
  static uint8_t buf[1024];
  static int16_t cx, cy;
  static uint8_t tsize, fg, present;

  static void cmd(uint8_t c) {
    twiSpeed(true);
    if (!twiStart(OLED_ADDR)) return;
    twiPut(0x00); twiPut(c); twiStop();
  }
  static bool begin(uint8_t, uint8_t) {
    twiSpeed(true);
    present = twiStart(OLED_ADDR);
    if (!present) return false;
    twiPut(0x00);
    for (uint8_t i = 0; i < sizeof(oledInitSeq); i++) twiPut(pgm_read_byte(&oledInitSeq[i]));
    twiStop();
    return true;
  }
  static void display() {                                        // whole frame in one burst
    if (!present) return;
    twiSpeed(true);
    if (!twiStart(OLED_ADDR)) return;
    twiPut(0x00); twiPut(0x21); twiPut(0); twiPut(127); twiPut(0x22); twiPut(0); twiPut(7);
    twiStop();
    if (!twiStart(OLED_ADDR)) return;
    twiPut(0x40);
    for (uint16_t i = 0; i < 1024; i++) twiPut(buf[i]);
    twiStop();
  }
  static void clearDisplay() { memset(buf, 0, 1024); }
  static void power(bool on) { cmd(on ? 0xAF : 0xAE); }
  static void setTextSize(uint8_t s) { tsize = s; }
  static void setTextColor(uint8_t c) { fg = c; }
  static void setCursor(int16_t x, int16_t y) { cx = x; cy = y; }

  static bool getPixel(uint8_t x, uint8_t y) { return buf[x + (y >> 3) * 128] & (1 << (y & 7)); }
  __attribute__((noinline)) static void drawPixel(int16_t x, int16_t y, uint8_t c) {
    if ((uint16_t)x >= 128 || (uint16_t)y >= 64) return;
    uint8_t *p = &buf[x + (y >> 3) * 128]; uint8_t m = 1 << (y & 7);
    if (c == SSD1306_WHITE) *p |= m; else if (c == SSD1306_BLACK) *p &= ~m; else *p ^= m;
  }
  __attribute__((noinline)) static void drawFastHLine(int16_t x, int16_t y, int16_t w, uint8_t c) { for (int16_t i = 0; i < w; i++) drawPixel(x + i, y, c); }
  __attribute__((noinline)) static void drawFastVLine(int16_t x, int16_t y, int16_t h, uint8_t c) { for (int16_t i = 0; i < h; i++) drawPixel(x, y + i, c); }
  __attribute__((noinline)) static void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t c) { for (int16_t j = 0; j < h; j++) drawFastHLine(x, y + j, w, c); }
  static void drawRect(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t c) {
    drawFastHLine(x, y, w, c); drawFastHLine(x, y + h - 1, w, c);
    drawFastVLine(x, y, h, c); drawFastVLine(x + w - 1, y, h, c);
  }
  __attribute__((noinline)) static void drawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint8_t c) {
    int16_t dx = iabs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int16_t dy = -iabs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int16_t err = dx + dy;
    for (;;) {
      drawPixel(x0, y0, c);
      if (x0 == x1 && y0 == y1) break;
      int16_t e2 = err << 1;
      if (e2 >= dy) { err += dy; x0 += sx; }
      if (e2 <= dx) { err += dx; y0 += sy; }
    }
  }
  static void drawTriangle(int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, uint8_t c) {
    drawLine(x0, y0, x1, y1, c); drawLine(x1, y1, x2, y2, c); drawLine(x2, y2, x0, y0, c);
  }
  __attribute__((noinline)) static void circ(int16_t x0, int16_t y0, int16_t r, uint8_t c, bool fill) {
    int16_t x = 0, y = r, d = 1 - r;
    while (x <= y) {
      for (uint8_t q = 0; q < 8; q++) {
        int16_t a = (q & 4) ? y : x, b = (q & 4) ? x : y;
        if (!fill) drawPixel(x0 + ((q & 1) ? -a : a), y0 + ((q & 2) ? -b : b), c);
        else if (!(q & 1)) drawFastHLine(x0 - a, y0 + ((q & 2) ? -b : b), 2 * a + 1, c);
      }
      if (d < 0) d += 2 * x + 3; else { d += 2 * (x - y) + 5; y--; }
      x++;
    }
  }
  static void drawCircle(int16_t x, int16_t y, int16_t r, uint8_t c) { circ(x, y, r, c, false); }
  static void fillCircle(int16_t x, int16_t y, int16_t r, uint8_t c) { circ(x, y, r, c, true); }
  // row-major 1-bpp bitmap in PROGMEM (same as Adafruit drawBitmap)
  __attribute__((noinline)) static void drawBitmap(int16_t x, int16_t y, const uint8_t *bm, int16_t w, int16_t h, uint8_t c) {
    int16_t bw = (w + 7) >> 3;
    for (int16_t j = 0; j < h; j++)
      for (int16_t i = 0; i < w; i++)
        if (pgm_read_byte(&bm[j * bw + (i >> 3)]) & (0x80 >> (i & 7))) drawPixel(x + i, y + j, c);
  }
  __attribute__((noinline)) static void glyph(int16_t x, int16_t y, uint8_t ch) {
    if (ch < 32 || ch > 122) ch = '?';
    for (uint8_t i = 0; i < 6; i++) {
      uint8_t line = (i < 5) ? pgm_read_byte(&font5x7[ch - 32][i]) : 0;
      for (uint8_t j = 0; j < 8; j++, line >>= 1)
        if (line & 1) {
          if (tsize == 1) drawPixel(x + i, y + j, fg);
          else fillRect(x + i * tsize, y + j * tsize, tsize, tsize, fg);
        }
    }
  }
  virtual size_t write(uint8_t ch) {
    if (ch == '\n') { cx = 0; cy += 8 * tsize; }
    else if (ch != '\r') {
      if (cx + 6 * tsize > 128) { cx = 0; cy += 8 * tsize; }
      glyph(cx, cy, ch); cx += 6 * tsize;
    }
    return 1;
  }
};
uint8_t OledLite::buf[1024]; int16_t OledLite::cx, OledLite::cy; uint8_t OledLite::tsize = 1, OledLite::fg = 1, OledLite::present;
OledLite display;


// ---- LCD custom characters (status line) ----
const byte charAM[8]     PROGMEM = { B11111, B00101, B11111, B00000, B10001, B11011, B10101, B10001 };
const byte charPM[8]     PROGMEM = { B11111, B00101, B00111, B00000, B10001, B11011, B10101, B10001 };
const byte charTemp[8]   PROGMEM = { B00100, B00100, B00100, B00100, B01010, B10001, B10001, B01110 };
const byte charDegC[8]   PROGMEM = { B11000, B11000, B00011, B00100, B01000, B01000, B00100, B00011 };
const byte charDegF[8]   PROGMEM = { B11000, B11000, B00000, B01110, B01000, B01110, B01000, B01000 };
const byte charHum[8]    PROGMEM = { B00100, B01010, B10001, B10001, B11111, B10001, B01110, B00000 };
const byte char24Icon[8] PROGMEM = { B01010, B11111, B10001, B10101, B10111, B10001, B11111, B01010 };
const byte charSS[8]     PROGMEM = { B00010, B00101, B01000, B10011, B10011, B01000, B00101, B10010 };

// ==========================================
// SYSTEM STATE
// ==========================================
bool gNoClock = false;                        // a game is showing its own text on LCD line 1
bool buttonClickSound = false, isFahrenheit = false, is24HourMode = false;
bool lcdBacklightOn = true, oledScreenOn = true;

uint8_t clkH = 12, clkM = 0, clkS = 0;       // software clock, 24 h internally
uint16_t clkMs = 0;
int8_t  tempC = 0; uint8_t humPct = 0;
uint16_t dhtMs = 0;

uint8_t rVal = 0, gVal = 0, bVal = 0;        // RGB tuning
bool ledOff = true;

// 12/24 h helpers
uint8_t hourDisp() { return is24HourMode ? clkH : (clkH % 12 ? clkH % 12 : 12); }
uint8_t hourDisp12() { return clkH % 12 ? clkH % 12 : 12; }
bool    clkPM()    { return clkH >= 12; }
uint8_t tempDisp() { return isFahrenheit ? (uint8_t)(tempC * 9 / 5 + 32) : (uint8_t)tempC; }

void print2digit(int n) { if (n < 10) display.print('0'); display.print(n); }
void oledEnd() { display.display(); }
void oledBegin() { display.clearDisplay(); display.setTextSize(1); display.setTextColor(SSD1306_WHITE); }
__attribute__((noinline)) void T(int16_t x, int16_t y, const __FlashStringHelper* s) { display.setCursor(x, y); display.print(s); }
__attribute__((noinline)) void LT(uint8_t c, uint8_t r, const __FlashStringHelper* s) { lcd.setCursor(c, r); lcd.print(s); }
__attribute__((noinline)) void LW(uint8_t c, uint8_t r, uint8_t ch) { lcd.setCursor(c, r); lcd.write(ch); }
__attribute__((noinline)) void TI(int16_t x, int16_t y, uint16_t v) { display.setCursor(x, y); display.print(v); }
__attribute__((noinline)) void TC(int16_t x, int16_t y, char c) { display.setCursor(x, y); display.print(c); }
void T2(int16_t x, int16_t y, const __FlashStringHelper* s) { display.setTextSize(2); T(x, y, s); display.setTextSize(1); }

// ---- Minimal DHT11 reader (integer only) ----
bool dhtRead(uint8_t &hum, int8_t &temp) {            // call 20 ms after dhtStart()
  uint8_t d[5] = {0, 0, 0, 0, 0};
  noInterrupts();
  PORTD |= _BV(DHT_BIT); delayMicroseconds(40);
  DDRD &= ~_BV(DHT_BIT);                              // input, pull-up stays on
  bool ok = pulseIn(DHT_BIT, HIGH, 200) > 0;
  for (uint8_t i = 0; ok && i < 40; i++) {
    uint16_t w = pulseIn(DHT_BIT, HIGH, 200);
    if (!w) { ok = false; break; }
    d[i >> 3] <<= 1;
    if (w > 40) d[i >> 3] |= 1;
  }
  interrupts();
  if (!ok || (uint8_t)(d[0] + d[1] + d[2] + d[3]) != d[4]) return false;
  hum = d[0]; temp = d[2];
  return true;
}

void clockTick() {
  while ((uint16_t)((uint16_t)millis() - clkMs) >= 1000) {
    clkMs += 1000;
    if (++clkS >= 60) { clkS = 0; if (++clkM >= 60) { clkM = 0; if (++clkH >= 24) clkH = 0; } }
  }
}

uint8_t dhtPhase = 0;
void dhtTick() {
  uint16_t now = (uint16_t)millis();
  if (!dhtPhase) {
    if ((uint16_t)(now - dhtMs) >= 2000) { DDRD |= _BV(DHT_BIT); PORTD &= ~_BV(DHT_BIT); dhtMs = now; dhtPhase = 1; }   // start signal
  } else if ((uint16_t)(now - dhtMs) >= 20) {
    uint8_t h; int8_t t;
    if (dhtRead(h, t)) { humPct = h; tempC = t; }
    dhtPhase = 0; dhtMs = (uint16_t)millis();
  }
}

// ---- buzzer on D12 (PB4): software tone generator driven by Timer2's overflow interrupt (31 kHz).
//      Timer2's hardware PWM is left alone, so the blue LED channel never glitches when a sound plays.
volatile uint16_t tStep, tPhase, tMs; volatile uint8_t tSub; volatile bool tForever;
ISR(TIMER2_OVF_vect) {
  uint16_t p = tPhase, n = p + tStep;
  tPhase = n;
  if ((p ^ n) & 0x8000) PINB = _BV(4);                     // toggle the buzzer pin
  if (++tSub >= 31) {                                      // ~1 ms
    tSub = 0;
    if (!tForever && tMs && !--tMs) { TIMSK2 = 0; PORTB &= ~_BV(4); }
  }
}
void noTone(uint8_t) { TIMSK2 = 0; PORTB &= ~_BV(4); }
void tone(uint8_t, unsigned int f, unsigned long d) {
  if (!f) return;
  TIMSK2 = 0;
  tStep = (f << 1) + (f >> 4) + (f >> 5);                  // f * 65536 / 31372
  tPhase = 0; tSub = 0; tMs = d > 60000 ? 60000 : d; tForever = (d == 0);
  TIMSK2 = _BV(TOIE2);
}
void beep(uint16_t f, uint16_t d) { tone(BUZZER_PIN, f, d); }
// sound effects table: snd(B_<Hz>_<ms>)  - one byte per call site instead of two 16-bit constants
enum : uint8_t { B_100_100, B_130_600, B_130_700, B_140_80, B_180_400, B_200_300, B_200_400, B_200_500, B_220_60, B_250_30, B_250_150, B_250_200, B_250_400, B_300_60, B_400_100, B_400_200, B_440_15, B_500_15, B_500_20, B_600_30, B_600_100, B_750_30, B_800_15, B_800_20, B_800_50, B_850_40, B_900_10, B_900_40, B_900_60, B_900_100, B_1000_60, B_1000_80, B_1000_250, B_1100_15, B_1100_150, B_1200_15, B_1200_30, B_1200_40, B_1200_80, B_1319_120, B_1500_15, B_1500_100, B_1500_150, B_1500_200, B_1600_12, B_1600_40, B_1700_140, B_1800_80, B_2000_150 };
const uint16_t SND[][2] PROGMEM = { {100, 100}, {130, 600}, {130, 700}, {140, 80}, {180, 400}, {200, 300}, {200, 400}, {200, 500}, {220, 60}, {250, 30}, {250, 150}, {250, 200}, {250, 400}, {300, 60}, {400, 100}, {400, 200}, {440, 15}, {500, 15}, {500, 20}, {600, 30}, {600, 100}, {750, 30}, {800, 15}, {800, 20}, {800, 50}, {850, 40}, {900, 10}, {900, 40}, {900, 60}, {900, 100}, {1000, 60}, {1000, 80}, {1000, 250}, {1100, 15}, {1100, 150}, {1200, 15}, {1200, 30}, {1200, 40}, {1200, 80}, {1319, 120}, {1500, 15}, {1500, 100}, {1500, 150}, {1500, 200}, {1600, 12}, {1600, 40}, {1700, 140}, {1800, 80}, {2000, 150} };
void snd(uint8_t i) { tone(BUZZER_PIN, pgm_read_word(&SND[i][0]), pgm_read_word(&SND[i][1])); }


// ---- RGB LED (common anode).  D11 (blue) shares Timer2 with the buzzer:
//      while a tone plays blue is held static so the tone is never disturbed ----
bool rdOn = false; uint8_t rdR, rdG, rdB;                    // colour requested by the Radar module (used while the LED is "off")
void turnOffRGB() {
  TCCR1A &= ~(_BV(COM1A1) | _BV(COM1B1)); TCCR2A &= ~_BV(COM2A1);   // PWM off
  PORTB |= 0x0E;                                                     // all pins high = LED off
}
void applyRGB() {
  uint8_t r = rVal, g = gVal, b = bVal;
  if (ledOff) { if (!rdOn) { turnOffRGB(); return; } r = rdR; g = rdG; b = rdB; }
  TCCR1A |= _BV(COM1A1) | _BV(COM1B1); TCCR2A |= _BV(COM2A1);
  OCR1A = 255 - r; OCR1B = 255 - g; OCR2A = 255 - b;
}

// ---- input: keys, joystick, touch gestures ----
uint8_t  gKeys = 0, gPress = 0;
bool     gExit = false, gSwTap = false, gHold = false;   // gHold: a game deferred its input to its next frame
uint16_t gAbT = 0; uint8_t gSwDown = 0;

void pollKeys() {
  static uint16_t tp;
  uint16_t now = millis();
  gSwTap = false;
  if (now - tp < 8) return;                              // 8 ms sample = debounce
  tp = now;
  uint8_t k = ((~PIND >> 2) & 7) | ((PINB & 1) << 3);
  gPress |= k & ~gKeys;                                   // presses stay latched until a game frame consumes them
  gKeys = k;
  // hold SW (or A+B) for 1 s = exit; a short SW press = "tap" (used by Maze)
  if ((k & K_SW) || (k & (K_A | K_B)) == (K_A | K_B)) {
    if (!gAbT) gAbT = now | 1;
    else if (now - gAbT > 1000) gExit = true;
  } else {
    if (gAbT && gSwDown && now - gAbT < 600) gSwTap = true;
    gAbT = 0;
  }
  gSwDown = k & K_SW;
}

int8_t joyAxis(uint8_t pin, int8_t &st) {
  int v = analogRead(pin);
  if (st < 0) { if (v > 420) st = 0; }
  else if (st > 0) { if (v < 600) st = 0; }
  else st = v < 350 ? -1 : (v > 650 ? 1 : 0);
  return st;
}
int8_t jxs, jys;
int8_t joyX() { return joyAxis(PIN_VRX, jxs); }
int8_t joyY() { return joyAxis(PIN_VRY, jys); }
void lcdW(uint8_t c) { lcd.write(c); }
inline uint16_t t16() { return (uint16_t)millis(); }
bool tickEvery(uint16_t &t, uint16_t ms) {
  if ((uint16_t)(t16() - t) >= ms) { t = t16(); return true; }
  return false;
}
// tiny 16-bit PRNG (replaces Arduino random(): smaller and faster)
uint16_t rngS = 0xACE1;
uint16_t rnd(uint16_t lo, uint16_t hi) {
  rngS ^= rngS << 7; rngS ^= rngS >> 9; rngS ^= rngS << 8;
  return lo + rngS % (hi - lo);
}
void oledBegin();
void T(int16_t x, int16_t y, const __FlashStringHelper* s);
void LT(uint8_t c, uint8_t r, const __FlashStringHelper* s);
void T2(int16_t x, int16_t y, const __FlashStringHelper* s);
void TI(int16_t x, int16_t y, uint16_t v);
void TC(int16_t x, int16_t y, char c);
void LW(uint8_t c, uint8_t r, uint8_t ch);

// Touch pad gestures:  TAP (single), DOUBLE (two taps < 320 ms apart), HOME (hold 2 s)
bool evTap, evDouble, evHome;
void touchUpdate() {
  static uint8_t st; static uint16_t t;
  uint16_t now = millis(); bool d = PINB & 1;
  evTap = evDouble = evHome = false;
  switch (st) {
    case 0: if (d) { st = 1; t = now; } break;
    case 1:
      if (!d) { if (now - t < 600) { st = 2; t = now; } else st = 0; }
      else if (now - t >= 2000) { evHome = true; st = 3; }
      break;
    case 2:
      if (d) { evDouble = true; st = 3; }
      else if (now - t > 320) { evTap = true; st = 0; }
      break;
    default: if (!d) st = 0;
  }
}

// ---- ultrasonic ----
int16_t getUltrasonicDistance() {
  PORTD &= ~_BV(TRIG_PIN); delayMicroseconds(2);
  PORTD |= _BV(TRIG_PIN);  delayMicroseconds(10);
  PORTD &= ~_BV(TRIG_PIN);
  uint16_t duration = pulseIn(ECHO_PIN, HIGH, 20000);
  if (duration == 0) return 300;
  return duration / 58;
}

void createCharFromProgmem(uint8_t slot, const byte* p) {
  lcd.send(0x40 | (slot << 3), 0);
  for (uint8_t i = 0; i < 8; i++) lcd.send(pgm_read_byte(p + i), 1);
}
void loadOsChars() {
  createCharFromProgmem(0, charAM);  createCharFromProgmem(1, charPM);
  createCharFromProgmem(2, charTemp); createCharFromProgmem(3, charDegC);
  createCharFromProgmem(4, charDegF); createCharFromProgmem(5, charHum);
  createCharFromProgmem(6, char24Icon);
}

void* gp;   // pointer to the game memory block (set in setup) - keeps struct access compact

// ##########################################################################
//                            G A M E S
// ##########################################################################
// strings used in several places are stored once
#define FS(p) ((const __FlashStringHelper*)(p))
const char FS_13[] PROGMEM = "A: Replay  B: Menu";
const char FS_0[] PROGMEM = "GAME OVER";
const char FS_1[] PROGMEM = "DICE ROLL";
const char FS_2[] PROGMEM = " A:again";
const char FS_3[] PROGMEM = "    ";
const char FS_4[] PROGMEM = "STP:";
const char FS_5[] PROGMEM = "YOU ";
const char FS_6[] PROGMEM = "BOT";
const char FS_7[] PROGMEM = "ART";
const char FS_8[] PROGMEM = "OFF";
const char FS_9[] PROGMEM = "  ";
const char FS_10[] PROGMEM = "> ";
const char FS_11[] PROGMEM = "ON";
const char FS_12[] PROGMEM = "cm";

// ---- LCD custom glyphs used by games (5x8) ----
const byte gl_heart[8]  PROGMEM = { 0, B01010, B11111, B11111, B01110, B00100, 0, 0 };
const byte gl_star[8]   PROGMEM = { B00100, B01110, B11111, B01110, B00100, 0, 0, 0 };
const byte gl_ground[8] PROGMEM = { 0, 0, 0, 0, 0, 0, 0, B11111 };

// ---- LCD line-2 text builder (OLED games) ----
char lcdBuf[17];
uint8_t lb = 0;
void lbStart() { lb = 0; }
void lbStr(const char* s) { while (*s && lb < 16) lcdBuf[lb++] = *s++; }
void lbStrP(const __FlashStringHelper* f) { PGM_P p = (PGM_P)f; char c; while ((c = pgm_read_byte(p++)) && lb < 16) lcdBuf[lb++] = c; }
void lbChr(char c) { if (lb < 16) lcdBuf[lb++] = c; }
void lbNum(int16_t v) { char t[7]; char* p = t + 6; *p = 0; bool neg = v < 0; uint16_t u = neg ? -v : v; do { *--p = '0' + u % 10; u /= 10; } while (u); if (neg) *--p = '-'; lbStr(p); }
char lcdPrev[17];
void lbEnd() {
  while (lb < 16) lcdBuf[lb++] = ' ';
  lcdBuf[16] = 0;
  uint8_t i = 0;
  while (i < 16 && lcdPrev[i] == lcdBuf[i]) i++;
  if (i == 16) return;                                   // unchanged: no I2C traffic
  for (i = 0; i < 17; i++) lcdPrev[i] = lcdBuf[i];
  lcd.setCursor(0, 1);
  lcd.print(lcdBuf);
}

// ---- draw one LCD custom glyph on the OLED (same "font" as the LCD) ----
void drawGlyph(int16_t x, int16_t y, const byte* g, uint8_t s) {
  for (uint8_t r = 0; r < 8; r++) {
    uint8_t b = pgm_read_byte(g + r);
    for (uint8_t c = 0; c < 5; c++)
      if (b & (0x10 >> c)) {
        if (s == 1) display.drawPixel(x + c, y + r, SSD1306_WHITE);
        else display.fillRect(x + c * s, y + r * s, s, s, SSD1306_WHITE);
      }
  }
}

// ---- OLED status panel for LCD games: clock + temp + humidity + option ----
void panelBegin(const __FlashStringHelper* name) {
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(2);
  display.setCursor(0, 0);
  uint8_t h = hourDisp();
  if (is24HourMode) print2digit(h); else { if (h < 10) display.print(' '); display.print(h); }
  display.print(':');
  print2digit(clkM);
  drawGlyph(64, 0, is24HourMode ? char24Icon : (clkPM() ? charPM : charAM), 2);
  display.setTextSize(1);
  drawGlyph(82, 0, charTemp, 1);
  display.setCursor(89, 0);
  print2digit(tempDisp());
  drawGlyph(102, 0, isFahrenheit ? charDegF : charDegC, 1);
  drawGlyph(82, 9, charHum, 1);
  display.setCursor(89, 9);
  print2digit(humPct);
  display.print('%');
  display.drawFastHLine(0, 18, 128, SSD1306_WHITE);
  drawGlyph(0, 22, charSS, 1);
  display.setCursor(9, 22);
  display.print(name);
}

void lcdOver(int16_t score, const __FlashStringHelper* hint) {
  lcd.clear();
  LT(3, 0, FS(FS_0));
  LT(0, 1, F("Score ")); lcd.print(score); lcd.print(hint);
}

void panelScore(const byte* gl, int16_t score, int16_t best, bool over) {
  if (over) { display.setTextSize(2); T(6, 34, FS(FS_0)); }
  else { drawGlyph(0, 34, gl, 2); display.setTextSize(2); TI(14, 34, score); }
  display.setTextSize(1);
  if (best >= 0) { T(80, 52, F("BEST ")); display.print(best); }
}

void gauge(uint8_t y, uint8_t pct) {
  if (pct > 100) pct = 100;
  display.drawRect(0, y, 128, 7, SSD1306_WHITE);
  display.fillRect(2, y + 2, (uint16_t)pct * 124 / 100, 3, SSD1306_WHITE);
}

struct SpaceRun {
  int16_t score; uint8_t lives, ship, lastShip, aCol, aRow, aType, boom, tenth;
  uint16_t speed; uint16_t t, pt; bool flame, over, dirty;
};

struct DinoRun {
  uint16_t obs, interval; int16_t score, best; uint8_t air;
  uint16_t t, tSpawn, tAnim, pt; bool frame, over, dirty;
};

struct Rand { uint8_t mode, val; uint16_t t, tEnd; bool dirty, tog; };
struct Catch {
  int8_t bx, ix; uint8_t iy, lives; int16_t score, best; uint16_t speed;
  uint16_t t, tMove, pt; bool over, dirty, has;
};
struct Radar { uint8_t h[8], ang; int8_t dir; bool pause; int16_t vel; uint16_t tMeas, tFrame, tBeep; };

struct Maze {
  uint8_t grid[69], stk[60], x, y, phase; int16_t steps; int8_t stars, hearts;
  uint16_t tMove, tOver; bool open, dirty;
};
struct SvEn  { int16_t x, y; uint16_t hp, mhp; uint8_t spd, size, type; bool on; };
struct SvBul {
  int16_t x, y, dx, dy; bool on;
  bool move() {                       // advance; false (and switched off) when it leaves the screen
    x += dx; y += dy;
    if (x < 0 || x > 1024 || y < 0 || y > 512) on = false;
    return on;
  }
};
struct Surv {
  uint8_t st, diff, upSel, hp, maxHp, level, pspeed, streak;
  int16_t px, py, shield, maxShield; uint16_t xp, xpNeed, dmg, spawnInt, fireInt, regenInt;
  SvEn en[4]; SvBul laser, boss[2];
  uint16_t tSpawn, tFire, tDmg, tRegen, tBoss, tFrame;
  bool bossFire, bossOn, wantMain, wantMini, joyLock;
};
struct Fight {
  uint8_t st, sel, p1c, pcc, p1hp, pchp, p1s, pcs; int16_t p1x, pcx;
  uint16_t p1t, pct, tAi, tFrame, tOver;
};
struct XWing {
  uint8_t st, msel, fired, lives, level, shotOn, bossDir, bossR, bossStep, speed; bool autoShoot, pocOn;
  int16_t px, py, shotX, shotY, bossY, bx[4], by[4]; uint16_t score;
  uint16_t tFrame, tLevel, tPoc, tPocWait, tShot, tOver;
};
struct Pong {
  uint8_t st; int8_t ps, os; int16_t py, oy, bx, by, bvx, bvy; uint16_t tFrame, tOver;
};
struct ZombE { int16_t x; uint8_t y, type, state, timer, dir; int8_t life; };
struct Zomb {
  uint8_t st, level, stage, ammo, dmg, meY, n, alive, flash; bool dir, walk, reload;
  int16_t cam, meX, camMax, worldLen; ZombE z[10]; uint16_t tFrame;
};

union GameMem { SpaceRun sr; DinoRun dr; Rand rn; Catch ct; Radar rd; Maze mz; Surv sv; Fight fg; XWing xw; Pong pg; Zomb zb; } G;


// ==========================================================================
//  GAME 1 :  S P A C E   R U N   (asteroid dodger)  - LCD
// ==========================================================================
const byte gl_ship[8] PROGMEM = { B00010, B00110, B01110, B11111, B01110, B00110, B00010, 0 };
const byte gl_ast1[8] PROGMEM = { B00110, B01111, B11101, B11111, B10111, B11110, B01100, 0 };
const byte gl_flA[8]  PROGMEM = { 0, B00001, B00011, B00111, B00011, B00001, 0, 0 };
const byte gl_flB[8]  PROGMEM = { 0, B11000, B11100, B11110, B11100, B11000, 0, 0 };
const byte gl_ast2[8] PROGMEM = { B00100, B01110, B11111, B10101, B11111, B01110, B00100, 0 };
const byte gl_safe[8] PROGMEM = { B00110, B01111, B11111, B11111, B11111, B01110, B00100, B01110 };
const byte gl_ex1[8]  PROGMEM = { 0, B00100, B01110, B10101, B01110, B00100, 0, 0 };
const byte gl_ex2[8]  PROGMEM = { 0, B01010, B10101, 0, B10101, B01010, 0, 0 };


void spaceSpawn() {
  SpaceRun &s = *(SpaceRun*)gp;
  s.aCol = 0; s.aRow = rnd(0, 2); s.aType = rnd(0, 3);
}

void spaceInit() {
  SpaceRun &s = *(SpaceRun*)gp;
  memset(&s, 0, sizeof(s));
  s.lives = 3; s.ship = s.lastShip = 1; s.speed = 150; s.t = t16(); s.dirty = true;
  lcd.clear();
  createCharFromProgmem(0, gl_ship);  createCharFromProgmem(1, gl_ast1);
  createCharFromProgmem(2, gl_flA);   createCharFromProgmem(3, gl_flB);
  createCharFromProgmem(4, gl_star);  createCharFromProgmem(5, gl_heart);
  createCharFromProgmem(6, gl_ast2);  createCharFromProgmem(7, gl_safe);
  spaceSpawn();
}

void spaceFrame() {
  SpaceRun &s = *(SpaceRun*)gp;
  if (s.aCol >= 13) { s.score++; s.dirty = true; snd(B_300_60); spaceSpawn(); }
  if (s.aCol > 0) { LW(s.aCol - 1, s.aRow, ' '); }
  LW(s.aCol, s.aRow, s.aType == 0 ? 1 : (s.aType == 1 ? 6 : 7));
  s.aCol++;

  LT(12, s.lastShip, FS(FS_3));
  LW(13, s.ship, 0);
  s.flame = !s.flame;
  LW(14, s.ship, s.flame ? 2 : 3);
  LW(15, s.ship, s.flame ? 3 : 2);
  s.lastShip = s.ship;

  if (s.aCol == 13 && s.aRow == s.ship) {
    if (s.aType == 2) {                       // safe burning asteroid = bonus
      s.score += 5; snd(B_1319_120); spaceSpawn(); s.dirty = true;
    } else {                                  // crash
      s.lives--; snd(B_400_200); s.boom = 3; s.dirty = true;
      createCharFromProgmem(2, gl_ex1); createCharFromProgmem(3, gl_ex2);
      LT(12, s.ship, FS(FS_3));
    }
  }
  LW(0, 0, 4); lcd.print(s.score); lcd.print(' '); lcdW(5); lcd.print(s.lives); lcd.print(FS(FS_9));
  if (s.score / 10 > s.tenth) { s.tenth = s.score / 10; if (s.speed > 80) s.speed -= 5; }
}

void spaceBoom() {
  SpaceRun &s = *(SpaceRun*)gp;
  if (s.boom == 3)      { LW(13, s.ship, 2); lcdW(3); lcdW(3); }
  else if (s.boom == 2) { LW(13, s.ship, 3); lcdW(2); lcdW(2); }
  else {
    LT(12, s.ship, FS(FS_3));
    createCharFromProgmem(2, gl_flA); createCharFromProgmem(3, gl_flB);
    if (s.lives == 0) {
      s.over = true; snd(B_200_500);
      lcdOver(s.score, F(""));
    } else spaceSpawn();
  }
  s.boom--;
}

void spacePanel() {
  SpaceRun &s = *(SpaceRun*)gp;
  panelBegin(F("Space Run"));
  panelScore(gl_star, s.score, -1, s.over);
  if (!s.over) {
    for (uint8_t i = 0; i < s.lives; i++) drawGlyph(76 + i * 18, 34, gl_heart, 2);
    gauge(56, (150 - s.speed) * 100 / 70);
  }
  oledEnd();
  s.dirty = false; s.pt = t16();
}

void spaceStep() {
  SpaceRun &s = *(SpaceRun*)gp;
  if (s.over) { if (gPress & (K_A | K_B)) spaceInit(); }
  else {
    int8_t jy = joyY();
    if ((gKeys & K_A) || jy < 0) s.ship = 0;
    if ((gKeys & K_B) || jy > 0) s.ship = 1;
    if (t16() - s.t >= s.speed) { s.t = t16(); if (s.boom) spaceBoom(); else spaceFrame(); }
  }
  if (s.dirty || t16() - s.pt > 500) spacePanel();
}

// ==========================================================================
//  GAME 2 :  J U M P E R  - LCD   (A / joystick up = jump over the blocks)
// ==========================================================================
const byte gl_dino1[8] PROGMEM = { B01110, B01110, B00100, B01110, B10101, B00100, B01010, B10001 };
const byte gl_dino2[8] PROGMEM = { B01110, B01110, B00100, B11111, B00100, B00100, B01010, B01010 };
const byte gl_dinoJ[8] PROGMEM = { B10101, B01110, B01110, B00100, B00100, B01010, B10001, 0 };
const byte gl_cactus[8] PROGMEM = { 0, 0, B01110, B11111, B11111, B11111, B11111, B11111 };
const byte gl_scoreS[8] PROGMEM = { B01111, B10000, B10000, B01110, B00001, B00001, B11110, 0 };


void dinoInit() {
  DinoRun &d = *(DinoRun*)gp;
  int16_t best = d.best;
  memset(&d, 0, sizeof(d));
  d.best = best; d.interval = 180; d.t = d.tSpawn = t16(); d.dirty = true;
  lcd.clear();
  createCharFromProgmem(0, gl_dino1);  createCharFromProgmem(1, gl_cactus);
  createCharFromProgmem(2, gl_ground); createCharFromProgmem(3, gl_scoreS);
  createCharFromProgmem(4, gl_dino2);  createCharFromProgmem(5, gl_dinoJ);
}

void dinoFrame() {
  DinoRun &d = *(DinoRun*)gp;
  if (!d.air && t16() - d.tAnim > 150) { d.tAnim = t16(); d.frame = !d.frame; }
  d.obs >>= 1;
  if (d.obs & 1) {
    d.score++; d.dirty = true;
    d.interval = imax(60, 180 - d.score * 2);
  }
  if (t16() - d.tSpawn > 600) { d.tSpawn = t16(); if (rnd(0, 10) < 3) d.obs |= 0x8000; }
  if (d.air) d.air--;
  if (!d.air && (d.obs & 2)) {
    d.over = true; d.dirty = true; snd(B_200_500);
    if (d.score > d.best) d.best = d.score;
    lcdOver(d.score, FS(FS_2));
    return;
  }
  lcd.setCursor(0, 0);
  for (uint8_t c = 0; c < 16; c++) { if (d.air && c == 1) lcdW(5); else lcdW(' '); }
  lcd.setCursor(0, 1);
  for (uint8_t c = 0; c < 16; c++) {
    if (!d.air && c == 1) lcdW(d.frame ? 4 : 0);
    else if ((d.obs >> c) & 1) lcdW(1);
    else lcdW(2);
  }
  LW(11, 0, 3); lcdW(':');
  lcd.setCursor(13, 0); if (d.score < 10) lcdW(' '); lcd.print(d.score);
}

void dinoPanel() {
  DinoRun &d = *(DinoRun*)gp;
  panelBegin(F("Jumper"));
  panelScore(gl_scoreS, d.score, d.best, d.over);
  gauge(56, (180 - d.interval) * 100 / 120);
  oledEnd();
  d.dirty = false; d.pt = t16();
}

void dinoStep() {
  DinoRun &d = *(DinoRun*)gp;
  if (d.over) { if (gPress & (K_A | K_B)) dinoInit(); }
  else {
    if (!d.air && ((gPress & K_A) || joyY() < 0)) { d.air = 4; snd(B_800_50); }
    if (t16() - d.t >= d.interval) { d.t = t16(); dinoFrame(); }
  }
  if (d.dirty || t16() - d.pt > 500) dinoPanel();
}


// ==========================================================================
//  GAME 3 :  R A N D O M  - LCD   A = dice roll, B = coin flip
//  (LCD shows the animation + result, the OLED shows the result big)
// ==========================================================================
const byte gl_dice[6][8] PROGMEM = {
  { 0, B11111, B10001, B10001, B10101, B10001, B10001, B11111 },
  { 0, B11111, B10001, B10011, B10001, B11001, B10001, B11111 },
  { 0, B11111, B10001, B10011, B10101, B11001, B10001, B11111 },
  { 0, B11111, B10001, B11011, B10001, B11011, B10001, B11111 },
  { 0, B11111, B10001, B11011, B10101, B11011, B10001, B11111 },
  { 0, B11111, B11011, B10001, B11011, B10001, B11011, B11111 } };
const byte gl_coinA[8] PROGMEM = { 0x0E, 0x1B, 0x11, 0x11, 0x11, 0x1B, 0x0E, 0 };
const byte gl_coinB[8] PROGMEM = { 0x0E, 0x0E, 0x1F, 0x1F, 0x1F, 0x0E, 0x0E, 0 };
const byte gl_head[8]  PROGMEM = { 0, 0x1F, 0x11, 0x1B, 0x1F, 0x1B, 0x11, 0x1F };
const byte gl_tail[8]  PROGMEM = { 0, 0x1F, 0x11, 0x1F, 0x15, 0x15, 0x11, 0x1F };
const uint16_t pipMask[6] PROGMEM = { 0x010, 0x101, 0x111, 0x145, 0x155, 0x16D };

void randHint() {
  lcd.clear(); LT(0, 0, F("A:DICE  B:COIN"));
}
void randInit() { G.rn.mode = 0; G.rn.dirty = true; randHint(); }

void randStep() {
  Rand &r = *(Rand*)gp; uint16_t now = t16();
  if (r.mode == 1 || r.mode == 2) {
    if (now - r.t >= (r.mode == 1 ? 40 : 70)) {
      r.t = now;
      if (now - r.tEnd >= (r.mode == 1 ? 500 : 600)) {
        lcd.clear(); r.dirty = true;
        LT(0, 1, F("A:dice B:coin"));
        lcd.setCursor(0, 0);
        if (r.mode == 1) {
          createCharFromProgmem(0, gl_dice[r.val - 1]);
          lcd.print(FS(FS_1));
          LW(13, 1, 0); lcd.print(':'); lcd.print(r.val);
          r.mode = 3; snd(B_1000_80);
        } else {
          r.val = rnd(0, 2);
          createCharFromProgmem(0, r.val ? gl_tail : gl_head);
          lcd.print(r.val ? F("COIN: TAILS") : F("COIN: HEADS"));
          LW(15, 1, 0);
          r.mode = 4; snd(B_1000_80);
        }
      } else {
        if (r.mode == 1) { r.val = rnd(1, 7); createCharFromProgmem(0, gl_dice[r.val - 1]); }
        else { r.tog = !r.tog; createCharFromProgmem(0, r.tog ? gl_coinA : gl_coinB); }
        LW(15, 1, 0);
      }
    }
  } else if (gPress & (K_A | K_B)) {
    r.mode = (gPress & K_A) ? 1 : 2;
    r.tEnd = now; r.t = now; r.val = 1; r.dirty = true;
    lcd.clear(); lcd.setCursor(0, 0); lcd.print(r.mode == 1 ? F("ROLLING DICE..") : F("FLIPPING COIN.."));
    snd(B_600_30);
  }
  if (r.dirty) {
    panelBegin(F("Random"));
    display.setTextSize(1);
    if (r.mode == 0) { T(0, 38, F("A = DICE ROLL")); T(0, 50, F("B = COIN FLIP")); }
    else if (r.mode < 3) { display.setTextSize(2); T(6, 40, r.mode == 1 ? F("ROLLING") : F("FLIPPING")); }
    else if (r.mode == 3) {
      display.drawRect(4, 34, 28, 28, SSD1306_WHITE);
      uint16_t m = pgm_read_word(&pipMask[r.val - 1]);
      for (uint8_t k = 0; k < 9; k++) if (m & (1 << k)) display.fillCircle(10 + (k % 3) * 8, 40 + (k / 3) * 8, 2, SSD1306_WHITE);
      T(44, 38, FS(FS_1));
      display.setTextSize(2); TI(44, 48, r.val);
    } else {
      display.drawCircle(18, 48, 13, SSD1306_WHITE);
      display.setTextSize(2); TC(12, 41, r.val ? 'T' : 'H');
      T(40, 42, r.val ? F("TAILS") : F("HEADS"));
    }
    oledEnd(); r.dirty = false;
  }
}

// ==========================================================================
//  GAME 4 :  C A T C H E R  - LCD   (joystick left/right: catch the stars)
// ==========================================================================
const byte gl_basket[8] PROGMEM = { 0, 0, B10001, B10001, B10001, B10001, B11111, B01110 };

void catchInit() {
  Catch &c = *(Catch*)gp;
  int16_t best = c.best;
  memset(&c, 0, sizeof(c));
  c.best = best; c.lives = 3; c.speed = 320; c.bx = 8; c.t = t16(); c.dirty = true;
  lcd.clear();
  createCharFromProgmem(0, gl_basket); createCharFromProgmem(1, gl_star);
  LW(c.bx, 1, 0);
}

void catchStep() {
  Catch &c = *(Catch*)gp;
  if (c.over) { if (gPress & (K_A | K_B)) catchInit(); }
  else {
    int8_t jx = joyX();
    if (jx && tickEvery(c.tMove, 90) && c.bx + jx >= 0 && c.bx + jx <= 15) {
      LW(c.bx, 1, ' ');
      c.bx += jx; LW(c.bx, 1, 0);
    }
    if (t16() - c.t >= c.speed) {
      c.t = t16();
      if (!c.has) { c.has = true; c.ix = rnd(0, 16); c.iy = 0; LW(c.ix, 0, 1); }
      else if (c.iy == 0) { LW(c.ix, 0, ' '); c.iy = 1; LW(c.ix, 1, 1); }
      else {
        c.has = false; c.dirty = true;
        if (c.ix == c.bx) { c.score++; snd(B_1200_40); } else { c.lives--; snd(B_250_150); }
        LW(c.ix, 1, ' '); LW(c.bx, 1, 0);
        c.speed = imax(110, 320 - c.score * 6);
        if (!c.lives) {
          c.over = true; snd(B_200_400);
          if (c.score > c.best) c.best = c.score;
          lcdOver(c.score, FS(FS_2));
        }
      }
    }
  }
  if (c.dirty || t16() - c.pt > 500) {
    panelBegin(F("Catcher"));
    panelScore(gl_star, c.score, c.best, c.over);
    if (!c.over) for (uint8_t i = 0; i < c.lives; i++) drawGlyph(76 + i * 18, 34, gl_heart, 2);
    oledEnd(); c.dirty = false; c.pt = t16();
  }
}

// ==========================================================================
//  GAME 4 :  M A Z E   R U N N E R  - OLED
//  joystick = move, touch = +10 steps, SW tap = new maze, collect all stars
//  to open the gate, hearts give +12 steps
// ==========================================================================
const uint8_t mzStar[5] PROGMEM = {0x20,0x20,0x70,0x20,0x20};
const uint8_t mzHeart[5] PROGMEM = {0x50,0x70,0x70,0x20,0x00};
uint8_t mzGet(uint8_t cx, uint8_t cy) {
  uint16_t i = cy * 25 + cx;
  return (G.mz.grid[i >> 2] >> ((i & 3) << 1)) & 3;
}
void mzSet(uint8_t cx, uint8_t cy, uint8_t v) {
  uint16_t i = cy * 25 + cx; uint8_t sh = (i & 3) << 1;
  G.mz.grid[i >> 2] = (G.mz.grid[i >> 2] & ~(3 << sh)) | (v << sh);
}

void mazeStart() {
  Maze &m = *(Maze*)gp;
  memset(m.grid, 0x55, 69);
  m.stars = m.hearts = 0; m.open = false; m.phase = 0;
  uint8_t top = 0;
  mzSet(1, 1, 0); m.stk[top++] = 0;
  while (top) {
    uint8_t s = m.stk[top - 1], cx = (s % 12) * 2 + 1, cy = (s / 12) * 2 + 1, nb[4], n = 0;
    if (cx >= 3 && mzGet(cx - 2, cy) == 1) nb[n++] = 0;
    if (cx + 2 < 25 && mzGet(cx + 2, cy) == 1) nb[n++] = 1;
    if (cy >= 3 && mzGet(cx, cy - 2) == 1) nb[n++] = 2;
    if (cy + 2 < 11 && mzGet(cx, cy + 2) == 1) nb[n++] = 3;
    if (n) {
      uint8_t d = nb[rnd(0, n)], nx = cx, ny = cy;
      if (d == 0) { nx -= 2; mzSet(cx - 1, cy, 0); }
      else if (d == 1) { nx += 2; mzSet(cx + 1, cy, 0); }
      else if (d == 2) { ny -= 2; mzSet(cx, cy - 1, 0); }
      else { ny += 2; mzSet(cx, cy + 1, 0); }
      uint8_t item = 0, r = rnd(0, 10);
      if (r == 1) { item = 2; m.stars++; } else if (r == 2) { item = 3; m.hearts++; }
      mzSet(nx, ny, item);
      m.stk[top++] = (ny >> 1) * 12 + (nx >> 1);
    } else top--;
  }
  mzSet(0, 1, 0);
  m.x = 0; m.y = 1; m.steps = 100; m.dirty = true;
}

void mazeDraw() {
  Maze &m = *(Maze*)gp;
  display.clearDisplay();
  display.setTextSize(1); display.setTextColor(SSD1306_WHITE);
  if (m.phase) {
    display.setTextSize(2); T(4, 24, F("GAME OVER!"));
    oledEnd(); return;
  }
  T(1, 0, FS(FS_4)); display.print(m.steps);
  drawGlyph(50, 0, gl_star, 1); TI(58, 0, m.stars);
  drawGlyph(90, 0, gl_heart, 1); TI(100, 0, m.hearts);
  display.drawFastHLine(0, 8, 128, SSD1306_WHITE);
  for (uint8_t i = 0; i < 25; i++)
    for (uint8_t j = 0; j < 11; j++) {
      uint8_t c = mzGet(i, j); int16_t px = i * 5 + 1, py = j * 5 + 9;
      if (c == 1) {
        if (i == 24 && j == 9) { for (uint8_t k = 0; k < 25; k++) if (((k / 5) + (k % 5)) % 2 == 0) display.drawPixel(px + k % 5, py + k / 5, SSD1306_WHITE); }
        else display.fillRect(px, py, 5, 5, SSD1306_WHITE);
      } else if (c > 1) display.drawBitmap(px, py, c == 2 ? mzStar : mzHeart, 5, 5, 1);
    }
  int16_t px = m.x * 5 + 1, py = m.y * 5 + 9;
  display.drawPixel(px + 2, py, 1); display.drawPixel(px + 1, py + 1, 1); display.drawPixel(px + 3, py + 1, 1);
  display.drawFastHLine(px, py + 2, 5, 1); display.drawFastHLine(px + 1, py + 3, 3, 1);
  display.drawPixel(px + 1, py + 4, 1); display.drawPixel(px + 3, py + 4, 1);
  oledEnd();
}

void mazeStep() {
  Maze &m = *(Maze*)gp;
  if (m.phase) { if (t16() - m.tOver > 2500) mazeStart(); }
  else {
    if (gSwTap) { mazeStart(); return; }
    if (gPress & K_A) { m.steps += 10; snd(B_1800_80); m.dirty = true; }
    if (m.steps <= 0) { m.phase = 1; m.tOver = t16(); snd(B_250_400); m.dirty = true; }
    else {
      if (!m.open && m.stars <= 0) { m.open = true; mzSet(24, 9, 0); snd(B_1200_80); m.dirty = true; }
      if (m.x == 24 && m.y == 9) { snd(B_2000_150); mazeStart(); return; }
      if (t16() - m.tMove > 40) {
        int8_t jx = joyX(), jy = joyY(); bool mv = false;
        if (jx < 0 && m.x > 0 && mzGet(m.x - 1, m.y) != 1) { m.x--; mv = true; }
        else if (jx > 0 && m.x < 24 && mzGet(m.x + 1, m.y) != 1) { m.x++; mv = true; }
        else if (jy > 0 && m.y < 10 && mzGet(m.x, m.y + 1) != 1) { m.y++; mv = true; }
        else if (jy < 0 && m.y > 0 && mzGet(m.x, m.y - 1) != 1) { m.y--; mv = true; }
        if (mv) {
          snd(B_800_15); m.steps--; m.dirty = true; m.tMove = t16();
          uint8_t c = mzGet(m.x, m.y);
          if (c == 2) { m.stars--; snd(B_1200_40); mzSet(m.x, m.y, 0); }
          else if (c == 3) { m.hearts--; snd(B_1600_40); mzSet(m.x, m.y, 0); m.steps += 12; }
        }
      }
    }
  }
  if (m.dirty) { mazeDraw(); m.dirty = false; }
}

void mazeInfo() {
  Maze &m = *(Maze*)gp;
  lbStrP(FS(FS_4)); lbNum(m.steps); lbStrP(F(" *")); lbNum(m.stars); lbChr(' '); lbChr(7); lbNum(m.hearts);
}

// ==========================================================================
//  GAME 8 :  P O N G   S O L O  - OLED   (joystick up/down)
// ==========================================================================
void pongReset(bool toPlayer) {
  Pong &p = *(Pong*)gp;
  p.bx = 64; p.by = rnd(4, 56); p.bvx = toPlayer ? -3 : 3; p.bvy = rnd(0, 2) ? 3 : -3;
}
void pongInit() {
  Pong &p = *(Pong*)gp;
  p.py = p.oy = 24; pongReset(false); p.tFrame = t16();
}
void pongStep() {
  Pong &p = *(Pong*)gp;
  if (p.st) {                                       // somebody won
    if (t16() - p.tOver > 1800) { p.ps = p.os = 0; p.st = 0; }
    return;
  }
  if (t16() - p.tFrame < 40) return;
  p.tFrame = t16();
  int8_t jy = joyY();
  p.py = clampi(p.py + jy * 4, 0, 48);
  p.bx += p.bvx; p.by += p.bvy;
  if (p.by < 0) { p.by = 0; p.bvy = -p.bvy; snd(B_900_10); }
  if (p.by > 60) { p.by = 60; p.bvy = -p.bvy; snd(B_900_10); }
  if (p.bvx < 0 && p.bx <= 3 && p.by + 4 > p.py && p.by < p.py + 16) { p.bx = 3; p.bvx = -p.bvx; snd(B_1100_15); }
  if (p.bvx > 0 && p.bx >= 121 && p.by + 4 > p.oy && p.by < p.oy + 16) { p.bx = 121; p.bvx = -p.bvx; snd(B_1100_15); }
  if (p.bx < 0)   { p.os++; snd(B_250_200); pongReset(false); }
  if (p.bx > 124) { p.ps++; snd(B_1500_150); pongReset(true); }
  if (p.ps >= 10 || p.os >= 10) { p.st = 1; p.tOver = t16(); beep(p.ps >= 10 ? 1800 : 200, 400); }
  p.oy = clampi(p.oy + ((p.oy + 8 < p.by + 2) ? 3 : -3), 0, 48);
  display.clearDisplay(); display.setTextColor(SSD1306_WHITE);
  for (uint8_t y = 0; y < 64; y += 8) display.drawFastVLine(64, y, 4, 1);
  display.setTextSize(2);
  TI(44, 2, p.ps); TI(72, 2, p.os);
  display.fillRect(0, p.py, 3, 16, 1); display.fillRect(125, p.oy, 3, 16, 1);
  display.fillRect(p.bx, p.by, 4, 4, 1);
  if (p.st) { display.setTextSize(1); T(p.ps >= 10 ? 40 : 38, 36, p.ps >= 10 ? F("YOU WIN!") : F("CPU WINS")); }
  oledEnd();
}
void pongInfo() {
  Pong &p = *(Pong*)gp;
  lbStrP(FS(FS_5)); lbNum(p.ps); lbStrP(F(" - ")); lbNum(p.os); lbStrP(F(" CPU"));
}

// ==========================================================================
//  GAME 5 :  N E O   S U R V I V O R  - OLED
//  joystick = fly, auto-fire, A = confirm, collect XP, pick upgrades
//  (integer maths: positions are in 1/8 pixel)
// ==========================================================================
const uint8_t bmp_atk[32] PROGMEM = {0x80,0x01,0xc0,0x03,0xe0,0x07,0x70,0x0e,0x38,0x1c,0x1c,0x38,0x0e,0x70,0x07,0xe0,0x07,0xe0,0x0e,0x70,0x1c,0x38,0x38,0x1c,0x70,0x0e,0xe0,0x07,0xc0,0x03,0x80,0x01};
const uint8_t bmp_spd[32] PROGMEM = {0,0,0,0,0,0,0x18,0x18,0x3c,0x3c,0x7e,0x7e,0xff,0xff,0xdb,0xdb,0x99,0x99,0x18,0x18,0x18,0x18,0x99,0x99,0xdb,0xdb,0xff,0xff,0x66,0x66,0,0};
const uint8_t bmp_shd[32] PROGMEM = {0,0,0x7e,0x7e,0xff,0xff,0xc3,0xc3,0x81,0x81,0xbd,0xbd,0xbd,0xbd,0x81,0x81,0xbd,0xbd,0xbd,0xbd,0x81,0x81,0xc3,0xc3,0xff,0xff,0x7e,0x7e,0,0,0,0};
const uint8_t bmp_rep[32] PROGMEM = {0xfe,0x7f,0x02,0x40,0x0c,0x30,0x0c,0x30,0x3c,0x3c,0xfc,0x3f,0xfc,0x3f,0,0,0,0,0xfc,0x3f,0xfc,0x3f,0x3c,0x3c,0x0c,0x30,0x0c,0x30,0x02,0x40,0xfe,0x7f};
const uint8_t* const upBmp[4] PROGMEM = { bmp_atk, bmp_spd, bmp_shd, bmp_rep };
const uint8_t hpPct[3] PROGMEM = {75, 100, 135};
const uint8_t spPct[3] PROGMEM = {80, 100, 125};
const uint16_t baseSp[3] PROGMEM = {2200, 1700, 1200};
const uint8_t maxHpT[3] PROGMEM = {100, 80, 60};

void svAim(int16_t dx, int16_t dy, int16_t v, int16_t &ox, int16_t &oy) {
  int16_t ax = iabs(dx), ay = iabs(dy);
  int16_t d = (ax > ay) ? ax + (ay >> 1) - (ax >> 4) : ay + (ax >> 1) - (ay >> 4);
  if (d < 1) d = 1;
  d >>= 2; if (d < 1) d = 1;
  ox = (dx >> 2) * v / d; oy = (dy >> 2) * v / d;
}

void svInit() {
  Surv &s = *(Surv*)gp;
  uint8_t d = s.diff;
  s.st = 1; s.px = 64 * 8; s.py = 32 * 8; s.level = 1; s.xp = 0; s.xpNeed = 40;
  s.shield = s.maxShield = 0; s.dmg = 10; s.pspeed = 12; s.fireInt = 1100; s.regenInt = 3500;
  s.maxHp = s.hp = pgm_read_byte(&maxHpT[d]); s.spawnInt = pgm_read_word(&baseSp[d]);
  s.bossOn = s.wantMain = s.wantMini = false; s.streak = 0;
  s.laser.on = false;
  for (uint8_t i = 0; i < 4; i++) s.en[i].on = false;
  for (uint8_t i = 0; i < 2; i++) s.boss[i].on = false;
  s.tSpawn = s.tFire = s.tDmg = s.tRegen = s.tBoss = s.tFrame = t16();
}

void svSpawn(uint8_t type, uint16_t hp, uint8_t spd, uint8_t size) {
  Surv &s = *(Surv*)gp;
  for (uint8_t i = 0; i < 4; i++) if (!s.en[i].on) {
    SvEn &e = s.en[i];
    uint16_t h = (hp >> 1) * pgm_read_byte(&hpPct[s.diff]) / 50; if (!h) h = 1;
    e.on = true; e.type = type; e.hp = e.mhp = h; e.size = size;
    e.spd = (uint16_t)spd * pgm_read_byte(&spPct[s.diff]) / 100;
    if (rnd(0, 2)) { e.x = rnd(0, 2) * 1024; e.y = rnd(0, 512); }
    else { e.x = rnd(0, 1024); e.y = rnd(0, 2) * 512; }
    if (type >= 3) { s.bossOn = true; s.bossFire = (type == 4); snd(B_180_400); }
    break;
  }
}

void svHurt(uint8_t amt) {           // damage to player (shield first)
  Surv &s = *(Surv*)gp;
  s.tDmg = t16();
  if (s.shield > 0) { s.shield -= amt; if (s.shield < 0) { amt = -s.shield; s.shield = 0; } else amt = 0; }
  if (amt >= s.hp) { s.hp = 0; s.st = 3; snd(B_130_700); } else s.hp -= amt;
}

void svLogic() {
  Surv &s = *(Surv*)gp; uint16_t now = t16(); uint8_t d = s.diff;
  if (s.shield < s.maxShield && now - s.tDmg > 4500 && now - s.tRegen > s.regenInt) { s.tRegen = now; s.shield++; }
  if (now - s.tSpawn > s.spawnInt) {
    s.tSpawn = now;
    int16_t w = s.spawnInt - s.level * 60, fl = d == 2 ? 600 : 900;
    s.spawnInt = imax(w, fl);
    uint8_t L = s.level;
    if (s.wantMain && !s.bossOn) { svSpawn(4, 200 + L * 40, 2, 14); s.wantMain = false; }
    else if (s.wantMini && !s.bossOn) { svSpawn(3, 90 + L * 20, 6, 10); s.wantMini = false; }
    else if (!s.bossOn) {
      uint8_t r = rnd(0, 10);
      if (r < 4) svSpawn(0, 10 + L * 3, 4 + L / 6, 5);
      else if (r < 8) svSpawn(1, 5 + L * 2, 9 + L / 3, 4);
      else svSpawn(2, 35 + L * 6, 2, 7);
    }
  }
  if (s.bossOn && now - s.tBoss > (s.bossFire ? 900 : 1300)) {
    s.tBoss = now;
    for (uint8_t i = 0; i < 4; i++) if (s.en[i].on && s.en[i].type >= 3)
      for (uint8_t b = 0; b < 2; b++) if (!s.boss[b].on) {
        SvBul &k = s.boss[b];
        k.on = true; k.x = s.en[i].x; k.y = s.en[i].y;
        svAim(s.px - k.x, s.py - k.y, (s.en[i].type == 4 ? 24 : 18) * (uint16_t)pgm_read_byte(&spPct[d]) / 100, k.dx, k.dy);
        break;
      }
  }
  for (uint8_t b = 0; b < 2; b++) if (s.boss[b].on) {
    SvBul &k = s.boss[b];
    if (!k.move()) continue;
    if (iabs(k.x - s.px) < 32 && iabs(k.y - s.py) < 32) { k.on = false; svHurt(d == 2 ? 12 : (d == 0 ? 5 : 8)); snd(B_220_60); if (s.st == 3) return; }
  }
  if (!s.laser.on && now - s.tFire > s.fireInt) {
    int16_t best = 32000; int8_t t = -1;
    for (uint8_t i = 0; i < 4; i++) if (s.en[i].on) {
      int16_t dd = iabs(s.en[i].x - s.px) + iabs(s.en[i].y - s.py);
      if (dd < best) { best = dd; t = i; }
    }
    if (t >= 0) {
      s.laser.on = true; s.laser.x = s.px; s.laser.y = s.py;
      svAim(s.en[t].x - s.px, s.en[t].y - s.py, 38, s.laser.dx, s.laser.dy);
      s.tFire = now; snd(B_1600_12);
    }
  }
  if (s.laser.on) s.laser.move();
  for (uint8_t i = 0; i < 4; i++) if (s.en[i].on) {
    SvEn &e = s.en[i];
    e.x += (e.x < s.px) ? e.spd : -e.spd;
    e.y += (e.y < s.py) ? e.spd : -e.spd;
    int16_t bb = e.size * 4;
    if (s.laser.on && iabs(e.x - s.laser.x) < bb + 16 && iabs(e.y - s.laser.y) < bb + 16) {
      s.laser.on = false; snd(B_500_15);
      if (s.dmg >= e.hp) {
        e.on = false;
        if (e.type >= 3) { s.bossOn = false; s.xp += 75; snd(B_1100_150); }
        else s.xp += (e.type == 2) ? 18 : 10;
        if (s.xp >= s.xpNeed) {
          s.level++; s.xp = 0; s.xpNeed += 35;
          if (s.level % 5 == 0) s.wantMain = true;
          else if (++s.streak >= rnd(2, 4)) { s.wantMini = true; s.streak = 0; }
          s.st = 2; s.upSel = 0; s.joyLock = true; snd(B_1000_250);
          return;
        }
        continue;
      } else e.hp -= s.dmg;
    }
    if (iabs(e.x - s.px) < bb + 24 && iabs(e.y - s.py) < bb + 24 && now - s.tDmg >= 300) {
      uint8_t base = e.type == 4 ? 14 : (e.type == 3 ? 7 : 2);
      svHurt(d == 2 ? base * 3 / 2 : base);
      e.x += (e.x > s.px) ? 96 : -96; e.y += (e.y > s.py) ? 96 : -96;
      snd(B_140_80);
      if (s.st == 3) return;
    }
  }
}

void svDraw() {
  Surv &s = *(Surv*)gp;
  oledBegin();
  if (s.st == 0) {
    display.setCursor(18, 4); display.setTextSize(1); display.print(F("= NEO SURVIVOR ="));
    T(40, 24, F("CADET"));
    T(40, 36, F("VANGUARD"));
    T(40, 48, F("APEX RUSH"));
    TC(28, 24 + s.diff * 12, '>');
  } else if (s.st == 1) {
    int16_t x = s.px >> 3, y = s.py >> 3;
    display.drawPixel(20, 15, 1); display.drawPixel(105, 22, 1); display.drawPixel(50, 50, 1);
    display.drawTriangle(x, y - 4, x - 4, y + 3, x + 4, y + 3, 1);
    if (s.shield > 0) display.drawCircle(x, y, 7, 1);
    if (s.laser.on) display.fillCircle(s.laser.x >> 3, s.laser.y >> 3, 1, 1);
    for (uint8_t b = 0; b < 2; b++) if (s.boss[b].on) display.drawCircle(clampi(s.boss[b].x >> 3, 0, 127), clampi(s.boss[b].y >> 3, 0, 63), 2, 1);
    for (uint8_t i = 0; i < 4; i++) if (s.en[i].on) {
      SvEn &e = s.en[i]; int16_t ex = e.x >> 3, ey = e.y >> 3, h = e.size / 2;
      if (e.type == 0) display.drawRect(ex - h, ey - h, e.size, e.size, 1);
      else if (e.type == 1) display.drawTriangle(ex, ey - h, ex - h, ey + h, ex + h, ey + h, 1);
      else if (e.type == 2) display.fillRect(ex - h, ey - h, e.size, e.size, 1);
      else { display.drawRect(ex - h, ey - h, e.size, e.size, 1); display.fillRect(ex - h + 2, ey - h + 2, e.size - 4, e.size - 4, 1); }
      int16_t by = ey - h - 4;
      if (by >= 2) { display.drawRect(ex - h, by, e.size, 3, 1); display.fillRect(ex - h + 1, by + 1, (uint16_t)(e.size - 2) * e.hp / e.mhp, 1, 1); }
    }
  } else if (s.st == 2) {
    T(22, 2, F("UPGRADE MATRIX"));
    for (uint8_t i = 0; i < 4; i++) {
      int16_t fx = 28 + (i & 1) * 40, fy = 14 + (i >> 1) * 25;
      display.drawBitmap(fx + 3, fy + 3, (const uint8_t*)pgm_read_word(&upBmp[i]), 16, 16, 1);
      display.drawRect(fx, fy, 22, 22, 1);
      if (s.upSel == i) display.drawRect(fx - 1, fy - 1, 24, 24, 1);
    }
  } else {
    T2(6, 12, FS(FS_0)); T(16, 40, FS(FS_13));
  }
  oledEnd();
}

void svStep() {
  Surv &s = *(Surv*)gp; int8_t jx = joyX(), jy = joyY();
  if (!jx && !jy) s.joyLock = false;
  if (s.st == 0) {
    if (!s.joyLock && jy) { s.diff = clampi(s.diff + jy, 0, 2); s.joyLock = true; snd(B_750_30); }
    if (gPress & K_A) { snd(B_1000_80); svInit(); }
    if (gPress & K_B) gExit = true;
  } else if (s.st == 1) {
    if (t16() - s.tFrame < 45) return;
    s.tFrame = t16();
    s.px = clampi(s.px + jx * s.pspeed, 32, 984); s.py = clampi(s.py + jy * s.pspeed, 32, 472);
    svLogic();
  } else if (s.st == 2) {
    if (!s.joyLock && (jx || jy)) {
      uint8_t u = s.upSel;
      if (jx < 0 && (u & 1)) u--; else if (jx > 0 && !(u & 1)) u++;
      else if (jy < 0 && u > 1) u -= 2; else if (jy > 0 && u < 2) u += 2;
      if (u != s.upSel) snd(B_850_40);
      s.upSel = u; s.joyLock = true;
    }
    if (gPress & K_A) {
      snd(B_1700_140);
      if (s.upSel == 0) s.dmg += 5;
      else if (s.upSel == 1) s.pspeed += 2;
      else if (s.upSel == 2) { s.maxShield += 20; s.shield = s.maxShield; s.regenInt = s.regenInt * 85 / 100; }
      else s.hp = imin(s.maxHp, s.hp + 30);
      s.st = 1; s.tDmg = t16();
    }
  } else {
    if (gPress & K_A) { snd(B_900_100); svInit(); }
    if (gPress & K_B) { snd(B_600_100); s.st = 0; }
  }
  svDraw();
}

uint8_t label(uint8_t id, char* d);                  // (shell) text table
void lcdRow(uint8_t row, uint8_t id);                // (shell) write text #id to an LCD row, padded
extern uint32_t lcdSig;
uint8_t svTop = 0xFF;                                // which description LCD line 1 shows (0xFF = unknown)
void svInfo() {
  Surv &s = *(Surv*)gp;
  // like the original: mode select, upgrade picker and game over use BOTH LCD lines as a description panel
  uint8_t key = s.st == 0 ? s.diff : (s.st == 2 ? 3 + s.upSel : (s.st == 1 ? 8 : 7));
  if (key != svTop) {
    svTop = key; gNoClock = key != 8;
    if (!gNoClock) lcdSig = 0xFFFFFFFFUL;            // back to the clock line
    else {
      lcdRow(0, key < 3 ? 27 + key : (key < 7 ? 33 + key - 3 : 41));
    }
  }
  if (s.st == 1) {
    lbChr('L'); lbNum(s.level); lbStrP(F(" H")); lbNum(s.hp);
    if (s.maxShield) { lbStrP(F(" S")); lbNum(s.shield); }
    lbChr(' ');
    uint8_t n = s.xp * (16 - lb) / s.xpNeed;
    for (uint8_t i = 0; i < n; i++) lbChr('=');
  } else {
    char t[17]; label(s.st == 0 ? 30 + s.diff : (s.st == 2 ? 37 + s.upSel : 42), t); lbStr(t);
    if (s.st > 2) lbNum(s.level);
  }
}

// ==========================================================================
//  GAME 6 :  S T R E E T   U N O  - OLED fighting game
//  joystick left/right = move, A = light attack, B = heavy attack,
//  joystick DOWN (hold) = block.  (screen-saver/uptime extras of the original
//  stand-alone sketch are dropped: the OS already has them)
// ==========================================================================
const uint8_t f_portrait_human[32] PROGMEM = {0x00,0x70,0xF8,0xFC,0xCE,0xDF,0xDF,0xDF,0xD7,0xCE,0xFC,0xF8,0x70,0x00,0x00,0x00,0x00,0x0C,0x1F,0x3F,0x73,0x6B,0x6B,0x7B,0x7B,0x33,0x3F,0x1F,0x0C,0x00,0x00,0x00};
const uint8_t f_portrait_robot[32] PROGMEM = {0x00,0x00,0xFC,0xFE,0x86,0xB6,0xB6,0x86,0x86,0xB6,0xBE,0xFC,0x00,0x00,0x00,0x00,0x00,0x03,0x0F,0x1F,0x33,0x37,0x37,0x33,0x33,0x37,0x1F,0x0F,0x03,0x00,0x00,0x00};
const uint8_t f_human_idle[48] PROGMEM = {0x00,0x1C,0x3E,0x3E,0x1C,0x1C,0x00,0xFC,0xFC,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x07,0x8F,0xFF,0xFF,0x3F,0xFC,0xFF,0xFF,0x0C,0x04,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x07,0x0F,0x0F,0x0D,0x0D,0x0C,0x0C,0x0E,0x0F,0x07,0x03,0x00,0x00,0x00};
const uint8_t f_human_attack[48] PROGMEM = {0x00,0x1C,0x3E,0x3E,0x1C,0x1C,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x07,0x8F,0xFF,0xFF,0x1F,0x1F,0xFF,0xFF,0xFF,0xFF,0xFF,0x7F,0x1F,0x00,0x00,0x00,0x00,0x07,0x0F,0x0F,0x0D,0x09,0x08,0x08,0x0C,0x0E,0x07,0x03,0x00,0x00,0x00};
const uint8_t f_human_block[48] PROGMEM = {0x00,0x1C,0x3E,0x3E,0x1C,0x1C,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x07,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0x0F,0x0C,0x04,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x07,0x0F,0x0F,0x0F,0x0F,0x0C,0x0C,0x0E,0x0F,0x07,0x03,0x00,0x00,0x00};
const uint8_t f_robot_idle[48] PROGMEM = {0x00,0x00,0x00,0x00,0x3E,0x3E,0x22,0x3E,0x3E,0x00,0x00,0x20,0xF8,0x20,0x00,0x00,0x00,0x00,0x00,0x1F,0xFF,0xFF,0xD7,0xFF,0xFF,0x1F,0x00,0x20,0xFF,0x20,0x00,0x00,0x00,0x00,0x03,0x07,0x0F,0x0E,0x0C,0x0C,0x0E,0x0F,0x07,0x03,0x03,0x00,0x00,0x00};
const uint8_t f_robot_attack[48] PROGMEM = {0x00,0x00,0x00,0x3E,0x3E,0x22,0x3E,0x3E,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x1F,0xFF,0xFF,0xD7,0xFF,0xFF,0x22,0x22,0xFF,0xFF,0xFF,0x3E,0x3E,0x00,0x00,0x00,0x03,0x07,0x0E,0x0C,0x08,0x08,0x0C,0x0E,0x07,0x03,0x03,0x00,0x00,0x00};
const uint8_t f_robot_block[48] PROGMEM = {0x00,0x00,0x00,0x00,0x3E,0x3E,0x22,0x3E,0x3E,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0x1F,0x00,0x20,0x7F,0x20,0x00,0x00,0x00,0x00,0x03,0x07,0x0F,0x0F,0x0F,0x0F,0x0F,0x0F,0x07,0x03,0x03,0x00,0x00,0x00};
const uint8_t* const fSpr[2][3] PROGMEM = {
  { f_human_idle, f_human_attack, f_human_block },
  { f_robot_idle, f_robot_attack, f_robot_block } };

// copy a page-format sprite strip (column bytes) straight into the frame buffer
void blit(int16_t x, uint8_t page, const uint8_t* p, uint8_t n, bool flip) {
  for (uint8_t i = 0; i < n; i++) {
    int16_t xx = x + i;
    if ((uint16_t)xx < 128) display.buf[page * 128 + xx] |= pgm_read_byte(p + (flip ? n - 1 - i : i));
  }
}

void fightHit(uint8_t dmg, uint8_t reach, bool light) {
  Fight &f = *(Fight*)gp;
  if (f.pcx - f.p1x <= reach) {
    if (f.pcs == 2) { snd(B_1200_30); dmg >>= 2; }
    else beep(light ? 900 : 130, light ? 40 : 90);
    f.pchp = f.pchp > dmg ? f.pchp - dmg : 0;
  } else snd(B_250_30);
}

void fightAI() {
  Fight &f = *(Fight*)gp;
  if (f.pcs == 1) return;
  f.pcs = 0;
  if (f.pcx - f.p1x > 18) { if (f.pcx > 2) f.pcx -= 3; }
  else {
    uint8_t c = rnd(0, 10);
    if (c < 4) {
      f.pcs = 1; f.pct = t16();
      uint8_t dmg = f.p1s == 2 ? 2 : 12;
      f.p1hp = f.p1hp > dmg ? f.p1hp - dmg : 0; beep(f.p1s == 2 ? 1200 : 130, 60);
    } else if (c < 7) f.pcs = 2;
    else if (f.pcx < 112) f.pcx += 3;
  }
}

void fightDraw() {
  Fight &f = *(Fight*)gp;
  oledBegin();
  if (f.st == 0) {
    T(16, 0, F("SELECT WARRIOR"));
    for (uint8_t k = 0; k < 2; k++) {
      int16_t x = k ? 92 : 20;
      const uint8_t* p = k ? f_portrait_robot : f_portrait_human;
      blit(x, 2, p, 16, false); blit(x, 3, p + 16, 16, false);
      T(k ? 84 : 12, 40, k ? F("V4-R7") : F("ARTHUR"));
      T(k ? 84 : 12, 50, k ? F("ROBOT") : F("KNIGHT"));
    }
    display.drawRect(f.sel ? 86 : 14, 12, 32, 26, 1);
  } else {
    T(0, 0, f.p1c ? FS(FS_6) : FS(FS_7));
    T(110, 0, f.pcc ? FS(FS_6) : FS(FS_7));
    display.drawRect(22, 0, 40, 7, 1); display.fillRect(23, 1, f.p1hp * 38 / 100, 5, 1);
    display.drawRect(66, 0, 40, 7, 1); display.fillRect(105 - f.pchp * 38 / 100 + 1, 1, f.pchp * 38 / 100, 5, 1);
    display.drawFastHLine(0, 56, 128, 1);
    for (uint8_t pg = 0; pg < 3; pg++) {
      blit(f.p1x, 4 + pg, (const uint8_t*)pgm_read_word(&fSpr[f.p1c][f.p1s]) + pg * 16, 16, false);
      blit(f.pcx, 4 + pg, (const uint8_t*)pgm_read_word(&fSpr[f.pcc][f.pcs]) + pg * 16, 16, true);
    }
    if (f.st == 2) {
      T2(f.p1hp ? 28 : 22, 14, f.p1hp ? F("VICTORY!") : F("YOU LOSE")); T(4, 36, FS(FS_13));
    }
  }
  oledEnd();
}

void fightStep() {
  Fight &f = *(Fight*)gp;
  if (f.st == 0) {
    int8_t jx = joyX();
    if (jx && t16() - f.tOver > 250) { f.sel = jx > 0; f.tOver = t16(); snd(B_440_15); }
    if (gPress & K_A) {
      snd(B_900_60);
      f.p1c = f.sel; f.pcc = !f.sel; f.p1hp = f.pchp = 100; f.p1x = 15; f.pcx = 85; f.p1s = f.pcs = 0; f.st = 1;
    }
    if (gPress & K_B) gExit = true;
    fightDraw(); return;
  }
  if (f.st == 2) {
    if (gPress & K_A) { f.st = 0; snd(B_900_60); }
    if (gPress & K_B) gExit = true;
    return;
  }
  if (t16() - f.tFrame < 33) { gHold = true; return; }   // keep button presses for the next frame
  f.tFrame = t16();
  uint16_t now = t16();
  if (f.p1s == 1 && now - f.p1t > 150) f.p1s = 0;
  if (f.pcs == 1 && now - f.pct > 150) f.pcs = 0;
  bool blk = joyY() > 0;
  if (blk && f.p1s != 1) f.p1s = 2; else if (f.p1s == 2) f.p1s = 0;
  if (f.p1s == 0) {
    int8_t jx = joyX();
    if (jx < 0 && f.p1x > 2) f.p1x -= 3;
    else if (jx > 0 && f.p1x < f.pcx - 14) f.p1x += 3;
  }
  if (f.p1s != 1 && f.p1s != 2) {
    if (gPress & K_A) { f.p1s = 1; f.p1t = now; fightHit(8, 16, true); }
    else if (gPress & K_B) { f.p1s = 1; f.p1t = now; fightHit(18, 22, false); }
  }
  if (now - f.tAi > 120) { f.tAi = now; fightAI(); }
  if (!f.p1hp || !f.pchp) { f.st = 2; beep(f.p1hp ? 900 : 100, 400); }
  fightDraw();
}

void fightInfo() {
  Fight &f = *(Fight*)gp;
  lbStrP(FS(FS_5)); lbNum(f.p1hp); lbStrP(F("  CPU ")); lbNum(f.pchp);
}

// ==========================================================================
//  GAME 7 :  X - W I N G   F I G H T E R  - OLED
//  joystick = fly, A = shoot (or auto-shoot), destroy the Death Star core
// ==========================================================================
const uint8_t xw_ship[32] PROGMEM = {0,0,0,0,0x1C,0,0x3F,0xF0,0x3C,0,0x3C,0,0xFF,0,0x7F,0xFF,0x7F,0xFF,0xFF,0,0x3C,0,0x3C,0,0x1F,0xF0,0x1C,0,0,0,0,0};
const int8_t xwBr[4] PROGMEM = {2, 1, 3, 2};

void xwInit() {
  XWing &x = *(XWing*)gp;
  bool as = x.autoShoot; uint8_t ms = x.msel;
  memset(&x, 0, sizeof(x));
  x.autoShoot = as; x.msel = ms; x.st = 1;
  x.px = 4; x.py = 24; x.lives = 5; x.level = 1; x.speed = 3; x.bossY = 16; x.bossR = 8; x.bossStep = 1;
  for (uint8_t i = 0; i < 4; i++) x.bx[i] = 112;
  x.tLevel = x.tFrame = t16();
}

void xwStep() {
  XWing &x = *(XWing*)gp; uint16_t now = t16();
  oledBegin();
  if (x.st == 0) {
    int8_t jy = joyY();
    if (jy && now - x.tOver > 200) { x.msel = jy > 0; x.tOver = now; snd(B_800_20); }
    if (gPress & K_A) { snd(B_1200_40); if (x.msel) x.autoShoot = !x.autoShoot; else xwInit(); }
    if (gPress & K_B) gExit = true;
    T(22, 2, F("X-WING FIGHTER"));
    display.drawFastHLine(10, 13, 108, 1);
    T(12, 24, x.msel ? F("  START GAME") : F("> START GAME"));
    T(12, 38, x.msel ? FS(FS_10) : FS(FS_9)); display.print(F("AUTOSHOOT: ")); display.print(x.autoShoot ? FS(FS_11) : FS(FS_8));
    T(2, 54, F("JOY:Nav  A:Select"));
    oledEnd(); return;
  }
  if (x.st == 2) {
    if (now - x.tOver > 400) {
      if (gPress & K_A) { snd(B_600_100); xwInit(); }
      if (gPress & K_B) { snd(B_400_100); x.st = 0; }
    }
    return;
  }
  if (now - x.tFrame < 33) return;
  x.tFrame = now;
  if (now - x.tLevel > 40000) {
    x.tLevel = now; x.level++; x.speed++;
    if (!(x.level & 1) && x.bossR > 4) { x.bossStep++; x.bossR--; }
  }
  if (!x.pocOn) { x.tPoc = now; x.tPocWait = rnd(400, 1200); x.pocOn = true; }
  if (now - x.tPoc > x.tPocWait) {
    x.pocOn = false; x.fired++;
    if (x.fired <= 4) { x.bx[x.fired - 1] = 112; x.by[x.fired - 1] = x.bossY; }
  }
  int8_t jx = joyX(), jy = joyY();
  if (jy < 0 && x.py > 10) x.py -= 2;
  if (jy > 0 && x.py < 48) x.py += 2;
  if (jx < 0 && x.px > 0) x.px -= 2;
  if (jx > 0 && x.px < 75) x.px += 2;
  if (!x.shotOn && (x.autoShoot ? now - x.tShot > 180 : (gKeys & K_A))) {
    x.shotOn = 1; x.shotX = x.px + 16; x.shotY = x.py + 8; x.tShot = now; snd(B_1200_15);
  }
  if (x.shotOn) { x.shotX += 8; if (x.shotX > 128) x.shotOn = 0; }
  if (x.bossDir == 0) x.bossY += x.bossStep; else x.bossY -= x.bossStep;
  if (x.bossY >= 64 - x.bossR) x.bossDir = 1;
  if (x.bossY <= 10 + x.bossR) x.bossDir = 0;
  if (x.shotOn && x.shotY >= x.bossY - x.bossR && x.shotY <= x.bossY + x.bossR && x.shotX > 112 - x.bossR && x.shotX < 112 + x.bossR) {
    x.shotOn = 0; x.score++; snd(B_500_20);
  }
  for (uint8_t i = 0; i < 4; i++) {
    if (x.fired > i) { x.bx[i] -= x.speed; display.drawCircle(x.bx[i], x.by[i], (int8_t)pgm_read_byte(&xwBr[i]), 1); }
    if (x.by[i] >= x.py && x.by[i] <= x.py + 16 && x.bx[i] <= x.px + 12 && x.bx[i] >= x.px) {
      x.bx[i] = -50; x.by[i] = -50; x.lives--; snd(B_100_100);
    }
  }
  if (x.bx[3] < 1) { x.fired = 0; x.bx[3] = 112; }
  T(0, 0, F("HP:")); display.print(x.lives);
  T(45, 0, F("SC:")); display.print(x.score);
  T(95, 0, F("LV:")); display.print(x.level);
  display.drawFastHLine(0, 9, 128, 1);
  display.drawPixel(50, 30, 1); display.drawPixel(30, 17, 1); display.drawPixel(100, 43, 1); display.drawPixel(78, 36, 1);
  if (x.shotOn) display.drawLine(x.shotX, x.shotY, x.shotX + 4, x.shotY, 1);
  display.drawBitmap(x.px, x.py, xw_ship, 16, 16, 1);
  display.fillCircle(112, x.bossY, x.bossR, 1);
  display.fillCircle(114, x.bossY + 3, x.bossR / 3, 0);
  oledEnd();
  if (x.lives <= 0 || x.lives > 200) {
    x.st = 2; x.tOver = now; snd(B_200_300);
    display.clearDisplay(); T2(10, 4, FS(FS_0)); T(15, 26, F("Final Score: ")); display.print(x.score);
    T(16, 48, FS(FS_13));
    oledEnd();
  }
}

void xwInfo() {
  XWing &x = *(XWing*)gp;
  lbChr(7); lbNum(x.lives); lbStrP(F(" SC:")); lbNum(x.score); lbStrP(F(" LV:")); lbNum(x.level);
}

// ==========================================================================
//  GAME 9 :  Z O M B I E   E S C A P E  - OLED  (3 levels, side-scrolling)
//  joystick = walk, A = shoot, B = reload. Clear every wave to move on.
// ==========================================================================
const uint8_t z_zb1[13] PROGMEM = {0x1C,0x3E,0x3E,0x0E,0x1C,0x0E,0x7E,0x1E,0x0E,0x0E,0x0A,0x0A,0x1E};
const uint8_t z_zb2[10] PROGMEM = {0x1C,0x1C,0x1C,0x08,0x3C,0x1C,0x0C,0x1C,0x16,0x32};
const uint8_t z_zb3[18] PROGMEM = {0x7C,0xFE,0xFE,0xB6,0xFE,0xFE,0xAB,0x57,0x7F,0x3F,0xFF,0xFF,0x7F,0x3F,0x3F,0x33,0x77,0x77};
const uint8_t z_zbd[4] PROGMEM = {0x71,0xFA,0xAF,0xFF};
const uint8_t z_me[10] PROGMEM = {0x38,0x7E,0x7C,0x7C,0x38,0x10,0x38,0x38,0x38,0x38};
const uint8_t z_leg1[3] PROGMEM = {0xA0,0xA0,0xF0};
const uint8_t z_leg2[3] PROGMEM = {0x40,0x40,0x60};
const uint8_t z_gun[3] PROGMEM = {0x3E,0xF8,0x60};
const uint8_t z_gunr[6] PROGMEM = {0x80,0x80,0xC0,0xC0,0xE0,0x60};
const uint8_t z_p_lamp[19] PROGMEM = {0x38,0x7C,0x44,0x44,0x44,0x38,0x10,0x10,0x10,0x10,0x10,0x10,0x10,0x10,0x38,0x38,0x38,0x38,0xFF};
const uint8_t z_p_arch[38] PROGMEM = {0x03,0xC0,0x04,0x20,0x04,0x10,0x08,0x08,0x08,0x08,0x08,0x04,0x10,0x04,0x10,0x04,0x10,0x08,0x10,0x08,0x10,0x10,0x08,0x10,0x04,0x10,0x03,0xE0,0x01,0x40,0x01,0x40,0x01,0x40,0x01,0x40,0xFF,0xFF};
const uint8_t z_p_wall[20] PROGMEM = {0x3F,0xC0,0x20,0x20,0x3F,0xE0,0x10,0x40,0x3F,0xF8,0x21,0x04,0x3F,0xFC,0x12,0x48,0x12,0x48,0xFF,0xFF};
const uint8_t z_p_bush[18] PROGMEM = {0x00,0x04,0x00,0x0E,0x01,0xB0,0x01,0xC0,0x03,0x80,0x2D,0x80,0x71,0x80,0x03,0xC0,0xFF,0xFF};
const uint8_t z_p_tent[39] PROGMEM = {0x00,0x80,0x00,0x01,0x40,0x00,0x01,0x40,0x00,0x01,0xF0,0x00,0x03,0xF8,0x00,0x02,0x9C,0x00,0x07,0x0E,0x00,0x05,0x07,0x00,0x0E,0x03,0x80,0x0A,0x01,0xC0,0x1C,0x00,0xFC,0x14,0x00,0x78,0xFF,0xFF,0xFF};
const uint16_t zLen[3] PROGMEM = {240, 360, 480};   // (was uint8_t: 360/480 were silently truncated)

void zbWave() {
  Zomb &z = *(Zomb*)gp;
  z.n = imin(10, z.stage + z.level + 5); z.alive = z.n;
  for (uint8_t i = 0; i < z.n; i++) {
    ZombE &e = z.z[i];
    e.type = 1; e.state = 1; e.life = 2; e.timer = 0; e.dir = 0; e.y = rnd(15, 33);
    e.x = (i < z.n / 2) ? z.meX - 55 - rnd(0, 45) : z.meX + 60 + rnd(0, 50);   // always well away from the player
    if (e.x < 0) e.x += 200;
    if (i >= z.n - imin(z.stage - 1, 4)) { e.type = 2; e.life = 1; }
    if (z.stage >= 4 && i == 0) { e.type = 3; e.life = 18; }
  }
}

void zbLevel() {
  Zomb &z = *(Zomb*)gp;
  z.stage = 1; z.cam = 0; z.camMax = 0; z.meX = 0; z.meY = 28; z.ammo = 6; z.dmg = 0;
  z.worldLen = pgm_read_word(&zLen[z.level - 1]) * 2;
  z.st = 0; z.dir = false; z.reload = false;
  zbWave();
}

void zbSpr(int16_t x, int16_t y, const uint8_t* p, uint8_t h, bool flip) {
  for (uint8_t r = 0; r < h; r++) {
    uint8_t b = pgm_read_byte(p + r);
    for (uint8_t c = 0; c < 8; c++) if (b & (flip ? 1 << c : 0x80 >> c)) display.drawPixel(x + c, y + r, 1);
  }
}

void zbDraw() {
  Zomb &z = *(Zomb*)gp;
  oledBegin();
  if (z.st == 0 || z.st >= 2) {
    T(z.st == 0 ? 28 : 34, 8, z.st == 0 ? F("ZOMBIE ESCAPE") : (z.st == 2 ? F("YOU DIED") : F("YOU ESCAPED!")));
    if (z.st == 0) { T(46, 24, F("LEVEL ")); display.print(z.level); }
    T(z.st == 0 ? 22 : 16, 44, z.st == 0 ? F("A: Start  B: Menu") : FS(FS_13));
    oledEnd(); return;
  }
  display.drawFastHLine(0, 24, 128, 1);
  for (int16_t wx = (z.cam / 40) * 40 - 40; wx < z.cam + 130; wx += 40) {
    if (wx < 0) continue;
    uint8_t k = (wx / 40 * 7 + z.level) % 5; int16_t sx = wx - z.cam;
    switch (k) {
      case 0: zbSpr(sx, 5, z_p_lamp, 19, false); break;
      case 1: display.drawBitmap(sx, 5, z_p_arch, 16, 19, 1); break;
      case 2: display.drawBitmap(sx, 14, z_p_wall, 16, 10, 1); break;
      case 3: display.drawBitmap(sx, 15, z_p_bush, 16, 9, 1); break;
      default: display.drawBitmap(sx, 11, z_p_tent, 24, 13, 1); break;
    }
  }
  for (uint8_t i = 0; i < z.n; i++) {
    ZombE &e = z.z[i]; int16_t sx = e.x - z.cam;
    if (sx < -8 || sx > 128) continue;
    if (e.state == 5 && (e.timer & 1)) continue;
    if (e.state == 6) zbSpr(sx, e.y + 20, z_zbd, 4, false);
    else if (e.type == 1) zbSpr(sx, e.y + 14, z_zb1, 13, e.dir);
    else if (e.type == 2) zbSpr(sx, e.y + 14, z_zb2, 10, e.dir);
    else zbSpr(sx, e.y + 14, z_zb3, 18, e.dir);
  }
  int16_t mx = z.meX - z.cam, my = z.meY + 14; bool f = z.dir;
  zbSpr(mx + (f ? -3 : 2), my + 10, z.walk ? z_leg1 : z_leg2, 3, f);
  zbSpr(mx - (f ? 1 : 0), my, z_me, 10, f);
  if (z.reload) zbSpr(mx + (f ? -6 : 6), my - (f ? 2 : 0), z_gunr, 6, f);
  else zbSpr(mx + (f ? -6 : 5), my + 6, z_gun, 3, f);
  if (z.flash) display.drawLine(f ? mx - 6 : mx + 10, my + 7, f ? 0 : 127, my + 7, 1);
  if (z.alive == 0 && z.stage * 120 < z.worldLen) { T(96, 30, F("GO >>")); }
  drawGlyph(0, 56, gl_heart, 1);
  display.drawRect(8, 57, 42, 6, 1); display.fillRect(9, 58, (50 - z.dmg) * 40 / 50, 4, 1);
  TC(56, 56, 'L'); display.print(z.level); display.print('-'); display.print(z.stage);
  if (!z.ammo) { T(88, 56, F("Reload!")); }
  else for (uint8_t i = 0; i < z.ammo; i++) display.fillRect(88 + i * 6, 57, 3, 6, 1);
  oledEnd();
}

void zbStep() {
  Zomb &z = *(Zomb*)gp;
  if (z.st != 1) {
    if (z.st == 0 && (gPress & K_A)) { snd(B_1000_60); z.st = 1; gPress = 0; }
    else if (z.st >= 2 && (gPress & K_A)) { snd(B_1000_60); z.level = 1; zbLevel(); gPress = 0; }
    if (gPress & K_B) gExit = true;
    if (z.st != 1) { static uint16_t t; if (tickEvery(t, 200)) zbDraw(); return; }
  }
  if (t16() - z.tFrame < 50) { gHold = true; return; }   // keep button presses for the next frame
  z.tFrame = t16();
  int8_t jx = joyX(), jy = joyY();
  z.flash = z.flash ? z.flash - 1 : 0;
  if (jx || jy) z.walk = !z.walk;
  if (jy < 0 && z.meY > 15) z.meY -= 2;
  if (jy > 0 && z.meY < 36) z.meY += 2;
  if (jx > 0 && z.meX < z.camMax + 128 - 12 && z.meX < z.worldLen) { z.meX += 2; z.dir = false; }
  if (jx < 0 && z.meX > z.cam) { z.meX -= 2; z.dir = true; }
  if (z.alive == 0 && z.stage * 120 < z.worldLen && z.meX > z.camMax + 100) { z.stage++; z.camMax += 120; zbWave(); }
  z.cam = clampi(z.meX - 56, 0, z.camMax);
  if (gPress & K_B) z.reload = true;
  if (z.reload) { if (z.ammo < 6) z.ammo++; else z.reload = false; }
  if ((gPress & K_A) && z.ammo > 0 && !z.reload) {
    z.ammo--; snd(B_1500_15); z.flash = 2;
    int16_t bd = 999; int8_t t = -1;
    for (uint8_t i = 0; i < z.n; i++) {
      ZombE &e = z.z[i]; int16_t d = z.dir ? z.meX - e.x : e.x - z.meX;
      if (e.state != 6 && d > 0 && d < bd && iabs((int16_t)e.y - z.meY) < 9) { bd = d; t = i; }
    }
    if (t >= 0) {
      ZombE &e = z.z[t];
      if (e.state != 5) {
        if (--e.life <= 0) { e.state = 6; z.alive--; snd(B_300_60); } else { e.state = 5; e.timer = 7; }
      }
    }
  }
  for (uint8_t i = 0; i < z.n; i++) {
    ZombE &e = z.z[i];
    if (e.state == 6) continue;
    if (e.timer) { e.timer--; if (e.state == 5 && !e.timer) e.state = 1; }
    else {
      uint8_t st = e.type == 2 ? 2 : 1;
      e.timer = e.type == 3 ? (e.life > 14 ? 10 : (e.life > 10 ? 6 : 3)) : (e.type == 2 ? 1 : 2);
      if (e.x >= z.meX) { e.x -= st; e.dir = 0; } else { e.x += st; e.dir = 1; }
      if (iabs(e.x - z.meX) < 15) e.y += (e.y < z.meY) ? 1 : -1;
    }
    if (iabs(e.x - z.meX) < 7 && iabs((int16_t)e.y - z.meY) < 9 && e.state != 5) z.dmg++;
  }
  if (z.dmg >= 50) { z.st = 2; snd(B_130_600); }
  else if (z.meX + 16 > z.worldLen && z.alive == 0) {
    snd(B_1500_200);
    if (z.level >= 3) z.st = 3; else { z.level++; zbLevel(); }
  }
  zbDraw();
}

void zbInfo() {
  Zomb &z = *(Zomb*)gp;
  lbChr(7); lbNum(50 - z.dmg); lbStrP(F(" AM:")); lbNum(z.ammo); lbStrP(F(" L")); lbNum(z.level); lbChr('-'); lbNum(z.stage);
}

// ==========================================================================
//  GAME 11 :  R A D A R  - OLED   (ultrasonic sensor, no servo needed)
//  The sensor looks straight ahead: the real reading is drawn on the 90 deg
//  beam with a fading trail (so you can SEE objects approach / leave), plus
//  distance, closing speed and a proximity beeper.  A = freeze the sweep.
//  (the rotating sweep line is just the radar look)
// ==========================================================================
const int8_t cosT[31] PROGMEM = {64,64,64,63,63,62,61,60,58,57,55,54,52,50,48,45,43,40,38,35,32,29,26,23,20,17,13,10,7,3,0};
int8_t rCos(uint8_t i) { return i <= 30 ? (int8_t)pgm_read_byte(&cosT[i]) : -(int8_t)pgm_read_byte(&cosT[60 - i]); }
int8_t rSin(uint8_t i) { return (int8_t)pgm_read_byte(&cosT[i < 30 ? 30 - i : i - 30]); }
void rLine(uint8_t i, uint8_t len) {
  display.drawLine(64, 63, 64 + (int16_t)len * rCos(i) / 64, 63 - (int16_t)len * rSin(i) / 64, SSD1306_WHITE);
}

void radarStep() {
  Radar &r = *(Radar*)gp; uint16_t now = t16();
  if (gPress & K_A) { r.pause = !r.pause; snd(B_900_40); }
  if (now - r.tMeas >= 150) {                       // real measurement
    r.tMeas = now;
    int16_t cm = getUltrasonicDistance();
    uint8_t d = cm > 100 ? 0 : (cm < 2 ? 2 : cm);
    if (d && r.h[0]) r.vel = (int16_t)(d - r.h[0]) * 20 / 3; else r.vel = 0;
    int16_t tr = (d && r.h[2]) ? (int16_t)d - r.h[2] : 0;       // distance change over the last ~0.45 s (steadier than one sample)
    for (uint8_t k = 7; k; k--) r.h[k] = r.h[k - 1];
    r.h[0] = d;
    // LED: nothing / moving away = off; far + slow = white; otherwise green > yellow > orange > red as it gets closer
    static const uint8_t RDC[5][3] PROGMEM = { {255,255,255}, {0,255,0}, {255,200,0}, {255,70,0}, {255,0,0} };
    rdOn = d && tr < 3;
    if (rdOn) {
      uint8_t c = (d > 75 && tr > -3) ? 0 : (d > 55 ? 1 : (d > 35 ? 2 : (d > 18 ? 3 : 4)));
      rdR = pgm_read_byte(&RDC[c][0]); rdG = pgm_read_byte(&RDC[c][1]); rdB = pgm_read_byte(&RDC[c][2]);
    }
    if (d && d < 40 && tickEvery(r.tBeep, 60 + d * 8)) beep(d < 15 ? 2200 : 1500, 25);
  }
  if (now - r.tFrame < 45) return;
  r.tFrame = now;
  if (!r.pause) { r.ang += r.dir; if (r.ang >= 60) r.dir = -1; if (r.ang == 0) r.dir = 1; }
  oledBegin();
  for (uint8_t k = 1; k <= 4; k++) display.drawCircle(64, 63, k * 15, SSD1306_WHITE);
  display.drawFastHLine(4, 63, 121, SSD1306_WHITE);
  for (uint8_t i = 10; i < 60; i += 10) rLine(i, 60);
  rLine(r.ang, 60);
  for (uint8_t k = 1; k <= 2; k++) {                // fading trail behind the sweep
    int16_t t = (int16_t)r.ang - r.dir * 2 * k;
    rLine(t < 0 ? 0 : (t > 60 ? 60 : t), 60 - k * 15);
  }
  for (uint8_t k = 7; k != 255; k--) if (r.h[k]) {            // trail (old -> new)
    int16_t rad = (int16_t)r.h[k] * 60 / 100;
    if (k == 0) {
      for (uint8_t i = 26; i <= 34; i++) display.drawPixel(64 + rad * rCos(i) / 64, 63 - rad * rSin(i) / 64, SSD1306_WHITE);
      display.fillCircle(64, 63 - rad, 3, SSD1306_WHITE);
    } else if (k < 4) display.fillCircle(64, 63 - rad, 1, SSD1306_WHITE);
    else display.drawPixel(64, 63 - rad, SSD1306_WHITE);
  }
  display.fillRect(0, 0, 128, 9, SSD1306_BLACK);
  display.setCursor(0, 0);
  if (r.h[0]) {
    display.print(F("D ")); display.print(r.h[0]); display.print(FS(FS_12));
    display.setCursor(66, 0);
    if (r.vel < -3) display.print(F("<< ")); else if (r.vel > 3) display.print(F(">> "));
    display.print(r.vel); display.print(F("cm/s"));
  } else display.print(F("NO TARGET (>1m)"));
  if (r.pause) { T(104, 56, F("HOLD")); }
  oledEnd();
}

void radarInfo() {
  Radar &r = *(Radar*)gp;
  lbStrP(F("RADAR ")); if (r.h[0]) { lbNum(r.h[0]); lbStrP(FS(FS_12)); } else lbStrP(F("clear"));
}


// ==========================================================================
//  GAME FRAMEWORK : start / step / exit  (+ LCD line 2 for OLED games)
// ==========================================================================
// ---- SCREEN SAVER options.  Flash is the limit, so the default is the small version:
//      starts after 5 s idle on menu screens, shows bouncing game shapes (OLED only).
//      SS_MENU 1 adds Settings > Screen Saver (Start Time: 5/10/20/30 s/1 min, Type).
//      SS_TYPES: bit0 Shapes, bit1 Pipes, bit2 Life, bit3 Bounce (time).  Approximate flash cost:
//        menu +0.3 KB | Shapes 0.5 KB | Bounce 0.25 KB | Pipes 0.35 KB | Life 0.6 KB
//      Full saver (SS_MENU 1, SS_TYPES 15) only fits if Catcher and Pong are switched off:
//      set GAMES_ENABLED to 0x6F7.
#ifndef SS_MENU
#define SS_MENU 0                          // 1 = Settings > Screen Saver menu (start time + type); 0 = fixed 5 s / Shapes
#endif
#ifndef SS_TYPES
#define SS_TYPES 1                         // enabled savers: bit0 Shapes, bit1 Pipes, bit2 Life, bit3 Bounce
#endif
#if SS_MENU
uint8_t ssTime = 3, ssType = 0;            // start time index (5/10/20/30/60 s), saver type
#define SS_LABELS "Screen Saver\0Start Time\0Type\0" "5 s\0" "10 s\0" "20 s\0" "30 s\0" "1 min\0" "Shapes\0Pipes\0Life\0Bounce"
#else
const uint8_t ssTime = 1, ssType = 0;      // fixed: starts after 5 s, bouncing shapes
#define SS_LABELS ""
#endif
bool ssOn = false;
uint16_t ssAct = 0;                        // time of the last user input

uint8_t activeGame = 0;
uint32_t lcdSig = 0xFFFFFFFFUL;

void gameInfoLcd() {                       // fills lcdBuf for the active OLED game
  lbStart();
  switch (activeGame) {
    case G_MAZE:  if (ON(G_MAZE))  mazeInfo();  break;
    case G_SURV:  if (ON(G_SURV))  svInfo();    break;
    case G_FIGHT: if (ON(G_FIGHT)) fightInfo(); break;
    case G_XWING: if (ON(G_XWING)) xwInfo();    break;
    case G_PONG:  if (ON(G_PONG))  pongInfo();  break;
    case G_ZOMB:  if (ON(G_ZOMB))  zbInfo();    break;
    case G_RADAR: if (ON(G_RADAR)) radarInfo(); break;
    default: break;
  }
  lbEnd();
}

void gameStep() {
  switch (activeGame) {
    case G_SPACE:  if (ON(G_SPACE))  spaceStep(); break;
    case G_JUMPER: if (ON(G_JUMPER)) dinoStep();  break;
    case G_RANDOM: if (ON(G_RANDOM)) randStep();  break;
    case G_CATCH:  if (ON(G_CATCH))  catchStep(); break;
    case G_RADAR:  if (ON(G_RADAR))  radarStep(); break;
    case G_MAZE:   if (ON(G_MAZE))   mazeStep();  break;
    case G_SURV:   if (ON(G_SURV))   svStep();    break;
    case G_FIGHT:  if (ON(G_FIGHT))  fightStep(); break;
    case G_XWING:  if (ON(G_XWING))  xwStep();    break;
    case G_PONG:   if (ON(G_PONG))   pongStep();  break;
    case G_ZOMB:   if (ON(G_ZOMB))   zbStep();    break;
    default: break;
  }
}

// ==========================================================================
//  OS SHELL : screens, menus, tiles
// ==========================================================================
enum : uint8_t {
  S_HOME, S_SETTINGS, S_MODS, S_GAMES,                 // main tiles 0..2 -> screens 1..3
  S_TIME, S_DISP, S_RGB, S_LIGHT, S_MIXER, S_LCDG, S_OLEDG, S_SETTIME, S_RUN, S_SAVER
};
const uint8_t PARENT[14] PROGMEM = { 0, 0, 0, 0, S_SETTINGS, S_SETTINGS, S_MODS, S_MODS, S_MODS, S_GAMES, S_GAMES, S_TIME, 0, S_SETTINGS };
const uint8_t TITLE[14]  PROGMEM = { 255, 23, 24, 25, 0, 3, 8, 10, 11, 12, 13, 4, 255, 43 };
const uint8_t LBASE[14]  PROGMEM = { 0, 0, 9, 13, 5, 7, 0, 0, 0, 15, 18, 0, 0, 24 };
const uint8_t LCNT[14]   PROGMEM = { 0, 4 + SS_MENU, 4, 2, 2, 2, 0, 0, 0, 3, 6, 0, 0, 2 };
const uint8_t LST[26]    PROGMEM = { 0,1,2,3,43, 4,5, 6,7, 8,9,10,11, 12,13, 14,15,16, 17,18,19,20,21,22, 44,45 };
const uint8_t GMAP[9]    PROGMEM = { G_SPACE, G_JUMPER, G_CATCH, G_MAZE, G_SURV, G_FIGHT, G_XWING, G_PONG, G_ZOMB };

const char LBL[] PROGMEM =
  "Time\0Temp Format\0Click Sound\0Display Power\0Set Time\0Time Format\0LCD Backlight\0OLED Screen\0"
  "RGB Lighting\0Radar\0Light Meter\0Sound Mixer\0LCD Games\0OLED Games\0Space Run\0Jumper\0Catcher\0"
  "Maze Runner\0Survivor\0Street Uno\0X-Wing Fighter\0Pong Solo\0Zombie Escape\0Settings\0Modules\0Games\0Random\0"
  "MODE: [CADET]\0MODE: [VANGUARD]\0MODE: [APEXRUSH]\0High HP / Easy\0Standard Rules\0Fatal Damage!\0"
  "DMG: +5 Pts\0SPD: +20% Boost\0SHD: +20 Cap Pts\0HULL: +30 HP Fix\0"
  "BEAM OUTPUT++\0KINETIC MATRIX+\0REGEN SPEED UP\0SYSTEM RESTORED\0UNITS DESTROYED\0SURVIVED LVL: \0" SS_LABELS;

uint8_t scr = S_HOME, runParent = S_HOME;
uint8_t selMem[14];
uint8_t lstIds[8], lstN = 0;
bool    dirty = true, rgbEdit = false;
int16_t lcd2id = -1;
int8_t  nx, ny;
uint8_t ed[4], edF;

const uint16_t SS_MS[5] PROGMEM = { 5000, 10000, 20000, 30000, 60000 };


uint8_t label(uint8_t id, char* d) {        // copy label #id to d, returns its length
  const char* p = LBL;
  while (id) if (!pgm_read_byte(p++)) id--;
  uint8_t n = 0; char c;
  while ((c = pgm_read_byte(p++)) && n < 16) d[n++] = c;
  d[n] = 0;
  return n;
}

uint8_t gameOf(uint8_t id) {                 // label id -> game id (255 = not a game)
  if (id == 9) return G_RADAR;
  if (id >= 14 && id <= 22) return pgm_read_byte(&GMAP[id - 14]);
  return 255;
}

void loadList(uint8_t s) {
  uint8_t base = pgm_read_byte(&LBASE[s]), n = pgm_read_byte(&LCNT[s]);
  lstN = 0;
  for (uint8_t i = 0; i < n; i++) {
    uint8_t id = pgm_read_byte(&LST[base + i]), g = gameOf(id);
    if (g == 255 || ON(g)) lstIds[lstN++] = id;      // games that are not compiled in are hidden
  }
  if (n && selMem[s] >= lstN) selMem[s] = lstN ? lstN - 1 : 0;
}

void go(uint8_t s) {
  if (scr == S_MIXER) noTone(BUZZER_PIN);
  scr = s; dirty = true; lcd2id = -1; rgbEdit = false; ssAct = t16();
  loadList(s);
}

void click() { if (buttonClickSound) snd(B_1200_40); }

void gameStart(uint8_t id) {
  activeGame = id; scr = S_RUN;
  oledScreenOn = true;
  noTone(BUZZER_PIN);
  memset(&G, 0, sizeof(G));
  gKeys = ((~PIND >> 2) & 7) | ((PINB & 1) << 3);    // keys already held do not count as presses
  gPress = 0; gExit = false; gAbT = 0; gNoClock = false; svTop = 0xFF; rdOn = false;
  rngS = (analogRead(PIN_LIGHT) + millis()) | 1;
  lcdPrev[0] = 0;
  if (IS_OLED_GAME(id)) {                            // OLED game: LCD keeps status line
    createCharFromProgmem(7, gl_heart);
    lcd.setCursor(0, 1); lcd.print(F("                "));
  }
  switch (id) {
    case G_SPACE:  if (ON(G_SPACE))  spaceInit(); break;
    case G_JUMPER: if (ON(G_JUMPER)) dinoInit();  break;
    case G_RANDOM: if (ON(G_RANDOM)) randInit();  break;
    case G_CATCH:  if (ON(G_CATCH))  catchInit(); break;
    case G_RADAR:  if (ON(G_RADAR))  G.rd.dir = 1; break;
    case G_MAZE:   if (ON(G_MAZE))   mazeStart(); break;
    case G_SURV:   if (ON(G_SURV))   G.sv.diff = 1; break;
    case G_PONG:   if (ON(G_PONG))   pongInit();  break;
    case G_ZOMB:   if (ON(G_ZOMB)) { G.zb.level = 1; zbLevel(); } break;
    default: break;
  }
}

void runGame(uint8_t g, uint8_t parent) { runParent = parent; gameStart(g); }

void leaveGame(uint8_t to) {
  noTone(BUZZER_PIN);
  lcd.clear(); loadOsChars(); lcdSig = 0xFFFFFFFFUL; gNoClock = false; rdOn = false;
  go(to);
}

// ---------- LCD ----------
void lcd2d(uint8_t n) { if (n < 10) lcd.print('0'); lcd.print(n); }

void lcdStatus() {
  uint8_t t = tempDisp();
  uint32_t sig = ((uint32_t)clkH * 60 + clkM) | ((uint32_t)t << 11) | ((uint32_t)humPct << 19) |
                 ((uint32_t)isFahrenheit << 27) | ((uint32_t)is24HourMode << 28);
  if (sig == lcdSig) return;
  lcdSig = sig;
  uint8_t h = hourDisp();
  lcd.setCursor(0, 0);
  if (is24HourMode) { lcdW(6); if (h < 10) lcd.print('0'); } else if (h < 10) lcd.print(' ');
  lcd.print(h); lcd.print(':'); lcd2d(clkM);
  if (!is24HourMode) lcdW(clkPM() ? 1 : 0);
  lcd.print(' ');
  lcdW(2); lcd2d(t); lcdW(isFahrenheit ? 4 : 3);
  if (t < 100) lcd.print(' ');
  lcdW(5); lcd2d(humPct); lcd.print('%');
}

uint8_t curLabel() {
  switch (scr) {
    case S_HOME:    return 23 + selMem[S_HOME];
    case S_RGB:     return 8;
    case S_LIGHT:   return 10;
    case S_MIXER:   return 11;
    case S_SETTIME: return 4;
    default:        return lstIds[selMem[scr]];
  }
}

void lcdRow(uint8_t row, uint8_t id) {
  char b[17]; uint8_t n = label(id, b);
  lcd.setCursor(0, row); lcd.print(b);
  for (; n < 16; n++) lcd.print(' ');
}

void lcdLine2() {
  uint8_t id = curLabel();
  if (id == lcd2id) return;
  lcd2id = id;
  lcdRow(1, id);
}

// ---------- OLED helpers ----------

void titleBar(uint8_t id) {
  char b[17]; uint8_t n = label(id, b);
  display.setCursor((128 - 6 * n) / 2, 1);
  display.print(b);
  display.drawFastHLine(0, 10, 128, SSD1306_WHITE);
}

const uint8_t ICONS[128] PROGMEM = { 0x01, 0x80, 0x31, 0x8C, 0x7B, 0xDE, 0x3F, 0xFC, 0x1F, 0xF8, 0x3C, 0x3C, 0x38, 0x1C, 0xE0, 0x07, 0xE0, 0x07, 0x38, 0x1C, 0x3C, 0x3C, 0x1F, 0xF8, 0x3F, 0xFC, 0x7B, 0xDE, 0x31, 0x8C, 0x01, 0x80, 0x00, 0x00, 0x09, 0x20, 0x09, 0x20, 0x1F, 0xF8, 0x10, 0x08, 0xF3, 0xCF, 0x13, 0xC8, 0xF3, 0xCF, 0x13, 0xC8, 0xF0, 0x0F, 0x10, 0x08, 0x1F, 0xF8, 0x09, 0x20, 0x09, 0x20, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x3F, 0xFC, 0x40, 0x02, 0x80, 0x01, 0x84, 0x11, 0x8E, 0x29, 0x84, 0x11, 0x80, 0x01, 0x80, 0x01, 0x43, 0xC2, 0x3C, 0x3C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x7F, 0xFE, 0x80, 0x01, 0x80, 0x01, 0x8C, 0x31, 0x8C, 0x31, 0x80, 0x01, 0x80, 0xC1, 0x80, 0xC1, 0x80, 0x01, 0x8C, 0x31, 0x8C, 0x31, 0x80, 0x01, 0x80, 0x01, 0x7F, 0xFE, 0x00, 0x00 };

void drawHome() {                                       // smartwatch-style 2x2 tiles
  oledBegin();
  for (uint8_t i = 0; i < 4; i++) {
    int16_t x = 2 + (i & 1) * 63, y = 2 + (i >> 1) * 31;
    uint8_t on = (i == selMem[S_HOME]), c = on ? 0 : 1;
    if (on) display.fillRect(x, y, 61, 29, 1); else display.drawRect(x, y, 61, 29, 1);
    for (uint8_t k = 0; k < 4; k++) display.drawPixel(x + (k & 1) * 60, y + (k >> 1) * 28, 0);   // rounded corners
    display.drawBitmap(x + 22, y + 2, ICONS + i * 32, 16, 16, c);
    char b[17]; uint8_t n = label(23 + i, b);
    display.setTextColor(c);
    display.setCursor(x + (61 - 6 * n) / 2, y + 20);
    display.print(b);
  }
  oledEnd();
}

void drawVal(uint8_t id, int16_t y, uint8_t c) {
  const __FlashStringHelper* v; uint8_t n; char sb[17];
  switch (id) {
    case 1: v = isFahrenheit ? F("F") : F("C"); n = 1; break;
    case 2: if (buttonClickSound) { v = FS(FS_11); n = 2; } else { v = FS(FS_8); n = 3; } break;
    case 5: v = is24HourMode ? F("24h") : F("12h"); n = 3; break;
    case 6: if (lcdBacklightOn) { v = FS(FS_11); n = 2; } else { v = FS(FS_8); n = 3; } break;
    case 7: if (oledScreenOn) { v = FS(FS_11); n = 2; } else { v = FS(FS_8); n = 3; } break;
#if SS_MENU
    case 44: n = label(46 + ssTime, sb); v = 0; break;
    case 45: n = label(51 + ssType, sb); v = 0; break;
#endif
    default: return;
  }
  display.setTextColor(c);
  display.setCursor(120 - 6 * n, y);
  if (v) display.print(v); else display.print(sb);
}

void drawList() {
  oledBegin();
  titleBar(pgm_read_byte(&TITLE[scr]));
  uint8_t sel = selMem[scr], top = sel > 3 ? sel - 3 : 0;
  for (uint8_t i = 0; i < 4 && top + i < lstN; i++) {
    uint8_t idx = top + i, id = lstIds[idx], c = (idx == sel) ? 0 : 1;
    int16_t y = 13 + i * 13;
    if (!c) display.fillRect(1, y - 1, 120, 12, 1);
    display.setTextColor(c);
    char b[17]; label(id, b);
    display.setCursor(6, y + 1); display.print(b);
    drawVal(id, y + 1, c);
  }
  if (lstN > 4) {                                       // scroll bar
    display.drawFastVLine(126, 12, 52, 1);
    display.fillRect(125, 12 + (uint16_t)sel * 44 / (lstN - 1), 3, 8, 1);
  }
  oledEnd();
}

void drawSetTime() {
  oledBegin(); titleBar(4);
  display.setTextSize(2);
  static const uint8_t fx[4] PROGMEM = { 2, 38, 74, 104 };
  for (uint8_t f = 0; f < 4; f++) {
    int16_t x = pgm_read_byte(&fx[f]);
    uint8_t c = (f == edF) ? 0 : 1;
    if (!c) display.fillRect(x - 1, 20, 26, 17, 1);
    display.setTextColor(c); display.setCursor(x, 22);
    if (f == 3) display.print(ed[3] ? F("PM") : F("AM"));
    else print2digit(ed[f]);
  }
  display.setTextColor(1);
  TC(26, 22, ':'); TC(62, 22, ':');
  display.setTextSize(1);
  T(4, 50, F("A:save  B:cancel"));
  oledEnd();
}

void drawRGB() {
  oledBegin(); titleBar(8);
  uint8_t sel = selMem[S_RGB];
  for (uint8_t c = 0; c < 3; c++) {
    uint8_t v = c == 0 ? rVal : (c == 1 ? gVal : bVal);
    int16_t y = 14 + c * 13;
    T(0, y, sel == c ? (rgbEdit ? F(">>") : FS(FS_10)) : FS(FS_9));
    display.print(c == 0 ? 'R' : (c == 1 ? 'G' : 'B'));
    display.drawRect(26, y, 74, 8, 1);
    display.fillRect(27, y + 1, (uint16_t)v * 72 / 255, 6, 1);
    TI(104, y, v);
  }
  if (rVal || gVal || bVal) {
    T(0, 54, sel == 3 ? FS(FS_10) : FS(FS_9));
    display.print(ledOff ? F("[ TURN ON ]") : F("[ TURN OFF ]"));
  }
  oledEnd();
}

void drawLight() {
  uint16_t light = analogRead(PIN_LIGHT);
  oledBegin(); titleBar(10);
  T(0, 22, F("Level: ")); display.print((uint8_t)((light * 25) >> 8)); display.print('%');
  display.drawRect(0, 48, 128, 12, 1);
  display.fillRect(2, 50, (light * 31) >> 8, 8, 1);
  oledEnd();
}

void drawMixer(uint16_t f) {
  oledBegin(); titleBar(11);
  display.setTextSize(2); TI(0, 32, f); display.setTextSize(1); display.print(F(" Hz"));
  oledEnd();
}

// ---------- actions ----------
void activate() {
  uint8_t id = lstIds[selMem[scr]], g = gameOf(id);
  if (g != 255) { runGame(g, scr); return; }
  switch (id) {
    case 0:  go(S_TIME); break;
    case 1:  isFahrenheit = !isFahrenheit; break;
    case 2:  buttonClickSound = !buttonClickSound; break;
    case 3:  go(S_DISP); break;
    case 4:
      ed[0] = hourDisp12(); ed[1] = clkM; ed[2] = clkS; ed[3] = clkPM(); edF = 0;
      go(S_SETTIME); break;
    case 5:  is24HourMode = !is24HourMode; break;
    case 6:  lcdBacklightOn = !lcdBacklightOn; if (lcdBacklightOn) lcd.backlight(); else lcd.noBacklight(); break;
    case 7:  oledScreenOn = false; display.clearDisplay(); oledEnd(); display.power(false); break;
    case 8:  go(S_RGB); break;
    case 10: go(S_LIGHT); break;
    case 11: go(S_MIXER); break;
    case 12: go(S_LCDG); break;
#if SS_MENU
    case 43: go(S_SAVER); break;
    case 44: ssTime = ssTime < 4 ? ssTime + 1 : 0; break;
    case 45: do ssType = (ssType + 1) & 3; while (!((SS_TYPES >> ssType) & 1)); break;
#endif
    case 13: go(S_OLEDG); break;
  }
  dirty = true;
}

void navPoll(uint16_t rep) {                      // first step at once, then 450 ms pause, then repeat every `rep` ms
  static uint16_t t; static int8_t px, py; static bool fast;
  nx = ny = 0;
  int vx = analogRead(PIN_VRX), vy = analogRead(PIN_VRY);                 // same dead-zone as the original firmware
  int8_t x = vx < 312 ? -1 : (vx > 712 ? 1 : 0), y = vy < 312 ? -1 : (vy > 712 ? 1 : 0);
  if (x != px || y != py) { px = x; py = y; fast = false; if (x || y) { nx = x; ny = y; t = millis(); } return; }
  if ((x || y) && (uint16_t)((uint16_t)millis() - t) >= (fast ? rep : 450)) { nx = x; ny = y; t = millis(); fast = true; }
}

// Keeps the LCD healthy.  A single dropped I2C byte can leave a 4-bit LCD out of step (garbage text),
// and the text is only rewritten when it changes - so: re-initialise right after any I2C error and,
// as a safety net, every 3 s (custom characters every ~12 s), then force a redraw of all LCD text.
void lcdHeal() {
  static uint16_t t; static uint8_t n;
  if (!Lcd::bad && (uint16_t)((uint16_t)millis() - t) < 3000) return;
  t = millis();
  lcd.resync();                                              // does not touch what is on screen
  if (scr == S_RUN && !IS_OLED_GAME(activeGame)) return;     // LCD games own the screen and their own characters
  if (!(n++ & 3)) { loadOsChars(); if (scr == S_RUN) createCharFromProgmem(7, gl_heart); }
  lcdSig = 0xFFFFFFFFUL; lcd2id = -1; lcdPrev[0] = 0; svTop = 0xFF;
}

void goHome() {
  if (scr == S_RUN) leaveGame(S_HOME);
  else { noTone(BUZZER_PIN); lcd.clear(); loadOsChars(); lcdSig = 0xFFFFFFFFUL; go(S_HOME); }
  selMem[S_HOME] = 0; lcd2id = -1;
  snd(B_1500_100);
}

// ==========================================================================
//  SCREEN SAVER  (OLED only - the LCD keeps showing its normal text)
//  Starts after the chosen idle time on menu screens; any input wakes it.
// ==========================================================================
#if SS_TYPES & 1
int8_t sh[4][4];                                           // bouncing shapes: x, y, dx, dy (loaded from a table)
#endif
struct SsMem {                                             // other savers live in the game memory block
  union {
    struct { int16_t x, y; int8_t dx, dy; } bn;
    struct { int8_t x, y, dir; uint16_t n; } pp;
    struct { uint8_t g[100]; uint16_t gen; } lf;                 // Life: 40 x 20 cells
  };
};
static_assert(sizeof(SsMem) <= sizeof(GameMem), "screen saver memory does not fit in the game memory block");

void ssInit() {
  display.clearDisplay();
#if SS_TYPES & 1
  if (ssType == 0) {
    static const int8_t SH0[16] PROGMEM = { 20,50,80,108,  18,42,14,40,  1,-2,2,-1,  1,1,-1,2 };   // x, y, dx, dy
    for (uint8_t i = 0; i < 16; i++) ((int8_t*)sh)[i] = pgm_read_byte(&SH0[i]);
  }
#endif
#if SS_TYPES & 14
  SsMem &m = *(SsMem*)gp;
  memset(gp, 0, sizeof(SsMem));
#endif
#if SS_TYPES & 2
  if (ssType == 1) { m.pp.x = 64; m.pp.y = 32; m.pp.dir = rnd(0, 4); }
#endif
#if SS_TYPES & 4
  if (ssType == 2) for (uint8_t cy = 0; cy < 20; cy++) for (uint8_t cx = 0; cx < 40; cx++)
    if (!rnd(0, 4)) display.fillRect(4 + cx * 3, 2 + cy * 3, 3, 3, 1);
#endif
#if SS_TYPES & 8
  if (ssType == 3) { m.bn.x = rnd(0, 60); m.bn.y = rnd(0, 48); m.bn.dx = 1; m.bn.dy = 1; }
#endif
  oledEnd();
}

void ssFrame() {
  static uint16_t t;
  if (!tickEvery(t, 60)) return;
#if SS_TYPES & 14
  SsMem &m = *(SsMem*)gp;
#endif
#if SS_TYPES & 1
  if (ssType == 0) {                                          // bouncing shapes (outlines taken from the games)
    oledBegin();
    for (uint8_t i = 0; i < 4; i++) {
      int8_t x = sh[0][i] += sh[2][i], y = sh[1][i] += sh[3][i];
      if (x < 8 || x > 119) sh[2][i] = -sh[2][i];
      if (y < 8 || y > 55) sh[3][i] = -sh[3][i];
      switch (i) {
        case 0: display.drawTriangle(x, y - 6, x - 6, y + 5, x + 6, y + 5, 1); break;
        case 1: display.drawRect(x - 5, y - 5, 11, 11, 1); break;
        case 2: display.drawCircle(x, y, 6, 1); break;
        default: display.fillCircle(x, y, 4, 1);
      }
    }
  }
#endif
#if SS_TYPES & 2
  if (ssType == 1) {                                          // pipes: a pipe wanders and turns, filling the screen
    for (uint8_t k = 0; k < 4; k++) {
      uint8_t d = m.pp.dir;
      if (!rnd(0, 7)) d = m.pp.dir = (d + (rnd(0, 2) ? 1 : 3)) & 3;
      m.pp.x += (d & 1) ? 0 : 2 - d * 2;
      m.pp.y += (d & 1) ? 2 - (d - 1) * 2 : 0;
      if (m.pp.x < 3 || m.pp.x > 124 || m.pp.y < 3 || m.pp.y > 60) {   // hit the edge: start a new pipe
        m.pp.x = rnd(10, 118); m.pp.y = rnd(10, 54); m.pp.dir = rnd(0, 4);
      } else display.fillRect(m.pp.x - 1, m.pp.y - 1, 3, 3, 1);
      if (++m.pp.n > 900) { m.pp.n = 0; display.clearDisplay(); }
    }
  }
#endif
#if SS_TYPES & 4
  if (ssType == 2) {                                          // Conway's Game of Life, 40 x 20 cells (3x3 pixels each)
    uint16_t pop = 0;
    for (uint8_t cy = 0; cy < 20; cy++) for (uint8_t cx = 0; cx < 40; cx++) {
      uint8_t n = 0;
      for (int8_t dy = -1; dy <= 1; dy++) for (int8_t dx = -1; dx <= 1; dx++)
        if (dx | dy) n += display.getPixel(4 + ((cx + dx + 40) % 40) * 3, 2 + ((cy + dy + 20) % 20) * 3);
      uint8_t alive = display.getPixel(4 + cx * 3, 2 + cy * 3), nb = n == 3 || (alive && n == 2);
      uint16_t i = cy * 40 + cx;
      if (nb) { m.lf.g[i >> 3] |= 1 << (i & 7); pop++; } else m.lf.g[i >> 3] &= ~(1 << (i & 7));
    }
    display.clearDisplay();
    for (uint8_t cy = 0; cy < 20; cy++) for (uint8_t cx = 0; cx < 40; cx++) {
      uint16_t i = cy * 40 + cx;
      if (m.lf.g[i >> 3] & (1 << (i & 7))) display.fillRect(4 + cx * 3, 2 + cy * 3, 3, 3, 1);
    }
    if (++m.lf.gen > 400 || pop < 8) ssInit();               // reseed when it dies out / gets stale
  }
#endif
#if SS_TYPES & 8
  if (ssType == 3) {                                          // the current time bouncing around like a DVD logo
    oledBegin();
    m.bn.x += m.bn.dx; m.bn.y += m.bn.dy;
    if (m.bn.x < 0 || m.bn.x > 68) m.bn.dx = -m.bn.dx;
    if (m.bn.y < 0 || m.bn.y > 48) m.bn.dy = -m.bn.dy;
    display.setTextSize(2); display.setCursor(m.bn.x, m.bn.y);
    print2digit(hourDisp()); display.print(':'); print2digit(clkM);
  }
#endif
  oledEnd();
}

// returns true while the saver owns this pass through loop()
bool ssTick(bool input) {
  if (input) ssAct = t16();                                  // any input = activity
  if (ssOn) {
    if (input) { ssOn = false; dirty = true; return true; }  // wake up; that input is swallowed
    lcdStatus(); lcdLine2(); ssFrame();                      // the LCD keeps working normally
    return true;
  }
  if (oledScreenOn && ((0x263F >> scr) & 1) && (uint16_t)(t16() - ssAct) >= pgm_read_word(&SS_MS[ssTime])) { ssOn = true; ssInit(); return true; }
  return false;
}

void setup() {
  gp = &G;
  twiInit();
  DDRD |= _BV(TRIG_PIN);                 // ultrasonic trigger
  PORTD |= 0x1C | _BV(DHT_BIT);          // pull-ups: SW, A, B and DHT line
  DDRB |= 0x1E;                          // RGB (D9-D11) + buzzer (D12)
  TCCR2B = _BV(CS20);                    // Timer2 at full speed: 31 kHz LED PWM and the buzzer's sample clock
  turnOffRGB();

  if (display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    oledBegin(); display.setTextSize(2);
    T(22, 24, F("UNO OS"));
    oledEnd();
  }
  lcd.init(); lcd.backlight(); loadOsChars();
  dly(600);
  lcd.clear();
  clkMs = millis();
  rngS = analogRead(PIN_LIGHT) | 0x100;
  go(S_HOME);
}

void loop() {
  static uint16_t tRgb, tLive;
  if (!gHold) gPress = 0;                                  // presses are consumed every pass ...
  gHold = false;                                           // ... unless a game is waiting for its next frame
  clockTick(); dhtTick(); pollKeys(); touchUpdate(); lcdHeal();
  if ((uint16_t)((uint16_t)millis() - tRgb) >= 50) { tRgb = millis(); applyRGB(); }

  if (evHome) { oledScreenOn = true; ssOn = false; display.power(true); goHome(); return; }

  // ---------------- a game / the radar is running ----------------
  if (scr == S_RUN) {
    if (evDouble) gExit = true;                       // double-tap = back out of the game
    if (gExit) { leaveGame(runParent); return; }
    gameStep();
    if (IS_OLED_GAME(activeGame)) {
      if (!gNoClock) lcdStatus();
      static uint16_t tInfo;
      if (tickEvery(tInfo, 250)) gameInfoLcd();
    }
    return;
  }

  // ---------------- menus ----------------
  navPoll(scr == S_SETTIME || scr == S_RGB ? 150 : 300);
  bool sel = (gPress & (K_A | K_SW)) || evTap;
  bool bk  = (gPress & K_B) || evDouble;

  if (!oledScreenOn) {                                // any input wakes the OLED and is swallowed
    if (sel || bk || nx || ny) { oledScreenOn = true; display.power(true); dirty = true; click(); }
    lcdStatus();
    return;
  }
  if (ssTick(sel || bk || nx || ny)) return;                 // screen saver (starts / runs / wakes)
  if (sel || bk || nx || ny) click();

  uint8_t &cur = selMem[scr];
  if (bk && scr != S_HOME) {
    go(pgm_read_byte(&PARENT[scr]));
  } else switch (scr) {
    case S_HOME:
      if (nx) { cur ^= 1; dirty = true; }
      if (ny) { cur ^= 2; dirty = true; }
      if (sel) { if (cur == 3) runGame(G_RANDOM, S_HOME); else go(1 + cur); }
      break;
    case S_RGB: {
      uint8_t n = (rVal || gVal || bVal) ? 4 : 3;
      if (ny) { cur = (cur + n + ny) % n; }
      if (cur >= n) cur = n - 1;
      if (sel) {
        if (cur == 3) { ledOff = !ledOff; rgbEdit = false; }
        else { rgbEdit = !rgbEdit; ledOff = false; }
      }
      break;
    }
    case S_LIGHT: case S_MIXER: break;
    case S_SETTIME:
      if (nx) { edF = (edF + 4 + nx) & 3; dirty = true; }
      if (ny) {
        int8_t d = -ny;                                // joystick up = increase
        if (edF == 0) ed[0] = (ed[0] + 11 + d) % 12 + 1;
        else if (edF < 3) ed[edF] = (ed[edF] + 60 + d) % 60;
        else ed[3] ^= 1;
        dirty = true;
      }
      if (sel) {
        clkH = (ed[0] % 12) + (ed[3] ? 12 : 0); clkM = ed[1]; clkS = ed[2]; clkMs = millis();
        go(S_TIME);
      }
      break;
    default:                                           // list screens
      if (ny && lstN) { cur = (cur + lstN + ny) % lstN; dirty = true; }
      if (sel && lstN) activate();
  }

  if (scr == S_RUN) return;                          // a game was just launched: it owns both displays now
  lcdStatus();
  lcdLine2();

  if (!oledScreenOn) return;
  uint16_t now = millis();
  switch (scr) {
    case S_HOME: if (dirty) drawHome(); break;
    case S_SETTIME: if (dirty) drawSetTime(); break;
    case S_RGB:
      if (rgbEdit && !ledOff && cur < 3) {                // follow the pot smoothly (it is noisy)
        static uint16_t tPot;
        if ((uint16_t)(now - tPot) >= 40) {
          tPot = now;
          uint16_t sum = 0; analogRead(PIN_POT);          // first reading after the joystick channels is unreliable
          for (uint8_t i = 0; i < 16; i++) sum += analogRead(PIN_POT);
          uint8_t &v = cur == 0 ? rVal : (cur == 1 ? gVal : bVal);
          int16_t d = (sum >> 6) - v;
          if (d > 3 || d < -3) v += d / 4;                // dead-band + glide instead of jumping
        }
      }
      if (now - tLive >= 60 || sel || ny) { tLive = now; drawRGB(); }
      break;
    case S_LIGHT: if (now - tLive >= 150) { tLive = now; drawLight(); } break;
    case S_MIXER: {
      static uint16_t lastF;
      if (now - tLive >= 60) {
        tLive = now;
        uint16_t p = analogRead(PIN_POT), f = 200 + p + (p >> 1) + (p >> 2);     // 200..1990 Hz
        if (iabs((int)f - (int)lastF) > 2 || !(TIMSK2 & _BV(TOIE2))) { tone(BUZZER_PIN, f, 0); lastF = f; }
        drawMixer(f);
      }
      break;
    }
    default: if (dirty) drawList();
  }
  dirty = false;
}
