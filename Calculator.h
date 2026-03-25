#pragma once
#include <Arduino.h>
#include <math.h>

// ── Action codes ──────────────────────────────────────────────────────────────
enum Action : uint8_t {
  A_NONE=0,
  // Digits
  A_0,A_1,A_2,A_3,A_4,A_5,A_6,A_7,A_8,A_9,
  // Entry
  A_DOT, A_EEX, A_CHS, A_BSP, A_ENTER,
  // Arithmetic
  A_ADD, A_SUB, A_MUL, A_DIV,
  // Scientific (unary)
  A_SQRT, A_SQ,
  A_EXP,  A_LN,
  A_POW10,A_LOG,
  A_POWXY,A_PCT,A_DPCT,
  A_INV,
  A_ABS, A_FRAC, A_INT, A_RND,
  A_FACT,
  // Trig
  A_SIN, A_COS, A_TAN,
  A_ASIN,A_ACOS,A_ATAN,
  // Hyperbolic (prefix: next trig call uses hyp)
  A_HYP, A_HYPI,
  // Stack
  A_ROLLD,A_ROLLU,A_SWAP,A_LASTX,A_CLX,A_CLREG,
  // Constants
  A_PI, A_RANNUM,
  // Stats
  A_SIGP, A_SIGM, A_CLRSUM,
  A_MEANX, A_LINREG, A_SDEV,
  A_PERM,  A_COMB,
  // Memory  (followed by pending digit 0-9)
  A_STO, A_RCL,
  A_FRAC_STO,   // f+STO = FRAC (no pending, immediate)
  A_INT_RCL,    // g+STO = INT  (no pending, immediate)
  // Flags (followed by pending digit 0-3)
  A_SETF, A_CLRF, A_TESTF,
  // Mode
  A_DEG, A_RAD, A_GRAD,
  A_FIX, A_SCI, A_ENG,     // followed by pending digit 0-9
  // Conversions
  A_TOHMS, A_FROMHMS, A_TORAD, A_TODEG,
  A_RECT,  A_POLAR,
  // Conditional tests (programming stubs — show result on stack for now)
  A_XLEQY, A_XEQZ,
  // Programming stubs
  A_RS, A_GSB, A_GTO, A_SST, A_PSE,
  A_DSE, A_ISG,
  A_INTEG,         // ∫ (integral — stub)
  // Shift keys
  A_SF, A_SG,
  // ON / clear
  A_ON,
};

// ── Key descriptor ────────────────────────────────────────────────────────────
struct Key {
  const char* lbl;    // primary label (white)
  const char* flbl;   // f-shift label (gold, above)
  const char* glbl;   // g-shift label (blue, below)
  Action      act;
  Action      fact;
  Action      gact;
  bool        empty;  // dead/invisible cell
};

// 4 rows × 10 columns
// ENTER at [2][5] is double-height; [3][5] is its continuation (same action)
extern const Key KGRID[4][10];

// ── Calculator engine ─────────────────────────────────────────────────────────
enum AngleMode : uint8_t { ANG_DEG=0, ANG_RAD, ANG_GRAD };
enum DispMode  : uint8_t { DM_FIX=0,  DM_SCI,  DM_ENG   };
enum ShiftSt   : uint8_t { SH_NONE=0, SH_F,    SH_G     };

class Calculator {
public:
  // Stack
  double X=0, Y=0, Z=0, T=0, LastX=0;
  // Registers (R0–R9)
  double R[10]={};
  // Stats accumulators
  double sX=0,sY=0,sX2=0,sY2=0,sXY=0,sN=0;
  // Flags (0–3)
  bool   flags[4]={};

  // Mode
  AngleMode angMode = ANG_DEG;
  DispMode  dispMode= DM_FIX;
  int       dispDec = 4;
  ShiftSt   shift   = SH_NONE;
  bool      hypMode = false;   // true: next trig uses hyperbolic

  // Entry state
  bool   entryMode  = false;
  bool   stackLift  = true;
  bool   mNeg       = false;
  String mStr       = "0";
  int    mDot       = -1;
  bool   hasExp     = false;
  bool   eNeg       = false;
  int    eVal       = 0;

  // Error
  bool   errState   = false;
  String errMsg;

  // Pending (waiting for digit: STO/RCL/FIX/SCI/ENG/SETF/CLRF/TESTF)
  Action pending    = A_NONE;

  // Program memory (64 bytes; populated when programming is implemented)
  static const int PROG_MAX = 64;
  uint8_t progMem[PROG_MAX] = {};
  int     progLen = 0;

  Calculator() = default;
  void   press(Action a);
  String displayStr()       const;
  String stackStr(double v) const;

private:
  void digitKey(int d);
  void decimalKey();
  void eexKey();
  void chsKey();
  void bspKey();
  void enterKey();
  void liftStack();
  void dropStack();
  double parseEntry() const;
  String formatNum(double v) const;
  double toRad(double v)   const;
  double fromRad(double v) const;
  void   setErr(const char* msg);
  double fact(double n) const;
  void   pendingDigit(int d);
  String entryDispStr() const;
};
