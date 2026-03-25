#include "Calculator.h"

// ── Key grid — matches photo exactly ─────────────────────────────────────────
// {primary, f-label(gold/above), g-label(blue/below), action, f-action, g-action, isEmpty}
const Key KGRID[4][10] = {

  // Row 0:   √x      eˣ     10ˣ    yˣ    1/x    CHS    7      8      9      ÷
  {
    {"sqX",  "A",    "x^2",  A_SQRT,  A_NONE,  A_SQ,     false},
    {"e^x",  "B",    "LN",   A_EXP,   A_NONE,  A_LN,     false},
    {"10x",  "C",    "LOG",  A_POW10, A_NONE,  A_LOG,     false},
    {"y^x",  "D",    "%",    A_POWXY, A_NONE,  A_PCT,     false},
    {"1/x",  "E",    "D%",   A_INV,   A_NONE,  A_DPCT,    false},
    {"CHS",  "MTRX", "ABS",  A_CHS,   A_NONE,  A_ABS,     false},
    {"7",    "FIX",  "DEG",  A_7,     A_FIX,   A_DEG,     false},
    {"8",    "SCI",  "RAD",  A_8,     A_SCI,   A_RAD,     false},
    {"9",    "ENG",  "GRD",  A_9,     A_ENG,   A_GRAD,    false},
    {"/",    "SOLV", "x<=y", A_DIV,   A_NONE,  A_XLEQY,   false},
  },

  // Row 1:  SST    GTO    SIN    COS    TAN    EEX    4      5      6      ×
  {
    {"SST",  "LBL",  "BST",  A_SST,   A_NONE,  A_NONE,    false},
    {"GTO",  "HYP",  "HYP1", A_GTO,   A_HYP,   A_HYPI,    false},
    {"SIN",  "DIM",  "SN-1", A_SIN,   A_NONE,  A_ASIN,    false},
    {"COS",  "(i)",  "CS-1", A_COS,   A_NONE,  A_ACOS,    false},
    {"TAN",  "I",    "TN-1", A_TAN,   A_NONE,  A_ATAN,    false},
    {"EEX",  "RES",  "pi",   A_EEX,   A_NONE,  A_PI,      false},
    {"4",    "x<=y", "SF",   A_4,     A_XLEQY, A_SETF,    false},
    {"5",    "DSE",  "CF",   A_5,     A_DSE,   A_CLRF,    false},
    {"6",    "ISG",  "F?",   A_6,     A_ISG,   A_TESTF,   false},
    {"*",    "f(x)", "x=0",  A_MUL,   A_INTEG, A_XEQZ,    false},
  },

  // Row 2:  R/S    GSB    R↓     x↔y    ←     ENTER  1      2      3      −
  {
    {"R/S",  "PSE",  "P/R",  A_RS,    A_PSE,   A_NONE,    false},
    {"GSB",  "Sm",   "RTN",  A_GSB,   A_CLRSUM,A_NONE,    false},  // f=Σ(clr stats)
    {"Rv",   "PRG",  "R^",   A_ROLLD, A_NONE,  A_ROLLU,   false},
    {"x<>y", "REG",  "RND",  A_SWAP,  A_CLREG, A_RND,     false},
    {"<-",   "PRE",  "CLx",  A_BSP,   A_NONE,  A_CLX,     false},
    {"ENT",  "RAN#", "LSTx", A_ENTER, A_RANNUM,A_LASTX,   false},  // double-height top half
    {"1",    "->R",  "->P",  A_1,     A_RECT,  A_POLAR,   false},
    {"2",    ">HMS", "->H",  A_2,     A_TOHMS, A_FROMHMS, false},
    {"3",    ">RAD", "->D",  A_3,     A_TORAD, A_TODEG,   false},
    {"-",    "Re<>", "TEST", A_SUB,   A_NONE,  A_NONE,    false},
  },

  // Row 3:  ON     f      g      STO    RCL   [ENTER] 0      .      Σ+     +
  {
    {"ON",   "",     "",     A_ON,    A_NONE,  A_NONE,    false},
    {"f",    "",     "",     A_SF,    A_NONE,  A_NONE,    false},
    {"g",    "",     "",     A_SG,    A_NONE,  A_NONE,    false},
    {"STO",  "FRAC", "INT",  A_STO,   A_FRAC,  A_INT,     false},
    {"RCL",  "USER", "MEM",  A_RCL,   A_NONE,  A_NONE,    false},
    {"",     "",     "LSTx", A_ENTER, A_NONE,  A_LASTX,   false},  // ENTER bottom half
    {"0",    "x!",   "xm",   A_0,     A_FACT,  A_MEANX,   false},
    {".",    "yr",   "s",    A_DOT,   A_LINREG,A_SDEV,    false},
    {"S+",   "LR",   "S-",   A_SIGP,  A_LINREG,A_SIGM,    false},
    {"+",    "Pyx",  "Cyx",  A_ADD,   A_PERM,  A_COMB,    false},
  },
};

// ── Memory registers clear action ─────────────────────────────────────────────
// (A_CLREG is "clear data registers", used from x↔y f-shift)

// ── Helpers ───────────────────────────────────────────────────────────────────
double Calculator::toRad(double v) const {
  switch(angMode){
    case ANG_DEG:  return v * M_PI / 180.0;
    case ANG_GRAD: return v * M_PI / 200.0;
    default:       return v;
  }
}
double Calculator::fromRad(double v) const {
  switch(angMode){
    case ANG_DEG:  return v * 180.0 / M_PI;
    case ANG_GRAD: return v * 200.0 / M_PI;
    default:       return v;
  }
}
double Calculator::fact(double n) const {
  if(n<0||n>69||n!=floor(n)) return NAN;
  double r=1; for(int i=2;i<=(int)n;i++) r*=i; return r;
}
void Calculator::setErr(const char* m){ errState=true; errMsg=String(m); }
void Calculator::liftStack(){ T=Z; Z=Y; Y=X; }
void Calculator::dropStack(){ X=Y; Y=Z; Z=T; }

// ── Entry ─────────────────────────────────────────────────────────────────────
double Calculator::parseEntry() const {
  double m=0;
  for(int i=0;i<(int)mStr.length();i++) m=m*10+(mStr[i]-'0');
  int frac=(int)mStr.length()-(mDot>=0?mDot:(int)mStr.length());
  if(frac>0) m/=pow(10.0,frac);
  if(mNeg) m=-m;
  if(hasExp) m*=pow(10.0, eNeg?-eVal:eVal);
  return m;
}
String Calculator::entryDispStr() const {
  String s=mNeg?"-":" ";
  if(mDot<0){ s+=mStr; }
  else{ s+=mStr.substring(0,mDot); s+="."; s+=mStr.substring(mDot); }
  if(hasExp){ s+="E"; s+=(eNeg?"-":"+"); if(eVal<10)s+="0"; s+=String(eVal); }
  return s;
}
void Calculator::digitKey(int d){
  if(!entryMode){
    if(stackLift) liftStack();
    stackLift=false; entryMode=true;
    mNeg=false; mStr=""; mDot=-1; hasExp=false; eNeg=false; eVal=0;
  }
  if(hasExp){
    eVal=(eVal%10)*10+d; if(eVal>99) eVal=99;
  } else {
    if(mStr=="0"&&mDot<0) mStr="";
    if((int)mStr.length()<10) mStr+=(char)('0'+d);
  }
  X=parseEntry();
}
void Calculator::decimalKey(){
  if(!entryMode){
    if(stackLift) liftStack();
    stackLift=false; entryMode=true;
    mNeg=false; mStr="0"; mDot=-1; hasExp=false; eNeg=false; eVal=0;
  }
  if(!hasExp&&mDot<0) mDot=(int)mStr.length();
  X=parseEntry();
}
void Calculator::eexKey(){
  if(!entryMode){
    if(stackLift) liftStack();
    stackLift=false; entryMode=true;
    mNeg=false; mStr="1"; mDot=-1; hasExp=false; eNeg=false; eVal=0;
  }
  if(!hasExp){ hasExp=true; eNeg=false; eVal=0; }
  X=parseEntry();
}
void Calculator::chsKey(){
  if(entryMode){ if(hasExp) eNeg=!eNeg; else mNeg=!mNeg; X=parseEntry(); }
  else X=-X;
}
void Calculator::bspKey(){
  if(!entryMode){ X=0; stackLift=false; return; }
  if(hasExp){ eVal=eVal/10; }
  else {
    if(!mStr.isEmpty()){
      if(mDot>=0&&mDot==(int)mStr.length()) mDot=-1;
      else { if(mDot>=0&&mDot==(int)mStr.length()-1) mDot=-1; mStr.remove(mStr.length()-1); }
      if(mStr.isEmpty()) mStr="0";
    }
  }
  X=parseEntry();
}
void Calculator::enterKey(){
  if(entryMode){ entryMode=false; X=parseEntry(); }
  liftStack(); Y=X; stackLift=false;
}

// ── Number format ─────────────────────────────────────────────────────────────
String Calculator::formatNum(double v) const {
  if(isnan(v))  return "  Error   ";
  if(isinf(v))  return v>0 ? " 9.99999E99":"-9.99999E99";
  char buf[32];
  double absv=fabs(v);
  if(dispMode==DM_FIX){
    bool big=(absv>=1e10), small=(absv>0&&absv<pow(10.0,-(double)dispDec));
    if(big||small) snprintf(buf,sizeof(buf),"% .*E",min(dispDec,6),v);
    else           snprintf(buf,sizeof(buf),"% .*f",dispDec,v);
  } else if(dispMode==DM_SCI){
    snprintf(buf,sizeof(buf),"% .*E",dispDec,v);
  } else {
    if(v==0.0){ snprintf(buf,sizeof(buf),"% .*f",dispDec,0.0); }
    else {
      int e=(int)floor(log10(absv)), ee=(e/3)*3;
      if(e<0&&e%3!=0) ee-=3;
      snprintf(buf,sizeof(buf),"% .*fE%+03d",dispDec,v/pow(10.0,(double)ee),ee);
    }
  }
  return String(buf);
}
String Calculator::displayStr() const {
  if(errState)  return errMsg;
  if(entryMode) return entryDispStr();
  return formatNum(X);
}
String Calculator::stackStr(double v) const { return formatNum(v); }

// ── Pending digit ─────────────────────────────────────────────────────────────
void Calculator::pendingDigit(int d){
  // Finalize any in-progress entry before acting on STO/RCL/etc.
  // Without this: RCL leaves entryMode=true, so display keeps showing the
  // typed string and a subsequent ENTER overwrites the recalled value.
  if(entryMode){ entryMode=false; X=parseEntry(); }

  switch(pending){
    case A_STO: if(d>=0&&d<10) R[d]=X;                          break;
    case A_RCL: if(d>=0&&d<10){ liftStack(); X=R[d]; stackLift=true; } break;
    case A_FIX: dispMode=DM_FIX; dispDec=d;                     break;
    case A_SCI: dispMode=DM_SCI; dispDec=d;                     break;
    case A_ENG: dispMode=DM_ENG; dispDec=d;                     break;
    case A_SETF:  if(d<4) flags[d]=true;                        break;
    case A_CLRF:  if(d<4) flags[d]=false;                       break;
    case A_TESTF: if(d<4){ liftStack(); X=flags[d]?1.0:0.0; stackLift=true; } break;
    default: break;
  }
  pending=A_NONE; shift=SH_NONE;
}

// ── Main dispatcher ───────────────────────────────────────────────────────────
void Calculator::press(Action a){
  errState=false; errMsg="";

  if(pending!=A_NONE){
    if(a>=A_0&&a<=A_9){ pendingDigit(a-A_0); return; }
    pending=A_NONE;
  }

  // Hyperbolic prefix consumed by next trig key
  bool useHyp=hypMode;

  switch(a){
    // ── Digits ──────────────────────────────────────────────────────────────
    case A_0:case A_1:case A_2:case A_3:case A_4:
    case A_5:case A_6:case A_7:case A_8:case A_9:
      digitKey(a-A_0); break;
    case A_DOT:   decimalKey(); break;
    case A_EEX:   eexKey();     break;
    case A_CHS:   chsKey();     break;
    case A_BSP:   bspKey();     break;
    case A_ENTER: enterKey();   break;

    // ── Arithmetic ──────────────────────────────────────────────────────────
    case A_ADD: case A_SUB: case A_MUL: case A_DIV:
    case A_POWXY: case A_PCT: case A_DPCT:
    {
      if(entryMode){ entryMode=false; X=parseEntry(); }
      LastX=X;
      double r=0;
      if(a==A_ADD)   r=Y+X;
      else if(a==A_SUB)  r=Y-X;
      else if(a==A_MUL)  r=Y*X;
      else if(a==A_DIV){ if(X==0){setErr("  Div 0 ");break;} r=Y/X; }
      else if(a==A_POWXY) r=pow(Y,X);
      else if(a==A_PCT)   r=Y*(X/100.0);
      else if(a==A_DPCT){ if(Y==0){setErr("  Error ");break;} r=((X-Y)/Y)*100.0; }
      if(isnan(r)||isinf(r)){setErr("  Error ");break;}
      dropStack(); X=r; stackLift=true;
      break;
    }

    // ── Unary scientific ─────────────────────────────────────────────────────
    #define UNARY(fn) do{ if(entryMode){entryMode=false;X=parseEntry();} LastX=X; \
      double _r=(fn); if(isnan(_r)||isinf(_r)){setErr("  Error ");break;} X=_r; stackLift=true; }while(0)
    case A_SQRT:   UNARY(sqrt(X));    break;
    case A_SQ:     UNARY(X*X);        break;
    case A_EXP:    UNARY(exp(X));     break;
    case A_LN:     UNARY(log(X));     break;
    case A_POW10:  UNARY(pow(10.0,X));break;
    case A_LOG:    UNARY(log10(X));   break;
    case A_INV:    UNARY(1.0/X);      break;
    case A_ABS:    UNARY(fabs(X));    break;
    case A_FRAC:   UNARY(X-floor(X)); break;
    case A_INT:    UNARY(trunc(X));   break;
    case A_RND:    UNARY(round(X));   break;
    case A_FACT:
      if(entryMode){entryMode=false;X=parseEntry();}
      LastX=X; X=fact(X);
      if(isnan(X)) setErr("  Error ");
      stackLift=true; break;

    // ── Trig (with hyperbolic override) ──────────────────────────────────────
    case A_SIN:
      if(entryMode){entryMode=false;X=parseEntry();} LastX=X;
      X = useHyp ? sinh(X) : sin(toRad(X)); stackLift=true; hypMode=false; break;
    case A_COS:
      if(entryMode){entryMode=false;X=parseEntry();} LastX=X;
      X = useHyp ? cosh(X) : cos(toRad(X)); stackLift=true; hypMode=false; break;
    case A_TAN:
      if(entryMode){entryMode=false;X=parseEntry();} LastX=X;
      X = useHyp ? tanh(X) : tan(toRad(X)); stackLift=true; hypMode=false; break;
    case A_ASIN:
      if(entryMode){entryMode=false;X=parseEntry();} LastX=X;
      X = useHyp ? asinh(X) : fromRad(asin(X)); stackLift=true; hypMode=false; break;
    case A_ACOS:
      if(entryMode){entryMode=false;X=parseEntry();} LastX=X;
      X = useHyp ? acosh(X) : fromRad(acos(X)); stackLift=true; hypMode=false; break;
    case A_ATAN:
      if(entryMode){entryMode=false;X=parseEntry();} LastX=X;
      X = useHyp ? atanh(X) : fromRad(atan(X)); stackLift=true; hypMode=false; break;

    case A_HYP:  hypMode=true;  shift=SH_NONE; return;  // keep hypMode for next trig
    case A_HYPI: hypMode=true;  shift=SH_G;    return;  // inverse hyp via g-shift trig

    // ── Stack ────────────────────────────────────────────────────────────────
    case A_ROLLD:
      if(entryMode){entryMode=false;X=parseEntry();}
      {double t=X;X=Y;Y=Z;Z=T;T=t;} stackLift=true; break;
    case A_ROLLU:
      if(entryMode){entryMode=false;X=parseEntry();}
      {double t=T;T=Z;Z=Y;Y=X;X=t;} stackLift=true; break;
    case A_SWAP:
      if(entryMode){entryMode=false;X=parseEntry();}
      {double t=X;X=Y;Y=t;} stackLift=true; break;
    case A_LASTX:
      if(entryMode){entryMode=false;X=parseEntry();}
      liftStack(); X=LastX; stackLift=true; break;
    case A_CLX:
      entryMode=false; mStr="0"; mNeg=false; mDot=-1;
      hasExp=false; eNeg=false; eVal=0;
      X=0; stackLift=false; break;

    // ── Constants ────────────────────────────────────────────────────────────
    case A_PI:
      if(stackLift) liftStack(); X=M_PI; stackLift=true; entryMode=false; break;
    case A_RANNUM:
      if(stackLift) liftStack(); X=(double)random(1000000)/1000000.0; stackLift=true; break;

    // ── Statistics ───────────────────────────────────────────────────────────
    case A_SIGP:
      if(entryMode){entryMode=false;X=parseEntry();}
      sN++; sX+=X; sY+=Y; sX2+=X*X; sY2+=Y*Y; sXY+=X*Y;
      liftStack(); X=sN; stackLift=true; break;
    case A_SIGM:
      if(entryMode){entryMode=false;X=parseEntry();}
      if(sN>0){sN--;sX-=X;sY-=Y;sX2-=X*X;sY2-=Y*Y;sXY-=X*Y;}
      liftStack(); X=sN; stackLift=true; break;
    case A_CLRSUM:
      sX=sY=sX2=sY2=sXY=sN=0; break;
    case A_MEANX:
      if(sN==0){setErr("  Error ");break;}
      liftStack(); X=sX/sN; Y=sY/sN; stackLift=true; break;
    case A_SDEV:
      if(sN<2){setErr("  Error ");break;}
      {double sx=sqrt((sX2-sX*sX/sN)/(sN-1)),sy=sqrt((sY2-sY*sY/sN)/(sN-1));
       liftStack(); X=sx; Y=sy; stackLift=true;} break;
    case A_LINREG: {
      if(sN<2){setErr("  Error ");break;}
      double denom=sN*sX2-sX*sX;
      if(denom==0){setErr("  Error ");break;}
      double b=(sN*sXY-sX*sY)/denom, a_=(sY-b*sX)/sN;
      liftStack(); X=b; Y=a_; stackLift=true; break;
    }
    case A_PERM: {  // Py,x = Y!/(Y-X)!
      if(entryMode){entryMode=false;X=parseEntry();}
      double n=Y,k=X; LastX=X;
      if(n<0||k<0||k>n){setErr("  Error ");break;}
      double r=1; for(int i=0;i<(int)k;i++) r*=(n-i);
      dropStack(); X=r; stackLift=true; break;
    }
    case A_COMB: {  // Cy,x = Y!/(X!(Y-X)!)
      if(entryMode){entryMode=false;X=parseEntry();}
      double n=Y,k=X; LastX=X;
      if(n<0||k<0||k>n){setErr("  Error ");break;}
      double r=1;
      for(int i=0;i<(int)k;i++) r*=(n-i)/(i+1.0);
      dropStack(); X=round(r); stackLift=true; break;
    }

    // ── Memory ───────────────────────────────────────────────────────────────
    case A_STO: case A_RCL: case A_FIX: case A_SCI: case A_ENG:
    case A_SETF: case A_CLRF: case A_TESTF:
      pending=a; shift=SH_NONE; return;  // wait for digit, skip shift clear below

    // ── Immediate STO/RCL variants ────────────────────────────────────────────
    case A_FRAC_STO:   // f+STO = FRAC
      if(entryMode){entryMode=false;X=parseEntry();}
      LastX=X; X=X-floor(X); stackLift=true; break;
    case A_INT_RCL:    // g+STO = INT
      if(entryMode){entryMode=false;X=parseEntry();}
      LastX=X; X=trunc(X); stackLift=true; break;

    // ── Clear operations ─────────────────────────────────────────────────────
    case A_CLREG:  // f+x↔y = clear data registers
      for(int i=0;i<10;i++) R[i]=0; break;
    case A_ON:
      X=0;Y=0;Z=0;T=0;LastX=0;
      entryMode=false;stackLift=true;
      mStr="0";mNeg=false;mDot=-1;hasExp=false;eNeg=false;eVal=0;
      errState=false; hypMode=false;
      break;

    // ── Angle / display modes ─────────────────────────────────────────────────
    case A_DEG:  angMode=ANG_DEG;  break;
    case A_RAD:  angMode=ANG_RAD;  break;
    case A_GRAD: angMode=ANG_GRAD; break;

    // ── Conversions ───────────────────────────────────────────────────────────
    case A_TOHMS: {
      if(entryMode){entryMode=false;X=parseEntry();} LastX=X;
      double h=trunc(X),m=trunc((X-h)*60),s=((X-h)*60-m)*60;
      X=h+m/100.0+s/10000.0; stackLift=true; break;
    }
    case A_FROMHMS: {
      if(entryMode){entryMode=false;X=parseEntry();} LastX=X;
      double h=trunc(X),rem=(X-h)*100,m=trunc(rem),s=(rem-m)*100;
      X=h+m/60.0+s/3600.0; stackLift=true; break;
    }
    case A_TORAD:
      if(entryMode){entryMode=false;X=parseEntry();} LastX=X;
      X=X*M_PI/180.0; stackLift=true; break;
    case A_TODEG:
      if(entryMode){entryMode=false;X=parseEntry();} LastX=X;
      X=X*180.0/M_PI; stackLift=true; break;
    case A_RECT: {
      if(entryMode){entryMode=false;X=parseEntry();} LastX=X;
      double r=X,t=toRad(Y); X=r*cos(t); Y=r*sin(t); stackLift=true; break;
    }
    case A_POLAR: {
      if(entryMode){entryMode=false;X=parseEntry();} LastX=X;
      double x=X,y=Y; X=sqrt(x*x+y*y); Y=fromRad(atan2(y,x)); stackLift=true; break;
    }

    // ── Conditionals (non-program: just push 1 or 0) ─────────────────────────
    case A_XLEQY:
      if(entryMode){entryMode=false;X=parseEntry();}
      liftStack(); X=(Y<=X)?1.0:0.0; stackLift=true; break;
    case A_XEQZ:
      if(entryMode){entryMode=false;X=parseEntry();}
      liftStack(); X=(X==0)?1.0:0.0; stackLift=true; break;

    // ── Flags (need pending digit — handled above) ────────────────────────────

    // ── Shift ────────────────────────────────────────────────────────────────
    case A_SF: shift=(shift==SH_F)?SH_NONE:SH_F; return;
    case A_SG: shift=(shift==SH_G)?SH_NONE:SH_G; return;

    // ── Programming stubs ────────────────────────────────────────────────────
    case A_DSE: case A_ISG: case A_RS: case A_GSB:
    case A_GTO: case A_SST: case A_PSE: case A_INTEG:
      break;

    default: break;
  }

  shift=SH_NONE;
  hypMode=false;
}
