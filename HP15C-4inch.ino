// ─────────────────────────────────────────────────────────────────────────────
// HP-15C Emulator for ESP32 Hosyond Yellow Board
// Board:   ESP32 with ST7796 480×320 SPI LCD + XPT2046 resistive touch
// Library: TFT_eSPI  (driver / pins configured in User_Setup.h)
//
// Touch:   Resistive XPT2046 — calibrated via TFT_eSPI calibrateTouch()
//          Calibration + calculator state saved to SPIFFS; hold ON key to recalibrate.
//
// Dean Gienger, Claude, March 2026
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
// its state and restore on next power up just like the original will.
// It will also store the touch screen cal information.  You can force
// a new calibration by pressing the BOOT button on the board.
//
// ─────────────────────────────────────────────────────────────────────────────

#include <TFT_eSPI.h>         // ST7796 driver + XPT2046 touch — pins in User_Setup.h
#include "HosyondLcd4Pins.h"  // Pin definitions (BOOT_BUTTON_PIN etc.)
#include "Calculator.h"
#include <SPIFFS.h>

using fs::File;   // TFT_eSPI pulls in FS.h without a using-directive

// ── Hardware ──────────────────────────────────────────────────────────────────
TFT_eSPI   tft;
Calculator calc;

// ── Color helper: 24-bit 0xRRGGBB → RGB565 (constexpr, evaluated at compile time) ──
constexpr uint16_t rgb565(uint32_t c) {
  return (uint16_t)(((c >> 8) & 0xF800) | ((c >> 5) & 0x07E0) | ((c >> 3) & 0x001F));
}

// ── Screen / key geometry  (landscape 480×320) ────────────────────────────────
#define SCR_W     480
#define SCR_H     320
#define DISP_H     70    // height of display area at top
#define KEY_ROWS    4
#define KEY_COLS   10
#define KEY_W      46    // key width  px  (1 + 10*46 + 9*2 = 479 ≈ 480 ✓)
#define KEY_H      60    // key height px  (72 + 4*60 + 3*2 = 318 ≈ 320 ✓)
#define KEY_GAP     2    // gap between keys
#define KEY_X0      1    // left edge of key grid
#define KEY_Y0     (DISP_H + 2)   // top edge of key grid

// ── Colors (RGB565) ───────────────────────────────────────────────────────────
static const uint16_t C_BODY     = rgb565(0x282828);
static const uint16_t C_DISP_BG  = rgb565(0x0A180A);
static const uint16_t C_DISP_TXT = rgb565(0xE09500);
static const uint16_t C_ANN_DIM  = rgb565(0x1A2E0A);
static const uint16_t C_ANN_ON   = rgb565(0xE09500);
static const uint16_t C_KEY_NUM  = rgb565(0x3C3C3C);
static const uint16_t C_KEY_FN   = rgb565(0x303030);
static const uint16_t C_KEY_OP   = rgb565(0x343434);
static const uint16_t C_KEY_F    = rgb565(0x8C5C00);   // gold
static const uint16_t C_KEY_G    = rgb565(0x1A4470);   // blue
static const uint16_t C_KEY_ON   = rgb565(0x6E1010);   // red-ish
static const uint16_t C_KEY_TEXT = rgb565(0xE0E0E0);
static const uint16_t C_F_LBL    = rgb565(0xCC8800);   // gold label
static const uint16_t C_G_LBL    = rgb565(0x4488CC);   // blue label
static const uint16_t C_SHIFT_F  = rgb565(0xFF9900);   // f-key glow
static const uint16_t C_SHIFT_G  = rgb565(0x2299FF);   // g-key glow
static const uint16_t C_PENDING  = rgb565(0xFF6600);   // pending STO/RCL etc.
static const uint16_t C_SHADOW   = rgb565(0x111111);   // key bottom shadow

// ── GPIO (BOOT button) — hardware calibration trigger ─────────────────────────
#define CAL_BTN_PIN   BOOT_BUTTON_PIN   // GPIO 0, active LOW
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

struct CalcStateBlob {
  uint32_t magic;
  double   X, Y, Z, T, LastX;
  double   R[10];
  double   sX, sY, sX2, sY2, sXY, sN;
  uint8_t  flags[4];
  uint8_t  angMode;
  uint8_t  dispMode;
  int32_t  dispDec;
  uint8_t  stackLift;
  uint8_t  hypMode;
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
// Dimensions match the inner display face: (SCR_W-8) × (DISP_H-6) = 472 × 64
static TFT_eSprite dispSprite(&tft);
#define DISP_SPRITE_X  4          // screen x of sprite top-left (= display face x)
#define DISP_SPRITE_Y  4          // screen y of sprite top-left (= display face y)
#define DISP_SPRITE_W  (SCR_W-8)  // 472
#define DISP_SPRITE_H  (DISP_H-6) // 64

// Key pixel position
static int keyX(int col) { return KEY_X0 + col*(KEY_W+KEY_GAP); }
static int keyY(int row) { return KEY_Y0 + row*(KEY_H+KEY_GAP); }

// Key background color based on position / type
static uint16_t keyColor(int row, int col) {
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
    tft.fillRect(x, y, KEY_W, KEY_H, C_BODY);
    return;
  }

  int kh = (row == ENTER_ROW && col == ENTER_COL) ? ENTER_H : KEY_H;
  uint16_t bg = keyColor(row, col);
  tft.fillRoundRect(x, y, KEY_W, kh, 3, bg);
  tft.drawFastHLine(x+2, y+kh-1, KEY_W-4, C_SHADOW);

  if(k.flbl[0]) {
    tft.setTextColor(C_F_LBL, bg);
    tft.setTextFont(1);
    tft.setTextSize(1);
    tft.setTextDatum(TC_DATUM);
    tft.drawString(k.flbl, x + KEY_W/2, y + 2);
  }

  tft.setTextColor(C_KEY_TEXT, bg);
  int lblLen = strlen(k.lbl);
  if(lblLen <= 2) { tft.setTextFont(2); tft.setTextSize(1); }
  else            { tft.setTextFont(1); tft.setTextSize(1); }
  tft.setTextDatum(MC_DATUM);
  tft.drawString(k.lbl, x + KEY_W/2, y + kh/2);

  if(k.glbl[0]) {
    tft.setTextColor(C_G_LBL, bg);
    tft.setTextFont(1);
    tft.setTextSize(1);
    tft.setTextDatum(BC_DATUM);
    tft.drawString(k.glbl, x + KEY_W/2, y + kh - 2);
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
  int sw = dispSprite.width();   // 472
  int sh = dispSprite.height();  // 64

  dispSprite.fillSprite(C_DISP_BG);

  // ── Annunciators (top row) ─────────────────────────────────────────────
  // All coordinates are relative to the sprite (0,0) = screen (4,4)
  dispSprite.setTextFont(1);
  dispSprite.setTextSize(1);
  dispSprite.setTextDatum(TL_DATUM);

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
  dispSprite.setTextDatum(TR_DATUM);
  String yStr = "Y:" + calc.stackStr(calc.Y);
  dispSprite.drawString(yStr.c_str(), sw - 2, 1);

  // ── Main display value ─────────────────────────────────────────────────
  dispSprite.setTextDatum(MR_DATUM);
  dispSprite.setTextColor(C_DISP_TXT, C_DISP_BG);
  dispSprite.setTextFont(4);
  dispSprite.setTextSize(1);
  dispSprite.drawString(calc.displayStr().c_str(), sw - 2, sh/2 + 8);

  // Push sprite → screen in one DMA transfer (no flicker)
  dispSprite.pushSprite(DISP_SPRITE_X, DISP_SPRITE_Y);
}

static void drawScreen() {
  tft.fillScreen(C_BODY);
  // Draw bezel around display face (drawn once; not part of sprite)
  tft.fillRoundRect(2, 2, SCR_W-4, DISP_H-2, 4, rgb565(0x0A0A0A));
  drawDisplay();   // pushes sprite over bezel interior
  drawAllKeys();
}

// ─────────────────────────────────────────────────────────────────────────────
// TOUCH → KEY
// ─────────────────────────────────────────────────────────────────────────────
static bool mapToKey(int tx, int ty, int &row, int &col) {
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
  tft.fillRoundRect(x, y, KEY_W, kh, 3, rgb565(0x666666));
  delay(40);
}

// ─────────────────────────────────────────────────────────────────────────────
// TOUCH READING
// ─────────────────────────────────────────────────────────────────────────────
static void pollTouch() {
  uint16_t tx, ty;
  bool pressed = tft.getTouch(&tx, &ty);

  if(pressed && !wasPressed) {
    // ── Touch down ────────────────────────────────────────────────────────
    unsigned long now = millis();
    if(now - lastTouchMs > DEBOUNCE_MS) {
      lastTouchMs = now;
      pressStartMs = now;
      longFired = false;
      pressRow = -1; pressCol = -1;
      int row, col;
      if(mapToKey((int)tx, (int)ty, row, col)) {
        pressRow = row; pressCol = col;
      }
    }
  } else if(pressed && wasPressed) {
    // ── Still held — check for ON long-press ──────────────────────────────
    if(!longFired && pressRow >= 0 && KGRID[pressRow][pressCol].act == A_ON) {
      if(millis() - pressStartMs >= LONGPRESS_MS) {
        longFired = true;
        tft.fillScreen(C_BODY);
        tft.setTextColor(C_F_LBL, C_BODY);
        tft.setTextFont(4);
        tft.setTextDatum(MC_DATUM);
        tft.drawString("Recalibrating...", tft.width()/2, tft.height()/2);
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
  tft.fillScreen(rgb565(0xFFFF00));  // yellow
  tft.setTextColor(rgb565(0x000000), rgb565(0xFFFF00));
  tft.setTextDatum(MC_DATUM);
  tft.setTextFont(4);
  tft.drawString("TOUCH CALIBRATION", tft.width()/2, tft.height()/2 - 30);
  tft.setTextFont(2);
  tft.drawString("Touch each arrow tip", tft.width()/2, tft.height()/2 + 10);
  tft.drawString("in the order shown",   tft.width()/2, tft.height()/2 + 34);

  uint16_t calData[5];
  int calSize = (tft.width() > tft.height() ? tft.width() : tft.height()) >> 3;
  tft.calibrateTouch(calData,
                     rgb565(0xFFFFFF),   // fg (white arrows)
                     rgb565(0x000000),   // bg (black background)
                     calSize);

  File f = SPIFFS.open(CAL_FILE, FILE_WRITE);
  if(f){ f.write((uint8_t*)calData, sizeof(calData)); f.close();
         Serial.println("Touch calibration saved to SPIFFS."); }
  else  { Serial.println("runCalibration: save failed"); }
}

static void touchSetup() {
  uint16_t calData[5];
  bool hasCal = false;
  if(SPIFFS.exists(CAL_FILE)){
    File f = SPIFFS.open(CAL_FILE, FILE_READ);
    if(f && f.read((uint8_t*)calData, sizeof(calData)) == sizeof(calData)){
      hasCal = true;
      f.close();
    }
  }
  if(hasCal){
    tft.setTouch(calData);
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

  tft.init();
  tft.setRotation(1);       // landscape: 480 wide, 320 tall
  tft.setSwapBytes(true);   // correct byte order for RGB565 on ST7796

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
    btnPressMs = now;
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
