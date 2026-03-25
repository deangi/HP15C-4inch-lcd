// ─────────────────────────────────────────────────────────────────────────────
// HP-15C Emulator for ESP32 Cheap Yellow Display (CYD)
// Board:   ESP32-2432S028R  (320×240 ILI9341 + XPT2046 touch)
// Library: LovyanGFX
//
// Touch:   Resistive XPT2046 — calibrated via LovyanGFX calibrateTouch()
//          Calibration + calculator state saved to SPIFFS; hold ON key to recalibrate.
//
// Dean Gienger, Claude, March 2026
// Board - Classic ESP32 Yellowboard - ESP32 WROOM module with display and touch
//
// On first boot up it will perform a calibration of the touch screen - use
// a stylus to tap all four corners.
//
// Partitioning: Standard with SPIFFS.
//
// Before programming for first time - use ESP32 Sketch Data Download to 
// download the SPIFFS file system.
//
// If you hit the red ON button in lower-left to turn it off - it will store
// it's state and restore on next power up just like the original will.
// It will also store the touch screen cal information.   You can force
// a new calibration by pressing the BOOT button on the board.
//
// Have tested most of the functions, but haven't yet tested programming.
//
// ─────────────────────────────────────────────────────────────────────────────

#include "ESP32_SPI_9341.h"
#include "Calculator.h"
#include <SPIFFS.h>

// ── Hardware ──────────────────────────────────────────────────────────────────
LGFX   lcd;
Calculator calc;

// ── Screen / key geometry  (landscape 320×240) ────────────────────────────────
#define SCR_W     320
#define SCR_H     240
#define DISP_H     52    // height of display area at top
#define KEY_ROWS    4
#define KEY_COLS   10
#define KEY_W      30    // key width  px
#define KEY_H      44    // key height px
#define KEY_GAP     2    // gap between keys
#define KEY_X0      1    // left edge of key grid  (1 + 10*30 + 9*2 + 1 = 320 ✓)
#define KEY_Y0     (DISP_H + 2)   // top edge of key grid

// ── Colors (0xRRGGBB) ─────────────────────────────────────────────────────────
#define C_BODY      0x282828U
#define C_DISP_BG   0x0A180AU
#define C_DISP_TXT  0xE09500U
#define C_ANN_DIM   0x1A2E0AU
#define C_ANN_ON    0xE09500U
#define C_KEY_NUM   0x3C3C3CU
#define C_KEY_FN    0x303030U
#define C_KEY_OP    0x343434U
#define C_KEY_F     0x8C5C00U   // gold
#define C_KEY_G     0x1A4470U   // blue
#define C_KEY_ON    0x6E1010U   // red-ish
#define C_KEY_TEXT  0xE0E0E0U
#define C_F_LBL     0xCC8800U   // gold label
#define C_G_LBL     0x4488CCU   // blue label
#define C_SHIFT_F   0xFF9900U   // f-key glow
#define C_SHIFT_G   0x2299FFU   // g-key glow
#define C_PENDING   0xFF6600U   // pending STO/RCL etc.

// ── GPIO 0 (BOOT button) — hardware calibration trigger ───────────────────────
#define CAL_BTN_PIN   0               // BOOT button, active LOW
static bool          btnWasPressed = false;
static unsigned long btnPressMs    = 0;
static const int     BTN_DEBOUNCE  = 50;   // ms

// ── Touch state ───────────────────────────────────────────────────────────────
static unsigned long lastTouchMs   = 0;
static unsigned long pressStartMs  = 0;
static bool          wasPressed    = false;
static bool          longFired     = false;   // long-press action already triggered
static int           pressRow      = -1;
static int           pressCol      = -1;
static const int     DEBOUNCE_MS   = 180;
static const int     LONGPRESS_MS  = 2000;    // hold ON this long to recalibrate

// ─────────────────────────────────────────────────────────────────────────────
// SPIFFS PERSISTENCE — calculator state + touch calibration
// ─────────────────────────────────────────────────────────────────────────────
#define STATE_FILE  "/calc.bin"
#define CAL_FILE    "/touch.bin"
#define STATE_MAGIC 0x48503135UL   // 'H','P','1','5'

// Binary blob written to SPIFFS on every key press and read at boot.
// Uses fixed-width types to be stable across builds.
struct CalcStateBlob {
  uint32_t magic;
  // Stack
  double   X, Y, Z, T, LastX;
  // Registers R0–R9
  double   R[10];
  // Stats accumulators
  double   sX, sY, sX2, sY2, sXY, sN;
  // Flags 0–3  (uint8_t so no bool-packing surprises)
  uint8_t  flags[4];
  // Modes
  uint8_t  angMode;    // AngleMode enum
  uint8_t  dispMode;   // DispMode enum
  int32_t  dispDec;
  // Stack / entry state
  uint8_t  stackLift;
  uint8_t  hypMode;
  // Program memory stub (saved so future programming survives power loss)
  uint8_t  progMem[Calculator::PROG_MAX];
  int32_t  progLen;
};

static void saveCalcState() {
  CalcStateBlob b = {};
  b.magic    = STATE_MAGIC;
  b.X=calc.X; b.Y=calc.Y; b.Z=calc.Z; b.T=calc.T; b.LastX=calc.LastX;
  for(int i=0;i<10;i++) b.R[i]=calc.R[i];
  b.sX=calc.sX; b.sY=calc.sY; b.sX2=calc.sX2;
  b.sY2=calc.sY2; b.sXY=calc.sXY; b.sN=calc.sN;
  for(int i=0;i<4;i++) b.flags[i]=(uint8_t)calc.flags[i];
  b.angMode  = (uint8_t)calc.angMode;
  b.dispMode = (uint8_t)calc.dispMode;
  b.dispDec  = (int32_t)calc.dispDec;
  b.stackLift= (uint8_t)calc.stackLift;
  b.hypMode  = (uint8_t)calc.hypMode;
  memcpy(b.progMem, calc.progMem, Calculator::PROG_MAX);
  b.progLen  = (int32_t)calc.progLen;

  File f = SPIFFS.open(STATE_FILE, FILE_WRITE);
  if(f){ f.write((uint8_t*)&b, sizeof(b)); f.close(); }
  else  { Serial.println("saveCalcState: open failed"); }
}

static void loadCalcState() {
  if(!SPIFFS.exists(STATE_FILE)){ Serial.println("No saved state."); return; }
  File f = SPIFFS.open(STATE_FILE, FILE_READ);
  if(!f){ Serial.println("loadCalcState: open failed"); return; }
  CalcStateBlob b;
  bool ok = (f.read((uint8_t*)&b, sizeof(b)) == sizeof(b)) && (b.magic == STATE_MAGIC);
  f.close();
  if(!ok){ Serial.println("State file corrupt — using defaults."); return; }

  calc.X=b.X; calc.Y=b.Y; calc.Z=b.Z; calc.T=b.T; calc.LastX=b.LastX;
  for(int i=0;i<10;i++) calc.R[i]=b.R[i];
  calc.sX=b.sX; calc.sY=b.sY; calc.sX2=b.sX2;
  calc.sY2=b.sY2; calc.sXY=b.sXY; calc.sN=b.sN;
  for(int i=0;i<4;i++) calc.flags[i]=(bool)b.flags[i];
  calc.angMode  = (AngleMode)b.angMode;
  calc.dispMode = (DispMode)b.dispMode;
  calc.dispDec  = (int)b.dispDec;
  calc.stackLift= (bool)b.stackLift;
  calc.hypMode  = (bool)b.hypMode;
  memcpy(calc.progMem, b.progMem, Calculator::PROG_MAX);
  calc.progLen  = (int)b.progLen;
  Serial.println("Calculator state loaded.");
}

// ─────────────────────────────────────────────────────────────────────────────
// DRAWING
// ─────────────────────────────────────────────────────────────────────────────

// Off-screen sprite for the display face — rendered in RAM and pushed to the
// screen in a single DMA transfer, eliminating flicker on every key press.
// Dimensions match the inner display face: (SCR_W-8) × (DISP_H-6) = 312 × 46
static LGFX_Sprite dispSprite(&lcd);
#define DISP_SPRITE_X  4          // screen x of sprite top-left (= display face x)
#define DISP_SPRITE_Y  4          // screen y of sprite top-left (= display face y)
#define DISP_SPRITE_W  (SCR_W-8)  // 312
#define DISP_SPRITE_H  (DISP_H-6) // 46

// Key pixel position
static int keyX(int col) { return KEY_X0 + col*(KEY_W+KEY_GAP); }
static int keyY(int row) { return KEY_Y0 + row*(KEY_H+KEY_GAP); }

// Key background color based on position / type
static uint32_t keyColor(int row, int col) {
  const Key& k = KGRID[row][col];
  if(k.empty) return C_BODY;
  if(k.act == A_SF)  return (calc.shift==SH_F) ? C_SHIFT_F : C_KEY_F;
  if(k.act == A_SG)  return (calc.shift==SH_G) ? C_SHIFT_G : C_KEY_G;
  if(k.act == A_ON)  return C_KEY_ON;
  if(k.act >= A_0 && k.act <= A_9) return C_KEY_NUM;
  if(k.act==A_ADD||k.act==A_SUB||k.act==A_MUL||k.act==A_DIV) return C_KEY_OP;
  return C_KEY_FN;
}

// ENTER key occupies col 5, rows 2 and 3 (double-height)
static const int ENTER_ROW = 2;
static const int ENTER_COL = 5;
static const int ENTER_H   = KEY_H*2 + KEY_GAP;

static void drawKey(int row, int col) {
  const Key& k = KGRID[row][col];
  int x = keyX(col), y = keyY(row);

  if(row == ENTER_ROW+1 && col == ENTER_COL) return;  // bottom half of ENTER — skip

  if(k.empty) {
    lcd.fillRect(x, y, KEY_W, KEY_H, C_BODY);
    return;
  }

  int kh = (row == ENTER_ROW && col == ENTER_COL) ? ENTER_H : KEY_H;
  uint32_t bg = keyColor(row, col);
  lcd.fillRoundRect(x, y, KEY_W, kh, 3, bg);
  lcd.drawFastHLine(x+2, y+kh-1, KEY_W-4, 0x111111U);

  if(k.flbl[0]) {
    lcd.setTextColor(C_F_LBL, bg);
    lcd.setFont(&fonts::Font0);
    lcd.setTextSize(1);
    lcd.setTextDatum(lgfx::top_center);
    lcd.drawString(k.flbl, x + KEY_W/2, y + 2);
  }

  lcd.setTextColor(C_KEY_TEXT, bg);
  int lblLen = strlen(k.lbl);
  if(lblLen <= 2) { lcd.setFont(&fonts::Font2); lcd.setTextSize(1); }
  else            { lcd.setFont(&fonts::Font0); lcd.setTextSize(1); }
  lcd.setTextDatum(lgfx::middle_center);
  lcd.drawString(k.lbl, x + KEY_W/2, y + kh/2);

  if(k.glbl[0]) {
    lcd.setTextColor(C_G_LBL, bg);
    lcd.setFont(&fonts::Font0);
    lcd.setTextSize(1);
    lcd.setTextDatum(lgfx::bottom_center);
    lcd.drawString(k.glbl, x + KEY_W/2, y + kh - 2);
  }
}

static void drawAllKeys() {
  for(int r=0;r<KEY_ROWS;r++)
    for(int c=0;c<KEY_COLS;c++)
      drawKey(r,c);
}

// Render the display area into the sprite then push it to the screen in one
// DMA transfer.  No full-screen clear → no flicker on key presses.
static void drawDisplay() {
  int sw = dispSprite.width();   // 312
  int sh = dispSprite.height();  // 46

  dispSprite.fillSprite(C_DISP_BG);

  // ── Annunciators (top row) ─────────────────────────────────────────────
  // All coordinates are relative to the sprite (0,0) = screen (4,4)
  dispSprite.setFont(&fonts::Font0);
  dispSprite.setTextSize(1);
  dispSprite.setTextDatum(lgfx::top_left);

  dispSprite.setTextColor((calc.angMode==ANG_DEG)?C_ANN_ON:C_ANN_DIM, C_DISP_BG);
  dispSprite.drawString("DEG", 2, 1);
  dispSprite.setTextColor((calc.angMode==ANG_RAD)?C_ANN_ON:C_ANN_DIM, C_DISP_BG);
  dispSprite.drawString("RAD", 30, 1);
  dispSprite.setTextColor((calc.angMode==ANG_GRAD)?C_ANN_ON:C_ANN_DIM, C_DISP_BG);
  dispSprite.drawString("GRD", 58, 1);

  char dmBuf[12];
  const char* dmStr[] = {"FIX","SCI","ENG"};
  snprintf(dmBuf, sizeof(dmBuf), "%s %d", dmStr[calc.dispMode], calc.dispDec);
  dispSprite.setTextColor(C_ANN_ON, C_DISP_BG);
  dispSprite.drawString(dmBuf, 96, 1);

  if(calc.shift == SH_F) {
    dispSprite.setTextColor(C_F_LBL, C_DISP_BG);
    dispSprite.drawString("f", 151, 1);
  } else if(calc.shift == SH_G) {
    dispSprite.setTextColor(C_G_LBL, C_DISP_BG);
    dispSprite.drawString("g", 151, 1);
  }

  if(calc.pending != A_NONE) {
    dispSprite.setTextColor(C_PENDING, C_DISP_BG);
    dispSprite.drawString("PEND", 167, 1);
  }

  dispSprite.setTextColor(C_ANN_DIM, C_DISP_BG);
  dispSprite.setTextDatum(lgfx::top_right);
  String yStr = "Y:" + calc.stackStr(calc.Y);
  dispSprite.drawString(yStr.c_str(), sw - 2, 1);

  // ── Main display value ─────────────────────────────────────────────────
  dispSprite.setTextDatum(lgfx::middle_right);
  dispSprite.setTextColor(C_DISP_TXT, C_DISP_BG);
  dispSprite.setFont(&fonts::Font4);
  dispSprite.setTextSize(1);
  dispSprite.drawString(calc.displayStr().c_str(), sw - 2, sh/2 + 8);

  // Push sprite → screen in one DMA transfer (no flicker)
  dispSprite.pushSprite(DISP_SPRITE_X, DISP_SPRITE_Y);
}

static void drawScreen() {
  lcd.fillScreen(C_BODY);
  // Draw bezel around display face (drawn once; not part of sprite)
  lcd.fillRoundRect(2, 2, SCR_W-4, DISP_H-2, 4, 0x0A0A0AU);
  drawDisplay();   // pushes sprite over bezel interior
  drawAllKeys();
}

// ─────────────────────────────────────────────────────────────────────────────
// TOUCH → KEY
// ─────────────────────────────────────────────────────────────────────────────
static bool mapToKey(int tx, int ty, int &row, int &col) {
  // tx, ty are screen coordinates in landscape (0-319, 0-239)
  col = (tx - KEY_X0) / (KEY_W + KEY_GAP);
  row = (ty - KEY_Y0) / (KEY_H + KEY_GAP);
  if(col<0||col>=KEY_COLS||row<0||row>=KEY_ROWS) return false;

  // Redirect lower half of double-height ENTER to row 2
  if(row == ENTER_ROW+1 && col == ENTER_COL) row = ENTER_ROW;

  if(KGRID[row][col].empty) return false;

  // Verify inside the key rect (exclude gap)
  int kx = keyX(col), ky = keyY(row);
  int kh = (row == ENTER_ROW && col == ENTER_COL) ? ENTER_H : KEY_H;
  if(tx<kx || tx>=kx+KEY_W || ty<ky || ty>=ky+kh) return false;
  return true;
}

static void handleKey(int row, int col) {
  const Key& k = KGRID[row][col];
  Action a = k.act;

  if(calc.shift == SH_F && k.fact != A_NONE) a = k.fact;
  if(calc.shift == SH_G && k.gact != A_NONE) a = k.gact;

  ShiftSt prevShift = calc.shift;

  calc.press(a);
  saveCalcState();

  // Always update the display area (sprite push — no flicker)
  drawDisplay();

  // Restore the key that was flashed to its normal appearance
  drawKey(row, col);

  // If shift state changed, redraw F and G keys so their highlight updates
  if(calc.shift != prevShift) {
    for(int r = 0; r < KEY_ROWS; r++)
      for(int c = 0; c < KEY_COLS; c++)
        if(KGRID[r][c].act == A_SF || KGRID[r][c].act == A_SG)
          drawKey(r, c);
  }
}

// Visual key-press feedback: briefly darken pressed key
static void flashKey(int row, int col) {
  int x = keyX(col), y = keyY(row);
  int kh = (row == ENTER_ROW && col == ENTER_COL) ? ENTER_H : KEY_H;
  lcd.fillRoundRect(x, y, KEY_W, kh, 3, 0x666666U);
  delay(40);
}

// ─────────────────────────────────────────────────────────────────────────────
// TOUCH READING
// ─────────────────────────────────────────────────────────────────────────────
static void pollTouch() {
  lgfx::v1::touch_point_t tp;
  bool pressed = lcd.getTouch(&tp);

  if(pressed && !wasPressed) {
    // ── Touch down ────────────────────────────────────────────────────────
    unsigned long now = millis();
    if(now - lastTouchMs > DEBOUNCE_MS) {
      lastTouchMs = now;
      pressStartMs = now;
      longFired = false;
      pressRow = -1; pressCol = -1;
      int row, col;
      if(mapToKey(tp.x, tp.y, row, col)) {
        pressRow = row; pressCol = col;
      }
    }
  } else if(pressed && wasPressed) {
    // ── Still held — check for ON long-press ──────────────────────────────
    if(!longFired && pressRow >= 0 && KGRID[pressRow][pressCol].act == A_ON) {
      if(millis() - pressStartMs >= LONGPRESS_MS) {
        longFired = true;
        // Show brief countdown indicator on display before launching cal
        lcd.fillScreen(C_BODY);
        lcd.setTextColor(C_F_LBL, C_BODY);
        lcd.setFont(&fonts::Font4);
        lcd.setTextDatum(lgfx::middle_center);
        lcd.drawString("Recalibrating...", lcd.width()/2, lcd.height()/2);
        delay(600);
        runCalibration();
        drawScreen();
      }
    }
  } else if(!pressed && wasPressed) {
    // ── Touch up — fire normal short-press if long-press didn't fire ──────
    if(!longFired && pressRow >= 0) {
      if(KGRID[pressRow][pressCol].act != A_ON ||
         (millis() - pressStartMs < LONGPRESS_MS)) {
        flashKey(pressRow, pressCol);
        handleKey(pressRow, pressCol);
      }
    }
    pressRow = -1; pressCol = -1;
  }

  wasPressed = pressed;
}

// ─────────────────────────────────────────────────────────────────────────────
// TOUCH CALIBRATION  (stored in SPIFFS as CAL_FILE)
// ─────────────────────────────────────────────────────────────────────────────
static void runCalibration() {
  lcd.fillScreen(0xFFFF00U);  // yellow
  lcd.setTextColor(0x000000U);
  lcd.setTextDatum(lgfx::middle_center);
  lcd.setFont(&fonts::Font4);
  lcd.drawString("TOUCH CALIBRATION", lcd.width()/2, lcd.height()/2 - 30);
  lcd.setFont(&fonts::Font2);
  lcd.drawString("Touch each arrow tip", lcd.width()/2, lcd.height()/2 + 10);
  lcd.drawString("in the order shown",  lcd.width()/2, lcd.height()/2 + 34);

  uint16_t calData[8];
  lcd.calibrateTouch(calData,
                     0xFFFFFFU,   // fg (white arrows)
                     0x000000U,   // bg (black background)
                     std::max(lcd.width(), lcd.height()) >> 3);

  File f = SPIFFS.open(CAL_FILE, FILE_WRITE);
  if(f){ f.write((uint8_t*)calData, sizeof(calData)); f.close();
         Serial.println("Touch calibration saved to SPIFFS."); }
  else  { Serial.println("runCalibration: save failed"); }
}

static void touchSetup() {
  uint16_t calData[8];
  bool hasCal = false;
  if(SPIFFS.exists(CAL_FILE)){
    File f = SPIFFS.open(CAL_FILE, FILE_READ);
    if(f && f.read((uint8_t*)calData, sizeof(calData)) == sizeof(calData)){
      hasCal = true;
      f.close();
    }
  }
  if(hasCal){
    lcd.setTouchCalibrate(calData);
    Serial.println("Touch calibration loaded from SPIFFS.");
  } else {
    Serial.println("No saved calibration — running calibration.");
    runCalibration();
  }
}

// ─────────────────────────────────────────────────────────────────────────────
// SETUP & LOOP
// ─────────────────────────────────────────────────────────────────────────────
void setup() {
  Serial.begin(115200);
  Serial.println("HP-15C starting...");

  pinMode(CAL_BTN_PIN, INPUT_PULLUP);   // GPIO 0 BOOT button

  lcd.init();
  lcd.setRotation(1);       // landscape: 320 wide, 240 tall
  lcd.setBrightness(220);
  lcd.setColorDepth(16);

  // Mount SPIFFS (true = format partition if mount fails)
  if(!SPIFFS.begin(true)){
    Serial.println("SPIFFS mount failed — partition formatted.");
  }

  // Allocate off-screen sprite for flicker-free display updates
  dispSprite.setColorDepth(16);
  dispSprite.createSprite(DISP_SPRITE_W, DISP_SPRITE_H);

  touchSetup();     // load or run touch calibration (uses SPIFFS)
  loadCalcState();  // restore stack, registers, modes, program memory

  drawScreen();
  Serial.println("Ready.");
}

// Poll GPIO 0 BOOT button; fire calibration on release after debounce
static void pollCalButton() {
  bool pressed = (digitalRead(CAL_BTN_PIN) == LOW);
  unsigned long now = millis();

  if(pressed && !btnWasPressed) {
    btnPressMs = now;                 // record press start
  } else if(!pressed && btnWasPressed) {
    if(now - btnPressMs >= BTN_DEBOUNCE) {
      Serial.println("BOOT button: launching calibration.");
      runCalibration();
      drawScreen();
    }
  }
  btnWasPressed = pressed;
}

void loop() {
  pollCalButton();
  pollTouch();
  delay(10);
}
