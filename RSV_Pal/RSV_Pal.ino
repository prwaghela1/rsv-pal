// RSV-Pal  |  ME522 Group M6  |  ST7735S TFT + KY-040 encoder + LDR + pot/servo
// Version: Step 15 (= Step 14 + buzzer: beep on menu select, short tune when a book ends)

#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <SPI.h>
#include <Servo.h>
#include <EEPROM.h>

// ---------- Pins ----------
#define TFT_CS   10
#define TFT_DC   8
#define TFT_RST  7
#define TFT_BL   5          // backlight: always fully ON
#define ENC_CLK  2
#define ENC_DT   3
#define ENC_SW   4
#define POT_PIN  A0
#define LDR_PIN  A1
#define SERVO_PIN 9
#define BUZZER_PIN A2      // piezo buzzer: + leg to A2, - leg to GND

#define SPI_SPEED 8000000     // 8 MHz (12000000 also tested clean)


// Builds a screen color from normal 0-255 red, green, blue values
#define RGB(r, g, b) ((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3))

Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_RST);
GFXcanvas16* canvas;          // invisible drawing area in memory
const int STRIP_H = 32;       // height of that drawing area
Servo tilt;

int W, H;               // screen width and height
int ui;                 // menu text size
int rowTop, rowGap;     // menu row layout
int focusX;             // the fixed spot your eye looks at
int wordY;              // top of the word strip on screen

// ================= BUILT-IN BOOKS =================
const char bookWelcome[] =
  "Welcome to RSV-Pal. Words appear one at a time, so your eyes can stay still. "
  "The red letter is where your eye should rest. Turn the knob to change the speed. "
  "Press the knob to pause. Hold the knob to save your place and go back. "
  "Choose Resume on the home screen to continue where you stopped. "
  "Happy reading!";

const char bookRobot[] =
  "Once upon a time, a small robot learned to read one word at a time. "
  "At first it was slow, but every day it read a little faster. "
  "Soon it could read whole books before its battery ran out. The End.";

// Alice's Adventures in Wonderland, Lewis Carroll, 1865 (public domain), opening of Chapter 1
const char bookAlice[] =
  "Alice was beginning to get very tired of sitting by her sister on the bank, "
  "and of having nothing to do: once or twice she had peeped into the book her sister "
  "was reading, but it had no pictures or conversations in it, \"and what is the use "
  "of a book,\" thought Alice \"without pictures or conversations?\" "
  "So she was considering in her own mind (as well as she could, for the hot day made "
  "her feel very sleepy and stupid), whether the pleasure of making a daisy-chain would "
  "be worth the trouble of getting up and picking the daisies, when suddenly a White "
  "Rabbit with pink eyes ran close by her. "
  "There was nothing so very remarkable in that; nor did Alice think it so very much out "
  "of the way to hear the Rabbit say to itself, \"Oh dear! Oh dear! I shall be late!\" "
  "(when she thought it over afterwards, it occurred to her that she ought to have "
  "wondered at this, but at the time it all seemed quite natural); but when the Rabbit "
  "actually took a watch out of its waistcoat-pocket, and looked at it, and then hurried "
  "on, Alice started to her feet, for it flashed across her mind that she had never "
  "before seen a rabbit with either a waistcoat-pocket, or a watch to take out of it, "
  "and burning with curiosity, she ran across the field after it, and fortunately was "
  "just in time to see it pop down a large rabbit-hole under the hedge. "
  "In another moment down went Alice after it, never once considering how in the world "
  "she was to get out again. "
  "The rabbit-hole went straight on like a tunnel for some way, and then dipped suddenly "
  "down, so suddenly that Alice had not a moment to think about stopping herself before "
  "she found herself falling down a very deep well.";

const int NUM_BUILTIN = 3;
const char* builtinTitles[] = { "Welcome", "Robot Story", "Alice Ch. 1" };
const char* builtinTexts[]  = { bookWelcome, bookRobot, bookAlice };

// ================= YOUR BOOKS (added from the phone, kept until power-off) =================
const int MAX_USER = 6;        // how many of your own books fit
const int POOL_SIZE = 6000;    // characters of text for all your books together
const int TITLE_LEN = 16;      // longest title

struct UserBook {
  char title[TITLE_LEN + 1];
  int start;                   // where the text starts in the pool
  int len;                     // length of the text
};

char pool[POOL_SIZE];          // all your books' text, one after another
int poolUsed = 0;
UserBook userBooks[MAX_USER];
int userCount = 0;

// ================= THEMES =================
struct Theme {
  uint16_t bg;       // background
  uint16_t text;     // words and menu text
  uint16_t orp;      // focus letter and focus marks
  uint16_t accent;   // titles, lines, PAUSED
  uint16_t bar;      // progress bar
};

const Theme themes[4] = {
  { RGB(0, 0, 0),       RGB(255, 255, 255), RGB(255, 0, 0),   RGB(255, 0, 0),   RGB(0, 255, 0)   }, // 1 Classic: white on black
  { RGB(245, 240, 225), RGB(25, 25, 25),    RGB(210, 0, 0),   RGB(0, 70, 150),  RGB(0, 140, 60)  }, // 2 Paper: black on cream
  { RGB(0, 0, 0),       RGB(255, 170, 60),  RGB(255, 40, 40), RGB(255, 110, 0), RGB(170, 90, 0)  }, // 3 Night: amber, easy on eyes
  { RGB(0, 30, 70),     RGB(220, 240, 255), RGB(255, 210, 0), RGB(0, 200, 255), RGB(0, 200, 255) }  // 4 Ocean: light on navy
};

// ================= SCREENS / MENUS =================
enum Screen { HOME, LIBRARY, SETTINGS, READING };
Screen screen = HOME;

const int VISIBLE = 3;        // menu rows that fit on screen at once
int listPos = 0;              // highlighted item
int listTop = 0;              // first item shown (for scrolling)
bool editingSpeed = false;

// ================= SETTINGS (saved) =================
int wpm = 250;
const char* lightNames[] = { "Auto", "Low", "Mid", "High" };
int lightMode = 0;
int theme = 0;                // 0..3 = Theme 1..4
int brightness = 255;         // how bright the content is: 130 (dim) to 255 (full)

// Saved reading place (for Resume). resumeBook = -1 means nothing saved.
int resumeBook = -1;
int resumePos = 0;

struct SaveData {
  uint32_t magic;
  int32_t wpm;
  int32_t lightMode;
  int32_t theme;
  int32_t resumeBook;
  int32_t resumePos;
};
const uint32_t SAVE_MAGIC = 0x52535631;   // marks that real settings were saved before

// ================= READING =================
int bookId = 0;
const char* text = bookWelcome;
int pos = 0;                  // where the current word starts in the text
int wordNum = 0;              // which word we are on (0 = first)
int totalWords = 1;
char curWord[32];             // the current word
bool paused = false;
unsigned long lastWordTime = 0;

// ---------- Knob (tracked by interrupts on both pins) ----------
volatile int knobSteps = 0;        // finished clicks waiting to be used
volatile int8_t quarter = 0;       // progress through the current click
volatile uint8_t encState = 0;     // last two pin readings

// For each (old pins, new pins) pair: +1 = one step forward, -1 = back, 0 = chatter/invalid
const int8_t encTable[16] = { 0, -1,  1,  0,
                              1,  0,  0, -1,
                             -1,  0,  0,  1,
                              0,  1, -1,  0 };


// ---------- Timers ----------
unsigned long lastUiActivity = 0;
unsigned long lastLightCheck = 0;
unsigned long lastServoUpdate = 0;
unsigned long lastAlive = 0;

// ================= DEBUG HELPERS =================
extern "C" char* sbrk(int incr);
// Free memory (bytes) between the heap and the stack
int freeMemory() {
  char top;
  return &top - sbrk(0);
}

// ================= BOOK ACCESS =================
int numBooks() { return NUM_BUILTIN + userCount; }

const char* bookTitle(int i) {
  if (i < NUM_BUILTIN) return builtinTitles[i];
  return userBooks[i - NUM_BUILTIN].title;
}

const char* bookText(int i) {
  if (i < NUM_BUILTIN) return builtinTexts[i];
  return pool + userBooks[i - NUM_BUILTIN].start;
}

// ================= COLORS =================
const Theme& th() { return themes[theme]; }

// Makes any color darker according to 'brightness'
uint16_t dim(uint16_t c) {
  uint16_t r = (c >> 11) & 0x1F;
  uint16_t g = (c >> 5) & 0x3F;
  uint16_t b = c & 0x1F;
  r = r * brightness / 255;
  g = g * brightness / 255;
  b = b * brightness / 255;
  return (r << 11) | (g << 5) | b;
}

// ================= SAVING (kept even when power is off) =================
void saveAll() {
  SaveData d;
  d.magic = SAVE_MAGIC;
  d.wpm = wpm;
  d.lightMode = lightMode;
  d.theme = theme;
  d.resumeBook = resumeBook;
  d.resumePos = resumePos;
  EEPROM.put(0, d);
  lastUiActivity = millis();      
}

void loadAll() {
  SaveData d;
  EEPROM.get(0, d);
  if (d.magic != SAVE_MAGIC) return;        // first start: keep the defaults
  wpm = constrain(d.wpm, 100, 600);
  lightMode = constrain(d.lightMode, 0, 3);
  theme = constrain(d.theme, 0, 3);
  // Only built-in books survive power-off, so only they can be resumed after a restart
  resumeBook = (d.resumeBook >= 0 && d.resumeBook < NUM_BUILTIN) ? d.resumeBook : -1;
  resumePos = d.resumePos;
}

// ================= FAST DRAWING HELPER =================
// Sends the top h rows of the canvas to the screen at row y, as ONE block of data.
// Note: this scrambles the canvas afterwards, which is fine because
// every drawing function clears the canvas before using it.
void pushStrip(int y, int h) {
  if (h > STRIP_H) h = STRIP_H;
  uint16_t* buf = canvas->getBuffer();
  int n = W * h;
  for (int i = 0; i < n; i++) {
    buf[i] = (buf[i] >> 8) | (buf[i] << 8);   // the screen wants the high byte first
  }
  tft.startWrite();
  tft.setAddrWindow(0, y, W, h);
  SPI.transfer(buf, n * 2);
  tft.endWrite();
  lastUiActivity = millis();      
}

// ================= SOUND =================
// Short click when a menu item is selected (does not pause the program)
void beepSelect() {
  tone(BUZZER_PIN, 2000, 25);
}

// Little rising tune when a book is finished (about 0.7 s)
void playDoneTune() {
  const int notes[] = { 523, 659, 784, 1047 };   // C5, E5, G5, C6
  const int lens[]  = { 110, 110, 110, 280 };    // milliseconds
  for (int i = 0; i < 4; i++) {
    tone(BUZZER_PIN, notes[i], lens[i]);
    delay(lens[i] + 30);                          // short gap between notes
  }
  noTone(BUZZER_PIN);
}

// ================= INPUTS =================
// Runs automatically whenever CLK or DT changes
void onKnob() {
  uint8_t pins = (digitalRead(ENC_CLK) << 1) | digitalRead(ENC_DT);
  encState = ((encState << 2) | pins) & 0x0F;   // old pins + new pins
  quarter += encTable[encState];                // chatter adds +1 then -1, so it cancels out

  if (pins == 0b11) {                           // knob has settled into a click
    if (quarter >= 2) knobSteps++;
    else if (quarter <= -2) knobSteps--;
    quarter = 0;
  }
}

// Returns how many clicks happened since last time (+ or -)
int readKnob() {
  noInterrupts();
  int s = knobSteps;
  knobSteps = 0;
  interrupts();
  if (s != 0) lastUiActivity = millis();   // note when the knob was used
  return s;
}

// 0 = nothing, 1 = short press, 2 = hold
int readButton() {
  if (digitalRead(ENC_SW) == HIGH) return 0;
  lastUiActivity = millis();      
  unsigned long start = millis();
  while (digitalRead(ENC_SW) == LOW) {
    if (millis() - start > 800) {
      while (digitalRead(ENC_SW) == LOW);
      delay(50);
      lastUiActivity = millis();      
      return 2;
    }
  }
  delay(50);
  lastUiActivity = millis();      
  return 1;
}

// ================= MENU LISTS =================
int listCount() {
  if (screen == HOME) return 3;                  // Resume, Library, Settings
  if (screen == LIBRARY) return numBooks() + 1;  // books + Back
  return 4;                                      // SETTINGS: WPM, Light, Theme, Back
}

const char* listTitle() {
  if (screen == HOME) return "RSV-Pal";
  if (screen == LIBRARY) return "Library";
  return "Settings";
}

// The text shown for item i of the current menu
void itemText(int i, char* buf, int size) {
  if (screen == HOME) {
    const char* items[] = { "Resume", "Library", "Settings" };
    snprintf(buf, size, "%s", items[i]);
  }
  else if (screen == LIBRARY) {
    if (i < numBooks()) snprintf(buf, size, "%s", bookTitle(i));
    else snprintf(buf, size, "Back");
  }
  else {
    if (i == 0) {
      if (editingSpeed) snprintf(buf, size, "WPM <%d>", wpm);
      else snprintf(buf, size, "WPM %d", wpm);
    }
    else if (i == 1) snprintf(buf, size, "Light %s", lightNames[lightMode]);
    else if (i == 2) snprintf(buf, size, "Theme %d", theme + 1);
    else snprintf(buf, size, "Back");
  }
}

void drawTitle() {
  tft.setTextSize(ui);
  tft.setTextColor(dim(th().accent));
  tft.setCursor(4, 4);
  tft.print(listTitle());
  tft.drawFastHLine(0, rowTop - 4, W, dim(th().accent));
}

// One row on screen (slot 0..2): filled bar if selected. label = nullptr draws an empty row.
void drawRow(int slot, bool selected, const char* label) {
  int h = rowGap - 2;
  if (h > STRIP_H) h = STRIP_H;
  uint16_t bg = dim(th().bg);
  uint16_t fg = dim(th().text);
  canvas->fillScreen(selected ? fg : bg);
  if (label) {
    canvas->setTextSize(ui);
    canvas->setTextColor(selected ? bg : fg);
    canvas->setCursor(6, (h - 8 * ui) / 2);
    canvas->print(label);
  }
  pushStrip(rowTop + slot * rowGap, h);
}

// Redraw one menu item (only if it is visible)
void drawItem(int i) {
  int slot = i - listTop;
  if (slot < 0 || slot >= VISIBLE) return;
  char buf[24];
  itemText(i, buf, sizeof(buf));
  drawRow(slot, i == listPos, buf);
}

void drawListRows() {
  for (int s = 0; s < VISIBLE; s++) {
    int i = listTop + s;
    if (i < listCount()) drawItem(i);
    else drawRow(s, false, nullptr);
  }
}

// "2/4" in the top right corner when a menu has more items than fit
void drawCounter() {
  int n = listCount();
  tft.fillRect(W - 28, 0, 28, 12, dim(th().bg));
  if (n <= VISIBLE) return;
  tft.setTextSize(1);
  tft.setTextColor(dim(th().accent));
  tft.setCursor(W - 26, 4);
  tft.print(listPos + 1);
  tft.print("/");
  tft.print(n);
}

// Move the highlight; scroll the list if needed
void moveList(int delta) {
  int old = listPos;
  listPos = constrain(listPos + delta, 0, listCount() - 1);
  if (listPos == old) return;
  int oldTop = listTop;
  if (listPos < listTop) listTop = listPos;
  if (listPos >= listTop + VISIBLE) listTop = listPos - VISIBLE + 1;
  if (listTop != oldTop) drawListRows();   // scrolled: redraw all 3 rows
  else {                                   // not scrolled: redraw only the 2 changed rows
    drawItem(old);
    drawItem(listPos);
  }
  drawCounter();
}

// Open a menu screen with item 'startPos' highlighted
void openList(Screen s, int startPos) {
  screen = s;
  editingSpeed = false;
  listPos = constrain(startPos, 0, listCount() - 1);
  listTop = 0;
  if (listPos >= VISIBLE) listTop = listPos - VISIBLE + 1;
  redrawScreen();
}

// ================= READING =================
// Which letter is the focus letter (ORP), counted from 0
int orpIndex(int len) {
  if (len <= 1) return 0;
  if (len <= 5) return 1;
  if (len <= 9) return 2;
  if (len <= 13) return 3;
  return 4;
}

// Counts the words that start before position 'limit'
int countWords(const char* t, int limit) {
  int n = 0;
  bool inWord = false;
  for (int i = 0; t[i] && i < limit; i++) {
    bool space = (t[i] == ' ');
    if (!space && !inWord) n++;
    inWord = !space;
  }
  return n;
}

// Copy the word starting at 'pos' into 'curWord'
void loadWord() {
  int i = 0;
  while (text[pos + i] && text[pos + i] != ' ' && i < 31) {
    curWord[i] = text[pos + i];
    i++;
  }
  curWord[i] = 0;
}

// Move to the next word. Returns false at the end of the book.
bool nextWord() {
  int p = pos;
  while (text[p] && text[p] != ' ') p++;   // skip the current word
  while (text[p] == ' ') p++;              // skip the spaces
  if (!text[p]) return false;
  pos = p;
  wordNum++;
  loadWord();
  return true;
}

void drawStatus() {
  canvas->fillScreen(dim(th().bg));
  canvas->setTextSize(1);
  canvas->setTextColor(dim(th().text));
  canvas->setCursor(2, 2);
  canvas->print(wpm);
  canvas->print(" wpm");
  if (paused) {
    canvas->setTextColor(dim(th().accent));
    canvas->setCursor(W - 40, 2);
    canvas->print("PAUSED");
  }
  pushStrip(0, 12);
}

// Marks above and below the focus spot
void drawTicks() {
  tft.drawFastVLine(focusX, wordY - 9, 7, dim(th().orp));
  tft.drawFastVLine(focusX, wordY + STRIP_H + 2, 7, dim(th().orp));
}

void drawWord() {
  lastUiActivity = millis();
  int len = strlen(curWord);
  int orp = orpIndex(len);

  // Biggest text size that fits on screen
  int s = 3;
  int x = 0;
  while (true) {
    x = focusX - orp * 6 * s - 3 * s;  // shift word so the ORP letter sits on focusX
    if ((x >= 0 && x + len * 6 * s <= W) || s == 1) break;
    s--;
  }
  if (x < 0) x = 0;
  int y = (STRIP_H - 8 * s) / 2;

  // Draw the word in memory: whole word, then the ORP letter again in the focus color
  canvas->fillScreen(dim(th().bg));
  canvas->setTextSize(s);
  canvas->setTextColor(dim(th().text));
  canvas->setCursor(x, y);
  canvas->print(curWord);
  canvas->setTextColor(dim(th().orp));
  canvas->setCursor(x + orp * 6 * s, y);
  canvas->print(curWord[orp]);

  pushStrip(wordY, STRIP_H);

  // Progress bar (only the colored part grows)
  int barW = (totalWords > 1) ? map(wordNum, 0, totalWords - 1, 0, W) : W;
  tft.fillRect(0, H - 3, barW, 3, dim(th().bar));
  lastUiActivity = millis();      
}

unsigned long wordDelay() {
  unsigned long d = 60000UL / wpm;
  // Punctuation pause turned OFF (remove the // below to turn it back on)
  // char last = curWord[strlen(curWord) - 1];
  // if (last == '.' || last == ',' || last == '!' || last == '?') d = d * 2;
  return d;
}

// Open a book from the start, or from the saved place if resume = true
void openBook(int id, bool resume) {
  bookId = id;
  text = bookText(id);
  totalWords = countWords(text, 32767);
  int len = strlen(text);
  pos = 0;
  if (resume && resumePos > 0 && resumePos < len && text[resumePos - 1] == ' ') {
    pos = resumePos;
  }
  while (text[pos] == ' ') pos++;
  wordNum = countWords(text, pos);
  loadWord();
  paused = resume;          // a resumed book starts paused: press the knob to go
  screen = READING;
  redrawScreen();
  lastWordTime = millis();
}

// Remember this book and word (and the current settings)
void saveReading() {
  resumeBook = bookId;
  resumePos = pos;
  saveAll();
}

// Change the speed by a number of 25-wpm steps and show it
void changeWpm(int steps) {
  wpm = constrain(wpm + steps * 25, 100, 600);
  if (screen == READING) drawStatus();
  else if (screen == SETTINGS) drawItem(0);
}

// ================= SCREEN CHANGES =================
// Clears and redraws whatever screen we are on
void redrawScreen() {
  lastUiActivity = millis();
  tft.fillScreen(dim(th().bg));
  if (screen == READING) {
    drawStatus();
    drawTicks();
    drawWord();
  }
  else {
    drawTitle();
    drawListRows();
    drawCounter();
  }
  lastUiActivity = millis();      
}

// Message in the middle of the screen (stays until something else is drawn)
void drawCenter(const char* msg) {
  tft.fillScreen(dim(th().bg));
  tft.setTextSize(2);
  tft.setTextColor(dim(th().accent));
  int x = (W - (int)strlen(msg) * 12) / 2;
  if (x < 0) x = 0;
  tft.setCursor(x, H / 2 - 8);
  tft.print(msg);
  lastUiActivity = millis();      
}

// Short message in the middle of the screen, shown for 1.2 seconds
void showMessage(const char* msg) {
  drawCenter(msg);
  delay(1200);
  readKnob();          // forget any knob turns made during the message
}

void showDone() {
  resumeBook = -1;     // finished: nothing left to resume
  saveAll();
  drawCenter("Done!");
  playDoneTune();      // about 0.7 s
  delay(800);          // keep "Done!" on screen a moment longer
  readKnob();          // forget any knob turns made meanwhile
  openList(LIBRARY, bookId);
}

// ================= BRIGHTNESS + TILT =================
// What the brightness should be right now
int targetBrightness() {
  if (lightMode == 0) {
    int level = map(analogRead(LDR_PIN), 0, 600, 130, 255);
    return constrain(level, 130, 255);
  }
  if (lightMode == 1) return 130;
  if (lightMode == 2) return 190;
  return 255;
}

// Auto mode: only redraw when the light really changed
void updateBrightness() {
  int target = targetBrightness();
  if (abs(target - brightness) > 30) {
    brightness = target;
    redrawScreen();
  }
}
void updateTilt() {
  static float current = 0;
  static int stable = -1;
  static bool first = true;

  // hold still while the screen is redrawing after a knob click
  if (millis() - lastUiActivity < 60) return;

  // take 9 readings and use the middle one, which rejects spikes
  int v[9];
  for (int i = 0; i < 9; i++) v[i] = analogRead(POT_PIN);
  for (int i = 1; i < 9; i++) {
    int k = v[i], j = i - 1;
    while (j >= 0 && v[j] > k) { v[j + 1] = v[j]; j--; }
    v[j + 1] = k;
  }
  int raw = v[4];

  // only accept a new position if the pot really moved
  if (stable < 0) stable = raw;
  if (abs(raw - stable) > 10) stable = raw;

  // reversed direction: left = 60 deg, right = 0 deg
  float target = 60.0f - stable * 60.0f / 1023.0f;
  target = constrain(target, 0.0f, 60.0f);

  if (first) { current = target; first = false; }
  current += (target - current) * 0.12f;           // ease toward the target
  if (fabs(target - current) < 0.05f) current = target;

  tilt.writeMicroseconds(544 + (int)(current * (2400 - 544) / 180.0f));
}

// ================= SETUP / LOOP =================
void setup() {
  Serial.begin(115200);

  pinMode(ENC_CLK, INPUT_PULLUP);
  pinMode(ENC_DT, INPUT_PULLUP);
  pinMode(ENC_SW, INPUT_PULLUP);
  encState = (digitalRead(ENC_CLK) << 1) | digitalRead(ENC_DT);
  attachInterrupt(digitalPinToInterrupt(ENC_CLK), onKnob, CHANGE);
  attachInterrupt(digitalPinToInterrupt(ENC_DT), onKnob, CHANGE);

  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH);       // backlight fully ON, never switched
  tilt.attach(SERVO_PIN);

  tft.initR(INITR_BLACKTAB);
  tft.setSPISpeed(SPI_SPEED);
  tft.setRotation(1);

  W = tft.width();
  H = tft.height();
  ui = (H >= 120) ? 2 : 1;
  rowTop = 8 * ui + 12;
  rowGap = (H - rowTop) / 3;
  focusX = W * 2 / 5;
  wordY = (H + 8) / 2 - STRIP_H / 2;

  canvas = new GFXcanvas16(W, STRIP_H);
  if (canvas->getBuffer() == nullptr) {
    Serial.println("Not enough memory for canvas");
    while (true);
  }
  canvas->setTextWrap(false);

  loadAll();                        // saved WPM, light, theme and reading place
  brightness = targetBrightness();
  openList(HOME, 0);
}

void loop() {
  int knob = readKnob();
  int button = readButton();

  // ----- HOME: Resume / Library / Settings -----
  if (screen == HOME) {
    if (knob != 0) moveList(knob);
    if (button == 1) {
      beepSelect();
      if (listPos == 0) {
        if (resumeBook >= 0 && resumeBook < numBooks()) openBook(resumeBook, true);
        else {
          showMessage("Nothing saved");
          redrawScreen();
        }
      }
      else if (listPos == 1) openList(LIBRARY, 0);
      else openList(SETTINGS, 0);
    }
  }

  // ----- LIBRARY: list of books + Back -----
  else if (screen == LIBRARY) {
    if (knob != 0) moveList(knob);
    if (button == 1) {
      beepSelect();
      if (listPos < numBooks()) openBook(listPos, false);
      else openList(HOME, 1);
    }
    if (button == 2) openList(HOME, 1);
  }

  // ----- SETTINGS: WPM / Light / Theme / Back -----
  else if (screen == SETTINGS) {
    if (knob != 0) {
      if (editingSpeed) changeWpm(knob);
      else moveList(knob);
    }
    if (button == 1) {
      beepSelect();
      if (listPos == 0) {
        editingSpeed = !editingSpeed;
        drawItem(0);
      }
      else if (listPos == 1) {
        lightMode = (lightMode + 1) % 4;
        brightness = targetBrightness();   // apply the new light mode right away
        redrawScreen();
      }
      else if (listPos == 2) {
        theme = (theme + 1) % 4;
        redrawScreen();
      }
      else {
        saveAll();
        openList(HOME, 2);
      }
    }
    if (button == 2) {
      saveAll();
      openList(HOME, 2);
    }
  }

  // ----- READING -----
  else if (screen == READING) {
    if (knob != 0) changeWpm(knob);
    if (button == 1) {
      paused = !paused;
      drawStatus();
      if (paused) saveReading();     // pausing also saves your place
    }
    if (button == 2) {
      saveReading();
      openList(HOME, 0);             // back home with Resume highlighted
      return;
    }
    if (!paused && millis() - lastWordTime >= wordDelay()) {
      if (!nextWord()) {
        showDone();
        return;
      }
      drawWord();
      lastWordTime = millis();
    }
  }

  // ----- Brightness (5x per second) and tilt (every 1 ms) -----
  if (millis() - lastLightCheck > 200) {
    updateBrightness();
    lastLightCheck = millis();
  }
  if (millis() - lastServoUpdate > 1) {
    updateTilt();
    lastServoUpdate = millis();
  }

  // ----- Debug: "still alive" message every 5 seconds -----
  if (millis() - lastAlive > 5000) {
    Serial.print("[alive] free memory = ");
    Serial.println(freeMemory());
    lastAlive = millis();
  }
}
