#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#ifdef _WIN32
#  include <windows.h>
#  include <commdlg.h>
#else
#  include <unistd.h>
#endif

#define howlongthewastis 900
#define MAXPATHTHING 260
#define INPUTLAGTHING 2
#define FLICKEREVERY 4
#define BEEPLENGTH 18
#define SCALE 3

static uint32_t PAL[64];
static const uint32_t PAL50[50] = {
    0x000000,0xFCFCFC,0xF8F8F8,0x8E886F,0x847E65,0x879287,0x6BAD81,0x58508F,
    0x8D4883,0xA78F95,0x72728A,0x576C71,0x7F498A,0xAF8E95,0x75848F,0x727D83,
    0x646973,0xA78B8C,0x8E7083,0x8A5B73,0x8A4D3B,0xA28A64,0xB1704F,0xA25981,
    0x885E27,0xABA774,0xB36569,0x9C7F43,0x89542D,0xAAA764,0xA95440,0x95634E,
    0x744C27,0xA38B51,0xA14130,0x8A6537,0x6E402B,0x849A5F,0x95A935,0x4E872C,
    0x7F8631,0x95AA81,0x77936B,0x5D7933,0x576327,0x99A981,0x839D76,0x588732,
    0x556A2B,0x4A994C
};
static const uint8_t UGLY_MAP[64] = {
    16,16, 7, 7,12, 8,34,36,44,39,39,39,11, 0, 0, 0,
     9,16,10, 7,12, 8,34,32,44,39,39,39,11, 0, 0, 0,
     1,14, 7,12,12,23,34,21,40,38,46, 6,14,16, 0, 0,
     1,14, 7,12,12,23, 2,21,29,45,41, 6,14,17, 0, 0
};
static void bye(void *uhh) { if (uhh) free(uhh); }

static void maketheuglycolours(void) {
  for (int i = 0; i < 64; i++) PAL[i] = 0xFF000000u | PAL50[UGLY_MAP[i]];
}

static int noaudiothing;
#ifdef _WIN32
static void fixthewindowtitle(void);
static void fixsoundmenuthing(void);
#endif

static uint8_t *PRG = NULL; static int PRG_LEN = 0;
static uint8_t *CHR = NULL; static int CHR_LEN = 0; static int CHR_IS_RAM = 0;
static int MAPPER = 0, MIRROR_MODE = 2;
static long FRAMEDOTS = (341L * 262);
static int ispal = 0;
static int prg_bank = 0, chr_bank = 0;
static uint8_t PRGRAM[8192];
static uint8_t sreg = 0x10;
static int sregcount = 0;
static uint8_t mmc_ctrl = 0x0C, mmc_chr0 = 0, mmc_chr1 = 0, mmc_prg = 0;
static uint8_t mmc3sel = 0, mmc3regs[8];
static uint8_t mmc3latch = 0, mmc3count = 0;
static int mmc116mode = 1, mmc116outer = 0;
static int mmc3reload = 0, mmc3enable = 0, mmc3pending = 0, mmc3lastline = -1;

static int loadthecart(const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
  uint8_t *buf = (uint8_t *)malloc(n);
  if (!buf) { fclose(f); return 0; }
  if (fread(buf, 1, n, f) != (size_t)n) { fclose(f); free(buf); return 0; }
  fclose(f);
  if (n < 16 || memcmp(buf, "NES\x1a", 4) != 0) { free(buf); return 0; }

  int prg_banks = buf[4], chr_banks = buf[5];
  int off = 16 + ((buf[6] & 4) ? 512 : 0);
  MAPPER = ((buf[6] >> 4) & 0x0F) | (buf[7] & 0xF0);
  MIRROR_MODE = (buf[6] & 1) ? 2 : 3;
  ispal = (buf[9] & 1) ? 1 : 0;
  {
    const char *nm = path;
    const char *sl = strrchr(nm, '/');
    if (!sl) sl = strrchr(nm, '\\');
    if (sl) nm = sl + 1;
    if (strstr(nm, "Europe") || strstr(nm, "(E)") || strstr(nm, "(e)")) ispal = 1;
  }
  FRAMEDOTS = 341L * (ispal ? 312 : 262);

  free(PRG); free(CHR);
  PRG_LEN = prg_banks * 16384;
  PRG = (uint8_t *)calloc(1, PRG_LEN ? PRG_LEN : 1);
  if (off + PRG_LEN > n) { PRG_LEN = (int)(n - off) & ~0x3FFF; if (PRG_LEN < 0x4000) PRG_LEN = 0x4000; }
  memcpy(PRG, buf + off, (size_t)PRG_LEN < (size_t)(n - off) ? (size_t)PRG_LEN : (size_t)(n - off));
  off += PRG_LEN;

  {
    long have = n - off;
    if (have < 0) have = 0;
    if (have > (long)(1024 * 1024)) have = 1024 * 1024;
    CHR_IS_RAM = (chr_banks == 0);
    if (chr_banks) CHR_LEN = chr_banks * 8192;
    else CHR_LEN = (have >= 8192) ? (int)(have & ~0x1FFF) : 8192;
    if (CHR_LEN < 8192) CHR_LEN = 8192;
    CHR = (uint8_t *)calloc(1, CHR_LEN);
    if (have > CHR_LEN) have = CHR_LEN;
    if (have >= 8192) memcpy(CHR, buf + off, (size_t)have);
  }

  prg_bank = 0; chr_bank = 0;
  free(buf);
  return 1;
}

static uint8_t  theRAM[2048];
static uint8_t  theNAMETABLES[4096];
static uint8_t  theGHOSTS[4096];
#define GHOSTLIFE 600
static uint8_t  thePALETTEram[32];
static uint8_t  theSPRITEtable[256];
static uint32_t thePIXELS[256 * 240];

static uint16_t scrollxforeachrow[240], scrollyforeachrow[240];
static uint8_t  ntxforeachrow[240], ntyforeachrow[240];
static uint16_t pendingscrollx, pendingscrolly; static uint8_t pendingntx, pendingnty;
static int spritezerofired;
static void rememberthescrolliguess(void);
static int loadthecart(const char *path);
static int loadthemovie(const char *path);
static int isitamoviefile(const char *path);
#define VISIBLEDOTS (341L * 240)
#define SPRITEZERODOT (341L * 32)

static uint8_t A, X, Y, SP, P;
static uint16_t PC;
static long cyclesacrossed;

static uint8_t thecontrolbyte, themaskbyte, thestatusbyte, theoamaddress, theppureadbuffer;
static uint16_t t, v; static uint8_t finex, thewritewitch;
static long howmanydots;
static int frameisready, nmiiswaiting, vblankwasset;
static long howmanyframes;

static uint8_t theshiftregister;
static uint8_t thepadthing;
static uint8_t thepadhistory[INPUTLAGTHING];
static int wherethepadhistorysat;

static int isitpaused = 0;
#define SND_OFF 0
#define SND_REAL 1
#define SND_BEEP 2
static int soundsituation = SND_REAL;

static void startover(void);
static uint8_t readthememory(uint16_t a);
static void writethememory(uint16_t a, uint8_t val);
static uint8_t readthememoryinner(uint16_t a);
static void writethememoryinner(uint16_t a, uint8_t val);
static void softreset(void);
#define LUAEV_RESET 0
#define LUAEV_STARTFRAME 1
#define LUAEV_ENDFRAME 2
#define LUAEV_NMI 3
static void luarunevent(int type);
static void ppustepper(int cycles);

#ifdef __GNUC__
__attribute__((noinline))
#endif
static void wastealittletime(void) {
  volatile unsigned x = 0;
  for (int i = 0; i < howlongthewastis; i++) x += (unsigned)i * (unsigned)i;
}

static void apu_write(uint16_t a, uint8_t v);

static void makethespeakerbeep(uint16_t addr, uint8_t val) {
  if (soundsituation != SND_BEEP) return;
  int freq = 60 + (int)((addr * 131u + val * 7u) % 1800u);
#ifdef _WIN32
  Beep((DWORD)freq, BEEPLENGTH);
#else
  (void)freq;
#endif
}

#define F_C 0x01
#define F_Z 0x02
#define F_I 0x04
#define F_D 0x08
#define F_B 0x10
#define F_U 0x20
#define F_V 0x40
#define F_N 0x80

static void setzniguess(uint8_t v) { P = (P & ~(F_Z | F_N)) | (v == 0 ? F_Z : 0) | (v & 0x80); }
static void pushtothestack(uint8_t v) { writethememory(0x100 + SP, v); SP--; }
static uint8_t pullfromthestack(void) { SP++; return readthememory(0x100 + SP); }

static int g_modecross, g_pcross;
static void readpenalty(void) { if (g_pcross) cyclesacrossed += 1; }
static void writepenalty(void) { if (g_modecross) cyclesacrossed += 1; }
static void rmwpenalty(void) { cyclesacrossed += g_modecross ? 3 : 2; }

static uint16_t A_imm(void)  { cyclesacrossed += 2; return PC++; }
static uint16_t A_zp(void)   { cyclesacrossed += 3; return readthememory(PC++); }
static uint16_t A_zpx(void)  { cyclesacrossed += 4; return (uint8_t)(readthememory(PC++) + X); }
static uint16_t A_zpy(void)  { cyclesacrossed += 4; return (uint8_t)(readthememory(PC++) + Y); }
static uint16_t A_abs(void)  { cyclesacrossed += 4; uint16_t a = (uint16_t)(readthememory(PC) | (readthememory((uint16_t)(PC + 1)) << 8)); PC += 2; return a; }
static uint16_t A_abx(void)  { cyclesacrossed += 4; uint16_t b = (uint16_t)(readthememory(PC) | (readthememory((uint16_t)(PC + 1)) << 8)); uint16_t a = (uint16_t)(b + X); PC += 2; g_modecross = 1; g_pcross = ((b ^ a) & 0xFF00) != 0; return a; }
static uint16_t A_aby(void)  { cyclesacrossed += 4; uint16_t b = (uint16_t)(readthememory(PC) | (readthememory((uint16_t)(PC + 1)) << 8)); uint16_t a = (uint16_t)(b + Y); PC += 2; g_modecross = 1; g_pcross = ((b ^ a) & 0xFF00) != 0; return a; }
static uint16_t A_indx(void) { cyclesacrossed += 6; uint8_t z = (uint8_t)(readthememory(PC++) + X);
                               return (uint16_t)(readthememory(z) | (readthememory((uint8_t)(z + 1)) << 8)); }
static uint16_t A_indy(void) { cyclesacrossed += 5; uint8_t z = readthememory(PC++);
                               uint16_t b = (uint16_t)(readthememory(z) | (readthememory((uint8_t)(z + 1)) << 8));
                               uint16_t a = (uint16_t)(b + Y);
                               g_modecross = 1; g_pcross = ((b ^ a) & 0xFF00) != 0;
                               return a; }
static uint16_t A_acc(void)  { cyclesacrossed += 2; return 0xFFFF; }
static uint16_t A_rel(void)  { cyclesacrossed += 2; int8_t d = (int8_t)readthememory(PC++); return (uint16_t)(PC + d); }

static void do_LDA(uint16_t a) { A = readthememory(a); setzniguess(A); readpenalty(); }
static void do_LDX(uint16_t a) { X = readthememory(a); setzniguess(X); readpenalty(); }
static void do_LDY(uint16_t a) { Y = readthememory(a); setzniguess(Y); readpenalty(); }
static void do_STA(uint16_t a) { writethememory(a, A); writepenalty(); }
static void do_STX(uint16_t a) { writethememory(a, X); writepenalty(); }
static void do_STY(uint16_t a) { writethememory(a, Y); writepenalty(); }
static void do_ORA(uint16_t a) { A |= readthememory(a); setzniguess(A); readpenalty(); }
static void do_AND(uint16_t a) { A &= readthememory(a); setzniguess(A); readpenalty(); }
static void do_EOR(uint16_t a) { A ^= readthememory(a); setzniguess(A); readpenalty(); }
static void do_ADC(uint16_t a) {
  uint8_t m = readthememory(a);
  unsigned r = (unsigned)A + m + (P & F_C);
  P = (uint8_t)((P & ~(F_C | F_V)) | (r > 0xFF ? F_C : 0) |
      (((~(A ^ m)) & (A ^ r) & 0x80) ? F_V : 0));
  A = (uint8_t)r; setzniguess(A); readpenalty();
}
static void do_SBC(uint16_t a) {
  uint8_t m = (uint8_t)~readthememory(a);
  unsigned r = (unsigned)A + m + (P & F_C);
  P = (uint8_t)((P & ~(F_C | F_V)) | (r > 0xFF ? F_C : 0) |
      (((~(A ^ m)) & (A ^ r) & 0x80) ? F_V : 0));
  A = (uint8_t)r; setzniguess(A); readpenalty();
}
static void do_CMP_(uint8_t r, uint8_t m) {
  P = (uint8_t)((P & ~F_C) | (r >= m ? F_C : 0));
  setzniguess((uint8_t)(r - m));
}
static void do_CMP(uint16_t a) { do_CMP_(A, readthememory(a)); readpenalty(); }
static void do_CPX(uint16_t a) { do_CMP_(X, readthememory(a)); readpenalty(); }
static void do_CPY(uint16_t a) { do_CMP_(Y, readthememory(a)); readpenalty(); }
static void do_BIT(uint16_t a) {
  uint8_t m = readthememory(a);
  P = (uint8_t)((P & ~(F_N | F_V | F_Z)) | (m & 0xC0) | ((A & m) == 0 ? F_Z : 0));
  readpenalty();
}
static void do_INC(uint16_t a) { uint8_t m = (uint8_t)(readthememory(a) + 1); writethememory(a, m); setzniguess(m); if (a != 0xFFFF) rmwpenalty(); }
static void do_DEC(uint16_t a) { uint8_t m = (uint8_t)(readthememory(a) - 1); writethememory(a, m); setzniguess(m); if (a != 0xFFFF) rmwpenalty(); }
static void do_ASL(uint16_t a) {
  uint8_t m = (a == 0xFFFF) ? A : readthememory(a);
  P = (uint8_t)((P & ~F_C) | (m >> 7));
  m <<= 1;
  if (a == 0xFFFF) A = m; else { writethememory(a, m); rmwpenalty(); }
  setzniguess(m);
}
static void do_LSR(uint16_t a) {
  uint8_t m = (a == 0xFFFF) ? A : readthememory(a);
  P = (uint8_t)((P & ~F_C) | (m & 1));
  m >>= 1;
  if (a == 0xFFFF) A = m; else { writethememory(a, m); rmwpenalty(); }
  setzniguess(m);
}
static void do_ROL(uint16_t a) {
  uint8_t m = (a == 0xFFFF) ? A : readthememory(a);
  uint8_t c = P & F_C;
  P = (uint8_t)((P & ~F_C) | (m >> 7));
  m = (uint8_t)((m << 1) | c);
  if (a == 0xFFFF) A = m; else { writethememory(a, m); rmwpenalty(); }
  setzniguess(m);
}
static void do_ROR(uint16_t a) {
  uint8_t m = (a == 0xFFFF) ? A : readthememory(a);
  uint8_t c = P & F_C;
  P = (uint8_t)((P & ~F_C) | (m & 1));
  m = (uint8_t)((m >> 1) | (c << 7));
  if (a == 0xFFFF) A = m; else { writethememory(a, m); rmwpenalty(); }
  setzniguess(m);
}
static void do_JMP(uint16_t a) { PC = a; cyclesacrossed -= 1;  }
static void do_JMPI(uint16_t p) {
  PC = (uint16_t)(readthememory(p) | (readthememory((uint16_t)((p & 0xFF00) | (uint8_t)(p + 1))) << 8));
  cyclesacrossed += 1;
}
static void do_JSR(uint16_t a) {
  uint16_t r = (uint16_t)(PC - 1);
  pushtothestack((uint8_t)(r >> 8)); pushtothestack((uint8_t)r);
  PC = a;
  cyclesacrossed += 2;
}
static void do_RTS(void) { uint16_t lo = pullfromthestack(), hi = pullfromthestack(); PC = (uint16_t)(((hi << 8) | lo) + 1); cyclesacrossed += 4; }
static void do_RTI(void) {
  P = (uint8_t)((pullfromthestack() & ~F_B) | F_U);
  uint16_t lo = pullfromthestack(), hi = pullfromthestack(); PC = (uint16_t)((hi << 8) | lo);
  cyclesacrossed += 4;
}
static void do_BRK(void) {
  PC++;
  pushtothestack((uint8_t)(PC >> 8)); pushtothestack((uint8_t)PC);
  pushtothestack((uint8_t)(P | F_B | F_U));
  P |= F_I;
  PC = (uint16_t)(readthememory(0xFFFE) | (readthememory(0xFFFF) << 8));
  cyclesacrossed += 7;
}
static void do_PHP(void) { pushtothestack((uint8_t)(P | F_B | F_U)); cyclesacrossed += 1; }
static void do_PLP(void) { P = (uint8_t)((pullfromthestack() & ~F_B) | F_U); cyclesacrossed += 2; }
static void do_PHA(void) { pushtothestack(A); cyclesacrossed += 1; }
static void do_PLA(void) { A = pullfromthestack(); setzniguess(A); cyclesacrossed += 2; }
static void do_TAX(void) { X = A; setzniguess(X); }
static void do_TXA(void) { A = X; setzniguess(A); }
static void do_TAY(void) { Y = A; setzniguess(Y); }
static void do_TYA(void) { A = Y; setzniguess(A); }
static void do_TSX(void) { X = SP; setzniguess(X); }
static void do_TXS(void) { SP = X; }
static void do_INX(void) { X++; setzniguess(X); }
static void do_INY(void) { Y++; setzniguess(Y); }
static void do_DEX(void) { X--; setzniguess(X); }
static void do_DEY(void) { Y--; setzniguess(Y); }
static void do_CLC(void) { P &= ~F_C; }
static void do_SEC(void) { P |= F_C; }
static void do_CLI(void) { P &= ~F_I; }
static void do_SEI(void) { P |= F_I; }
static void do_CLV(void) { P &= ~F_V; }
static void do_CLD(void) { P &= ~F_D; }
static void do_SED(void) { P |= F_D; }
static void do_NOP(void) {  }

static void branch(int cond, uint16_t target) {
  if (cond) {
    cyclesacrossed += 1;
    if (((PC ^ target) & 0xFF00) != 0) cyclesacrossed += 1;
    PC = target;
  }
}
static void do_BPL(uint16_t a) { branch(!(P & F_N), a); }
static void do_BMI(uint16_t a) { branch(P & F_N, a); }
static void do_BVC(uint16_t a) { branch(!(P & F_V), a); }
static void do_BVS(uint16_t a) { branch(P & F_V, a); }
static void do_BCC(uint16_t a) { branch(!(P & F_C), a); }
static void do_BCS(uint16_t a) { branch(P & F_C, a); }
static void do_BNE(uint16_t a) { branch(!(P & F_Z), a); }
static void do_BEQ(uint16_t a) { branch(P & F_Z, a); }

static uint16_t iladdr(uint8_t op) {
  switch (op) {
    case 0x03: case 0x23: case 0x43: case 0x63: case 0x83: case 0xA3: case 0xC3: case 0xE3: return A_indx();
    case 0x07: case 0x27: case 0x47: case 0x67: case 0x87: case 0xA7: case 0xC7: case 0xE7: return A_zp();
    case 0x97: case 0xB7: return A_zpy();
    case 0x17: case 0x37: case 0x57: case 0x77: case 0xD7: case 0xF7: return A_zpx();
    case 0x0F: case 0x2F: case 0x4F: case 0x6F: case 0x8F: case 0xAF: case 0xCF: case 0xEF: return A_abs();
    case 0x1F: case 0x3F: case 0x5F: case 0x7F: case 0x9C: case 0xDF: case 0xFF: return A_abx();
    case 0x1B: case 0x3B: case 0x5B: case 0x7B: case 0x9B: case 0x9E: case 0x9F:
    case 0xBB: case 0xBF: case 0xDB: case 0xFB: return A_aby();
    case 0x13: case 0x33: case 0x53: case 0x73: case 0x93: case 0xB3: case 0xD3: case 0xF3: return A_indy();
    default: return A_imm();
  }
}
static int do_undoc(uint8_t op) {
  switch (op) {
    case 0x02: case 0x12: case 0x22: case 0x32: case 0x42: case 0x52:
    case 0x62: case 0x72: case 0x92: case 0xB2: case 0xD2: case 0xF2:
      return 1;
    case 0x04: case 0x44: case 0x64: case 0x14: case 0x34: case 0x54: case 0x74: case 0xD4: case 0xF4:
    case 0x0C: case 0x1C: case 0x3C: case 0x5C: case 0x7C: case 0xDC: case 0xFC:
    case 0x80: case 0x82: case 0x89: case 0xC2: case 0xE2:
      (void)iladdr(op); return 1;
    case 0x1A: case 0x3A: case 0x5A: case 0x7A: case 0xDA: case 0xFA:
      return 1;
    case 0xA7: case 0xB7: case 0xAF: case 0xBF: case 0xA3: case 0xB3: {
      uint8_t m = readthememory(iladdr(op)); A = m; X = m; setzniguess(m); return 1; }
    case 0xAB: { uint8_t m = readthememory(iladdr(op)); A = X = (uint8_t)((A | 0xEE) & m); setzniguess(A); return 1; }
    case 0x87: case 0x97: case 0x8F: case 0x83: writethememory(iladdr(op), (uint8_t)(A & X)); return 1;
    case 0xC7: case 0xD7: case 0xCF: case 0xDF: case 0xC3: case 0xDB: {
      uint16_t a = iladdr(op); do_DEC(a); do_CMP(a); return 1; }
    case 0xE7: case 0xF7: case 0xEF: case 0xFF: case 0xE3: case 0xFB: {
      uint16_t a = iladdr(op); do_INC(a); do_SBC(a); return 1; }
    case 0x07: case 0x17: case 0x0F: case 0x1F: case 0x03: case 0x13: {
      uint16_t a = iladdr(op); do_ASL(a); do_ORA(a); return 1; }
    case 0x27: case 0x37: case 0x2F: case 0x3F: case 0x23: case 0x33: {
      uint16_t a = iladdr(op); do_ROL(a); do_AND(a); return 1; }
    case 0x47: case 0x57: case 0x4F: case 0x5F: case 0x43: case 0x53: {
      uint16_t a = iladdr(op); do_LSR(a); do_EOR(a); return 1; }
    case 0x67: case 0x77: case 0x6F: case 0x7F: case 0x63: case 0x73: {
      uint16_t a = iladdr(op); do_ROR(a); do_ADC(a); return 1; }
    case 0x0B: case 0x2B: {
      A &= readthememory(A_imm()); setzniguess(A);
      P = (uint8_t)((P & ~F_C) | ((A & 0x80) ? F_C : 0)); return 1; }
    case 0x4B: {
      A &= readthememory(A_imm());
      P = (uint8_t)((P & ~F_C) | (A & 1)); A >>= 1; setzniguess(A); return 1; }
    case 0x6B: {
      A &= readthememory(A_imm());
      A = (uint8_t)((A >> 1) | ((P & F_C) ? 0x80 : 0));
      setzniguess(A);
      P = (uint8_t)((P & ~(F_C | F_V)) | ((A & 0x40) ? F_C : 0) |
                    ((((A >> 6) ^ (A >> 5)) & 1) ? F_V : 0));
      return 1; }
    case 0xCB: {
      uint8_t m = readthememory(A_imm());
      unsigned r = (unsigned)((A & X) - m);
      X = (uint8_t)r; setzniguess(X);
      P = (uint8_t)((P & ~F_C) | (r < 0x100 ? F_C : 0)); return 1; }
    case 0xEB: do_SBC(A_imm()); return 1;
    case 0xBB: {
      uint8_t m = readthememory(iladdr(op)); A = X = SP = (uint8_t)(m & SP);
      setzniguess(A); return 1; }
    case 0x8B: {
      uint8_t m = readthememory(A_imm()); A = (uint8_t)((A | 0xEE) & X & m);
      setzniguess(A); return 1; }
    case 0x9E: { uint16_t a = iladdr(op); writethememory(a, (uint8_t)(X & (((a >> 8) + 1) & 0xFF))); return 1; }
    case 0x9C: { uint16_t a = iladdr(op); writethememory(a, (uint8_t)(Y & (((a >> 8) + 1) & 0xFF))); return 1; }
    case 0x93: case 0x9F: { uint16_t a = iladdr(op); writethememory(a, (uint8_t)(A & X & (((a >> 8) + 1) & 0xFF))); return 1; }
    case 0x9B: { uint16_t a = iladdr(op); SP = (uint8_t)(A & X); writethememory(a, (uint8_t)(SP & (((a >> 8) + 1) & 0xFF))); return 1; }
    default: return 0;
  }
}

static void exec(uint8_t op) {
  long c0 = cyclesacrossed;
  g_modecross = g_pcross = 0;
  if (!do_undoc(op)) {
#include "cpu_ops.h"
  }
  if (cyclesacrossed == c0) cyclesacrossed += 2;
}

static void do_nmi(void) {
  luarunevent(LUAEV_NMI);
  pushtothestack((uint8_t)(PC >> 8)); pushtothestack((uint8_t)PC);
  pushtothestack((uint8_t)((P & ~F_B) | F_U));
  P |= F_I;
  PC = (uint16_t)(readthememory(0xFFFA) | (readthememory(0xFFFB) << 8));
  cyclesacrossed += 7;
  ppustepper(21);
}

static uint16_t nt_addr(uint16_t a) {
  int idx = (a >> 10) & 3;
  int phys;
  if (MIRROR_MODE < 2) phys = MIRROR_MODE;
  else if (MIRROR_MODE == 2) phys = idx & 1;
  else phys = idx >> 1;
  return (uint16_t)(phys * 0x400 + (a & 0x3FF));
}
static uint8_t pal_read(uint8_t a) {
  uint8_t i = a & 0x1F;
  if ((i & 0x13) == 0x10) i &= 0x0F;
  return thePALETTEram[i];
}
static void pal_write(uint8_t a, uint8_t val) {
  uint8_t i = a & 0x1F;
  if ((i & 0x13) == 0x10) i &= 0x0F;
  thePALETTEram[i] = val & 0x3F;
}

static int themapper(void) {
  if (MAPPER == 116) {
    int m = mmc116mode & 3;
    if (m == 1) return 4;
    if (m == 2 || m == 3) return 1;
    return 0;
  }
  return MAPPER;
}

static uint8_t prg_byte(uint16_t a) {
  int off;
  int MP = themapper();
  if (MP == 2) {
    int bank = (a < 0xC000) ? prg_bank : (PRG_LEN / 16384 - 1);
    off = bank * 16384 + (a & 0x3FFF);
  } else if (MP == 4) {
    int banks = PRG_LEN / 8192;
    int slot = (int)((a - 0x8000) >> 13);
    int bank;
    if (banks < 1) banks = 1;
    if (slot == 0) bank = (mmc3sel & 0x40) ? banks - 2 : mmc3regs[6];
    else if (slot == 1) bank = mmc3regs[7];
    else if (slot == 2) bank = (mmc3sel & 0x40) ? mmc3regs[6] : banks - 2;
    else bank = banks - 1;
    off = ((bank % banks) + banks) % banks * 8192 + (a & 0x1FFF);
  } else if (MP == 1) {
    int banks = PRG_LEN / 16384;
    int mode = (mmc_ctrl >> 2) & 3;
    int bank;
    if (banks < 1) banks = 1;
    if (mode < 2) {
      int pairs = banks & ~1;
      if (pairs < 2) pairs = 2;
      int base = (mmc_prg & 0x0E) % pairs;
      bank = (a < 0xC000) ? base : base + 1;
    } else if (mode == 2) {
      bank = (a < 0xC000) ? 0 : (mmc_prg % banks);
    } else {
      bank = (a < 0xC000) ? (mmc_prg % banks) : (banks - 1);
    }
    off = bank * 16384 + (a & 0x3FFF);
  } else {
    off = (PRG_LEN == 16384) ? ((a - 0x8000) & 0x3FFF) : (a - 0x8000);
  }
  if (off < 0 || off >= PRG_LEN) return 0;
  return PRG[off];
}
static int chr_offset(uint16_t a) {
  int off;
  int MP = themapper();
  if (MP == 3) off = (chr_bank * 0x2000 + (a & 0x1FFF)) % CHR_LEN;
  else if (MP == 4) {
    int ea = (a & 0x1FFF);
    if (mmc3sel & 0x80) ea ^= 0x1000;
    int slot = ea >> 11;
    int bank;
    if (slot < 2) bank = (mmc3regs[0] & 0xFE) + slot;
    else if (slot < 4) bank = (mmc3regs[1] & 0xFE) + (slot - 2);
    else bank = mmc3regs[slot - 2];
    off = (bank * 1024 + (ea & 0x3FF)) % CHR_LEN;
  }
  else if (MP == 1) {
    if (mmc_ctrl & 0x10) {
      int b = (a < 0x1000) ? mmc_chr0 : mmc_chr1;
      off = (b * 0x1000 + (a & 0x0FFF)) % CHR_LEN;
    } else off = (((mmc_chr0 & 0x1E) * 0x1000) + (a & 0x1FFF)) % CHR_LEN;
  }
  else off = a & 0x1FFF;
  if (MAPPER == 116) off = (off + mmc116outer) % CHR_LEN;
  return off;
}

static uint8_t chr_byte(uint16_t a) {
  return CHR[chr_offset(a)];
}

static uint8_t readthememoryinner(uint16_t a) {
  if (a < 0x2000) return theRAM[a & 0x7FF];
  if (a < 0x4000) {
    switch (a & 7) {
      case 2: { uint8_t s = thestatusbyte; thestatusbyte &= ~0x80; thewritewitch = 0; return (uint8_t)((s & 0xE0) | (theppureadbuffer & 0x1F)); }
      case 4: return theSPRITEtable[theoamaddress];
      case 7: {
        uint16_t ad = (uint16_t)(v & 0x3FFF);
        uint8_t val;
        if (ad >= 0x3F00) { val = pal_read((uint8_t)ad); theppureadbuffer = theNAMETABLES[nt_addr((uint16_t)(ad - 0x1000))]; }
        else if (ad < 0x2000) { val = theppureadbuffer; theppureadbuffer = chr_byte(ad); }
        else { val = theppureadbuffer; theppureadbuffer = theNAMETABLES[nt_addr(ad)]; }
        v = (uint16_t)((v + ((thecontrolbyte & 4) ? 32 : 1)) & 0x7FFF);
        return val;
      }
      default: return 0;
    }
  }
  if (a == 0x4016) {
    uint8_t b = (uint8_t)((theshiftregister >> 7) & 1);
    theshiftregister = (uint8_t)(theshiftregister << 1);
    /* top bits float high on a real pad, and payloads that only rewrite bit 0
       depend on reading $40 back here */
    return (uint8_t)(0x40 | b);
  }
  if (a == 0x4017) return 0x40;
  if (a >= 0x6000 && a < 0x8000) return PRGRAM[a & 0x1FFF];
  if (a >= 0x8000) return prg_byte(a);
  return 0;
}

static void writethememoryinner(uint16_t a, uint8_t val) {
  if (a < 0x2000) { theRAM[a & 0x7FF] = val; return; }
  if (a < 0x4000) {
    switch (a & 7) {
      case 0: thecontrolbyte = val; t = (uint16_t)((t & 0xF3FF) | ((val & 3) << 10)); rememberthescrolliguess(); break;
      case 1: themaskbyte = val; break;
      case 3: theoamaddress = val; break;
      case 4: theSPRITEtable[theoamaddress++] = val; break;
      case 5:
        if (!thewritewitch) { t = (uint16_t)((t & 0x7FE0) | (val >> 3)); finex = val & 7; thewritewitch = 1; }
        else { t = (uint16_t)((t & 0x0C1F) | ((val & 7) << 12) | ((val & 0xF8) << 2)); thewritewitch = 0; }
        rememberthescrolliguess();
        break;
      case 6:
        if (!thewritewitch) { t = (uint16_t)((t & 0x00FF) | ((val & 0x3F) << 8)); thewritewitch = 1; }
        else { t = (uint16_t)((t & 0xFF00) | val); v = t; thewritewitch = 0; rememberthescrolliguess(); }
        break;
      case 7: {
        uint16_t ad = (uint16_t)(v & 0x3FFF);
        if (ad < 0x2000) CHR[chr_offset(ad)] = val;
        else if (ad < 0x3F00) {
          uint16_t na = nt_addr(ad);
          if (theNAMETABLES[na] != 0 && theNAMETABLES[na] != val) theGHOSTS[na] = theNAMETABLES[na];
          theNAMETABLES[na] = val;
        }
        else pal_write((uint8_t)ad, val);
        v = (uint16_t)((v + ((thecontrolbyte & 4) ? 32 : 1)) & 0x7FFF);
        break;
      }
    }
    return;
  }
  if (a == 0x4014) {
    uint16_t base = (uint16_t)(val << 8);
    for (int i = 0; i < 256; i++) theSPRITEtable[(uint8_t)(theoamaddress + i)] = readthememory((uint16_t)(base + i));
    cyclesacrossed += 513;
    return;
  }
  if (a == 0x4016) {
    if (val & 1) theshiftregister = thepadthing;
    return;
  }
  if (a >= 0x4000 && a < 0x4018) { apu_write(a, val); return; }
  if (MAPPER == 116 && (a & 0xE100) == 0x4100) {
    mmc116mode = val & 3;
    mmc116outer = (val & 0x10) ? 0x40000 : 0;
    return;
  }
  if (a >= 0x6000 && a < 0x8000) { PRGRAM[a & 0x1FFF] = val; return; }
  if (a >= 0x8000) {
    if (MAPPER == 2) { prg_bank = val % (PRG_LEN / 16384); return; }
    if (MAPPER == 3) { chr_bank = val & 3; return; }
    if (themapper() == 4) {
      switch (a & 0xE001) {
        case 0x8000: mmc3sel = val; break;
        case 0x8001: mmc3regs[mmc3sel & 7] = val; break;
        case 0xA000: MIRROR_MODE = val & 3; break;
        case 0xA001: break;
        case 0xC000: mmc3latch = val; break;
        case 0xC001: mmc3reload = 1; break;
        case 0xE000: mmc3enable = 0; mmc3pending = 0; break;
        case 0xE001: mmc3enable = 1; break;
      }
      return;
    }
    if (themapper() == 1) {
      if (val & 0x80) { sreg = 0x10; sregcount = 0; mmc_ctrl |= 0x0C; MIRROR_MODE = mmc_ctrl & 3; return; }
      sreg = (uint8_t)((sreg >> 1) | ((val & 1) << 4));
      if (++sregcount < 5) return;
      switch ((a >> 13) & 3) {
        case 0: mmc_ctrl = (uint8_t)(sreg & 0x1F); MIRROR_MODE = mmc_ctrl & 3; break;
        case 1: mmc_chr0 = (uint8_t)(sreg & 0x1F); break;
        case 2: mmc_chr1 = (uint8_t)(sreg & 0x1F); break;
        case 3: mmc_prg = (uint8_t)(sreg & 0x1F); break;
      }
      sreg = 0x10; sregcount = 0;
      return;
    }
    return;
  }
}

static void rememberthescrolliguess(void) {
  int sx = (t & 0x1F) * 8 + finex;
  int sy = ((t >> 5) & 0x1F) * 8 + ((t >> 12) & 7);
  int nx = (t >> 10) & 1, ny = (t >> 11) & 1;
  if (howmanydots >= VISIBLEDOTS) {
    pendingscrollx = (uint16_t)sx; pendingscrolly = (uint16_t)sy;
    pendingntx = (uint8_t)nx;  pendingnty = (uint8_t)ny;
    return;
  }
  int from = (int)(howmanydots / 341);
  if (from < 0) from = 0;
  if (from > 239) from = 239;
  for (int y = from; y < 240; y++) {
    scrollxforeachrow[y] = (uint16_t)sx; scrollyforeachrow[y] = (uint16_t)sy;
    ntxforeachrow[y] = (uint8_t)nx;  ntyforeachrow[y] = (uint8_t)ny;
  }
}

static uint32_t shader_bits(uint32_t c) {
  int r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;

  if (themaskbyte & 0x01) {
    r = 255 - r; g = 255 - g; b = 255 - b;
    g = (g * 3) / 4;
  }
  if (themaskbyte & 0x20) {
    r = r * 17 / 10;
    b = b / 4;
    g = g * 5 / 4;
  }
  if (themaskbyte & 0x40) {
    r = r / 2;
    g = g * 6 / 10;
    b = b / 2;
  }
  if (themaskbyte & 0x80) {
    b = b + 70;
    g = g / 2;
  }
  if (r > 255) r = 255;
  if (g > 255) g = 255;
  if (b > 255) b = 255;
  return 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

#define AUDIO_RATE 22050

static uint8_t APU[0x18];

static const uint8_t lentab[32] = {
  10,254,20,2,40,4,80,6,160,8,60,10,14,12,26,14,
  12,16,24,18,48,20,96,22,192,24,72,26,16,28,32,30
};
static const uint8_t noisetab[16] = {
  4,8,16,32,64,96,128,160,202,254,380,508,762,1016,2034,4068
};
static const uint8_t dutyseq[4][8] = {
  {0,1,0,0,0,0,0,0},
  {0,1,1,0,0,0,0,0},
  {0,1,1,1,1,0,0,0},
  {1,0,0,1,1,1,1,1}
};

static int alen[4];
static int aenvv[4], aenvd[4];
static double aphase[4], asweepacc[2];
static int atimer[2], asweepcnt[2];
#define PULSEFLAT 0.9715
static int tridrone = -1;
static int dmcdac = 64;

#define DACMAXEV 4096
static long dacevcy[DACMAXEV];
static uint8_t dacevval[DACMAXEV];
static int ndacev = 0;
static long dacbasecy = 0;
static uint8_t daclast = 64;
static double drifting = 1.0;
static uint32_t anoise = 1;
#define APUCLK 1789773.0

static void apu_write(uint16_t a, uint8_t v) {
  if (a >= 0x4018) return;
  if (a == 0x4011) {
    /* samples arrive ~130 times a frame, so keep the write and the cycle it
       landed on instead of rendering the frame from its end state */
    dmcdac = v & 0x7F;
    if (ndacev < DACMAXEV) { dacevcy[ndacev] = cyclesacrossed - dacbasecy; dacevval[ndacev] = (uint8_t)dmcdac; ndacev++; }
    else dacevval[DACMAXEV - 1] = (uint8_t)dmcdac;
  }
  APU[a & 0x1F] = v;
  if (soundsituation == SND_BEEP) makethespeakerbeep(a, v);
  if (a == 0x4015) {
    for (int k = 0; k < 4; k++) if (k != 2 && !(v & (1 << k))) alen[k] = 0;
    return;
  }
  if (a == 0x4017) return;
  if (a < 0x4000 || a > 0x400F) return;
  int c = (a - 0x4000) >> 2;
  int r = a & 3;
  if (c < 2) {
    if (r == 1) { asweepacc[c] = 0; return; }
    if (r == 2) { atimer[c] = (atimer[c] & 0x700) | v; return; }
    if (r == 3) {
      atimer[c] = (atimer[c] & 0xFF) | ((v & 7) << 8);
      alen[c] = lentab[(v >> 3) & 0x1F];
      aenvv[c] = 15; aenvd[c] = 0; aphase[c] = 0;
      drifting = 1.0;
    }
    return;
  }
  if (c == 2) {
    if (r == 2 || r == 3) {
      if (r == 2) { APU[0x0A] = v; }
      alen[2] = lentab[(v >> 3) & 0x1F];
      aphase[2] = 0;
      drifting = 1.0;
      int t = APU[0x0A] | ((APU[0x0B] & 7) << 8);
      if (t >= 8) tridrone = t;
    }
    return;
  }
  if (r == 2) { anoise = 1; }
  if (r == 3) { alen[3] = lentab[(v >> 3) & 0x1F]; aenvv[3] = 15; aenvd[3] = 0; }
}

static int apu_pulse(int c) {
  int t = atimer[c];
  if (t < 8) t = 8;
  aphase[c] += APUCLK / (16.0 * (t + 1)) * 8.0 * PULSEFLAT * drifting / (double)AUDIO_RATE;
  while (aphase[c] >= 8.0) aphase[c] -= 8.0;
  int d = APU[0x00 + c * 4];
  int vol = (d & 0x10) ? (d & 15) : aenvv[c];
  int dd = (d >> 6) & 3;
  if (dd == 2 || dd == 1) dd = 0;
  if (alen[c] == 0) return 0;
  return dutyseq[dd][(int)aphase[c]] ? vol : 0;
}

static int apu_tri(void) {
  if (tridrone < 0) return 0;
  if (alen[2] == 0) return 0;
  int t = tridrone;
  aphase[2] += APUCLK / ((t + 1) * 32.0) * 32.0 * drifting / (double)AUDIO_RATE;
  while (aphase[2] >= 32.0) aphase[2] -= 32.0;
  int step = (int)aphase[2];
  return step < 16 ? 15 - step : step - 16;
}

static int apu_noise(void) {
  int p = APU[0x0E] & 15;
  aphase[3] += APUCLK / (noisetab[p] * 0.25) * drifting / (double)AUDIO_RATE;
  int steps = 0;
  while (aphase[3] >= 1.0) { aphase[3] -= 1.0; steps++; if (steps > 64) break; }
  for (int i = 0; i < steps; i++) {
    uint32_t fb = (anoise ^ (anoise >> 1)) & 1;
    anoise = (anoise >> 1) | (fb << 14);
  }
  int d = APU[0x0C];
  int vol = (d & 0x10) ? (d & 15) : aenvv[3];
  if (alen[3] == 0) return 0;
  return (anoise & 1) ? vol : -vol;
}

static void apu_clock_frames(void) {
  for (int k = 0; k < 4; k++) {
    int halt = 0, d = 0;
    if (k < 2) d = APU[0x00 + k * 4];
    else if (k == 2) d = APU[0x08];
    else d = APU[0x0C];
    halt = (d & 0x20) ? 1 : 0;
    if (!(d & 0x10) && !halt) {
      if (aenvd[k] > 0) aenvd[k]--;
      else if (aenvv[k] > 0) { aenvv[k]--; aenvd[k] = (d & 15); }
    }
    if (k == 2) { if (!((APU[0x08] >> 7) & 1) && alen[2] > 0) alen[2]--; }
    else if (!halt && alen[k] > 0) alen[k]--;
  }
  for (int c = 0; c < 2; c++) asweepcnt[c] = 0;
}

static void apu_fill(uint8_t *dst, int n) {
  static double frameacc = 0, dcbias = 0, aplp = 0;
  long total = cyclesacrossed - dacbasecy;
  if (total < 1) total = 1;
  int evi = 0;
  uint8_t dac = daclast;
  for (int i = 0; i < n; i++) {
    long cyc = (long)((double)total * (double)i / (double)n);
    while (evi < ndacev && dacevcy[evi] <= cyc) { dac = dacevval[evi]; evi++; }
    drifting *= 0.999995;
    if (drifting < 0.5) drifting = 0.5;
    frameacc += 240.0 / (double)AUDIO_RATE;
    if (frameacc >= 1.0) { frameacc -= 1.0; apu_clock_frames(); }
    int mix = 0;
    if (APU[0x15] & 1) mix += apu_pulse(0);
    if (APU[0x15] & 2) mix += apu_pulse(1);
    if (tridrone >= 0) mix += apu_tri();
    if (APU[0x15] & 8) mix += apu_noise() * 4;
    dcbias += (mix - dcbias) * 0.002;
    aplp += ((mix - dcbias) - aplp) * 0.8;
    int v = (int)(aplp * 6.0) + (dac - 64) * 3 / 2;
    if (v > 124) v = 124;
    if (v < -124) v = -124;
    dst[i] = (uint8_t)(v + 128);
  }
  if (ndacev) daclast = dacevval[ndacev - 1];
  dacbasecy = cyclesacrossed;
  ndacev = 0;
}

#define COLSRCX 0
#define COLDSTX 248
#define COLW 8
#define COLTOPY 32
#define COLEVERY 6
static uint32_t colcache[240 * COLW];
static int colrefresh = 1;

static void draweverything(void) {
  const uint8_t *nt = theNAMETABLES;
  colrefresh = ((howmanyframes % COLEVERY) == 0);
  if ((howmanyframes % GHOSTLIFE) == 0) memset(theGHOSTS, 0, sizeof(theGHOSTS));

  for (int y = 0; y < 240; y++) {
    int scrollX = scrollxforeachrow[y];
    int scrollY = scrollyforeachrow[y];
    int ntxBit = ntxforeachrow[y], ntyBit = ntyforeachrow[y];
    for (int x = 0; x < 256; x++) {
      uint8_t ci = 0, palidx = 0;
      if (themaskbyte & 0x08) {
        int px = x + scrollX, py = y + scrollY;
        int cx = (px >> 3) & 31, cy = (py >> 3);
        int fx = px & 7, fy = py & 7;
        int ntx = ntxBit ^ ((px >> 8) & 1);
        int nty = ntyBit;
        cy %= 30;
        int phys;
        if (MIRROR_MODE < 2) phys = MIRROR_MODE;
        else if (MIRROR_MODE == 2) phys = ntx & 1;
        else phys = (ntx ^ (nty & 1)) & 1;
        int base = phys * 0x400;
        uint8_t tile = nt[base + cy * 32 + cx];
        uint8_t attr = nt[base + 0x3C0 + ((cy >> 2) << 3) + (cx >> 2)];
        int shift = ((cy & 2) << 1) | (cx & 2);
        palidx = (uint8_t)((attr >> shift) & 3);
        uint16_t pat = (uint16_t)(((thecontrolbyte & 0x10) ? 0x1000 : 0) + tile * 16 + fy);
        uint8_t lo = chr_byte(pat), hi = chr_byte((uint16_t)(pat + 8));
        ci = (uint8_t)(((lo >> (7 - fx)) & 1) | (((hi >> (7 - fx)) & 1) << 1));
        if (!ci) {
          uint8_t gt = theGHOSTS[base + cy * 32 + cx];
          if (gt && gt != tile) {
            uint16_t gpat = (uint16_t)(((thecontrolbyte & 0x10) ? 0x1000 : 0) + gt * 16 + fy);
            uint8_t glo = chr_byte(gpat), ghi = chr_byte((uint16_t)(gpat + 8));
            uint8_t gci = (uint8_t)(((glo >> (7 - fx)) & 1) | (((ghi >> (7 - fx)) & 1) << 1));
            if (gci) ci = gci;
          }
        }
      }
      uint32_t col = ci ? PAL[pal_read((uint8_t)(palidx * 4 + ci)) & 0x3F] : PAL[pal_read(0) & 0x3F];
      thePIXELS[y * 256 + x] = shader_bits(col);
    }
  }

  if (!(themaskbyte & 0x10)) return;
  int h = (thecontrolbyte & 0x20) ? 16 : 8;
  int spbase = (thecontrolbyte & 0x08) ? 0x1000 : 0;
  uint32_t backdrop = shader_bits(PAL[pal_read(0) & 0x3F]);
  for (int s = 0; s < 64; s++) {
    if (((s + (int)howmanyframes) % FLICKEREVERY) == 0) continue;
    int sy = theSPRITEtable[s * 4] + 1;
    int tile = theSPRITEtable[s * 4 + 1], attr = theSPRITEtable[s * 4 + 2], sx = theSPRITEtable[s * 4 + 3];
    for (int row = 0; row < h; row++) {
      int y = sy + row;
      if (y < 0 || y > 239) continue;
      int pr = (attr & 0x80) ? (h - 1 - row) : row;
      uint16_t pat = (uint16_t)(((h == 16) ? ((tile & 1) * 0x1000 + ((tile & 0xFE) + (pr >> 3)) * 16) : (spbase + tile * 16)) + (pr & 7));
      uint8_t lo = chr_byte(pat), hi = chr_byte((uint16_t)(pat + 8));
      for (int px = 0; px < 8; px++) {
        int bit = (attr & 0x40) ? px : 7 - px;
        uint8_t ci = (uint8_t)(((lo >> bit) & 1) | (((hi >> bit) & 1) << 1));
        if (!ci) continue;
        int x = sx + px;
        if (x > 255) continue;
        uint32_t *dst = &thePIXELS[y * 256 + x];
        if ((attr & 0x20) && (*dst != backdrop)) continue;
        *dst = shader_bits(PAL[pal_read((uint8_t)(16 + (attr & 3) * 4 + ci)) & 0x3F]);
      }
    }
  }

  for (int y = COLTOPY; y < 240; y++) {
    for (int x = 0; x < COLW; x++) {
      uint32_t *c = &colcache[(y - COLTOPY) * COLW + x];
      if (colrefresh) *c = thePIXELS[y * 256 + COLSRCX + x];
      thePIXELS[y * 256 + COLDSTX + x] = *c;
    }
  }
  thestatusbyte |= 0;
}

static void mmc3clock(void) {
  if (mmc3count == 0 || mmc3reload) { mmc3count = mmc3latch; mmc3reload = 0; }
  else mmc3count--;
  if (mmc3count == 0 && mmc3enable) mmc3pending = 1;
}

static void ppustepper(int cycles) {
  howmanydots += cycles * 3;
  if (themapper() == 4) {
    int line = (int)(howmanydots / 341);
    if (line != mmc3lastline) { mmc3lastline = line; if (line < 240) mmc3clock(); }
  }
  if (!spritezerofired && (themaskbyte & 0x10) && howmanydots >= SPRITEZERODOT && howmanydots < VISIBLEDOTS) { thestatusbyte |= 0x40; spritezerofired = 1; }
  if (!vblankwasset && howmanydots >= VISIBLEDOTS) {
    vblankwasset = 1;
    thestatusbyte |= 0x80;
    if (thecontrolbyte & 0x80) nmiiswaiting = 1;
  }
  if (howmanydots >= FRAMEDOTS) {
    howmanydots -= FRAMEDOTS;
    mmc3lastline = -1;
    thestatusbyte &= ~0xC0;
    vblankwasset = 0;
    howmanyframes++;
    spritezerofired = 0;
    draweverything();
    for (int y = 0; y < 240; y++) { scrollxforeachrow[y] = pendingscrollx; scrollyforeachrow[y] = pendingscrolly; ntxforeachrow[y] = pendingntx; ntyforeachrow[y] = pendingnty; }
    frameisready = 1;
    luarunevent(LUAEV_ENDFRAME);
  }
}

static void do_irq(void) {
  pushtothestack((uint8_t)(PC >> 8)); pushtothestack((uint8_t)PC);
  pushtothestack((uint8_t)((P & ~F_B) | F_U));
  P |= F_I;
  PC = (uint16_t)(readthememory(0xFFFE) | (readthememory(0xFFFF) << 8));
  cyclesacrossed += 7;
  ppustepper(21);
}

static void startover(void) {
  memset(theGHOSTS, 0, sizeof(theGHOSTS));
  tridrone = -1;
  dmcdac = 64; daclast = 64; ndacev = 0; dacbasecy = 0;
  aphase[2] = 0.0;
  memset(theRAM, 0, sizeof(theRAM));
  memset(theNAMETABLES, 0, sizeof(theNAMETABLES));
  memset(thePALETTEram, 0, sizeof(thePALETTEram));
  memset(theSPRITEtable, 0, sizeof(theSPRITEtable));
  memset(thePIXELS, 0, sizeof(thePIXELS));
  A = X = Y = 0; SP = 0xFD; P = F_I | F_U; cyclesacrossed = 0;
  thecontrolbyte = themaskbyte = thestatusbyte = theoamaddress = theppureadbuffer = 0;
  t = v = 0; finex = 0; thewritewitch = 0;
  howmanydots = 0; frameisready = 0; nmiiswaiting = 0; vblankwasset = 0; howmanyframes = 0;
  thepadthing = 0; theshiftregister = 0;
  memset(thepadhistory, 0, sizeof(thepadhistory)); wherethepadhistorysat = 0;
  sreg = 0x10; sregcount = 0;
  mmc_ctrl = 0x0C; mmc_chr0 = mmc_chr1 = mmc_prg = 0;
  mmc116mode = 1; mmc116outer = 0;
  mmc3sel = 0; memset(mmc3regs, 0, sizeof(mmc3regs));
  mmc3latch = mmc3count = 0; mmc3reload = mmc3enable = mmc3pending = 0; mmc3lastline = -1;
  if (MAPPER == 1) MIRROR_MODE = 0;
  prg_bank = 0; chr_bank = 0;
  drifting = 1.0;
  PC = (uint16_t)(readthememory(0xFFFC) | (readthememory(0xFFFD) << 8));
  luarunevent(LUAEV_RESET);
}

static void softreset(void) {
  A = X = Y = 0; SP = 0xFD; P = F_I | F_U; cyclesacrossed = 0;
  thecontrolbyte = themaskbyte = thestatusbyte = theoamaddress = theppureadbuffer = 0;
  t = v = 0; finex = 0; thewritewitch = 0;
  howmanydots = 0; frameisready = 0; nmiiswaiting = 0; vblankwasset = 0; spritezerofired = 0;
  theshiftregister = 0; mmc3pending = 0;
  memset(APU, 0, sizeof(APU));
  PC = (uint16_t)(readthememoryinner(0xFFFC) | (readthememoryinner(0xFFFD) << 8));
  luarunevent(LUAEV_RESET);
}

static long g_guardTrips = 0;

static int dooneframe(void) {
  long guard = 0;
  luarunevent(LUAEV_STARTFRAME);
  frameisready = 0;
  while (!frameisready) {
    if (nmiiswaiting) { nmiiswaiting = 0; do_nmi(); }
    else if (mmc3pending && !(P & F_I)) { mmc3pending = 0; do_irq(); }
    uint8_t op = readthememory(PC); PC++;
    long before = cyclesacrossed;
    exec(op);
    wastealittletime();
    ppustepper((int)(cyclesacrossed - before));
    if (++guard > 400000) { g_guardTrips++; return 0; }
  }
  return 1;
}

#define SCRIPT_MAX 128
static struct { int from, to; uint8_t mask; } thescriptlines[SCRIPT_MAX];
static int howmanylinesinscript = 0;
static char thescriptpath[MAXPATHTHING];

static uint8_t buttonbit(const char *name) {
  if (!strcmp(name, "start"))  return 0x10;
  if (!strcmp(name, "select")) return 0x20;
  if (!strcmp(name, "up"))     return 0x08;
  if (!strcmp(name, "down"))   return 0x04;
  if (!strcmp(name, "left"))   return 0x02;
  if (!strcmp(name, "right"))  return 0x01;
  if (!strcmp(name, "a"))      return 0x80;
  if (!strcmp(name, "b"))      return 0x40;
  return 0;
}

static void script_add(const char *name, int a, int b) {
  uint8_t m = buttonbit(name);
  if (!m || howmanylinesinscript >= SCRIPT_MAX) return;
  thescriptlines[howmanylinesinscript].from = a; thescriptlines[howmanylinesinscript].to = b; thescriptlines[howmanylinesinscript].mask = m; howmanylinesinscript++;
}

static const char *parsescriptline(const char *q) {
  char name[24]; int a = 0, b = 0, used = 0;
  while (*q == ' ' || *q == '\t' || *q == ',') q++;
  if (!*q) return q;
  if (sscanf(q, "%23[^@, \t]@%d-%d%n", name, &a, &b, &used) == 3) {
    script_add(name, a, b);
  } else if (sscanf(q, "%23[^@, \t] %d %d%n", name, &a, &b, &used) == 3) {
    script_add(name, a, b);
  } else {
    while (*q && *q != ',') q++;
    return q;
  }
  return q + used;
}

static int parsescripttext(const char *txt) {
  howmanylinesinscript = 0;
  while (*txt) {
    const char *eol = strchr(txt, '\n');
    char line[256];
    size_t len = eol ? (size_t)(eol - txt) : strlen(txt);
    if (len >= sizeof(line)) len = sizeof(line) - 1;
    memcpy(line, txt, len); line[len] = 0;
    char *hash = strchr(line, '#'); if (hash) *hash = 0;
    const char *q = line;
    while (*q) {
      const char *n = parsescriptline(q);
      if (n == q) break;
      q = n;
    }
    if (!eol) break;
    txt = eol + 1;
  }
  return howmanylinesinscript;
}

static int isitamoviefile(const char *path) {
  size_t n = strlen(path);
  if (n > 4 && path[n - 4] == '.') {
    const char *e = path + n - 3;
    if ((e[0] == 'f' || e[0] == 'F') && (e[1] == 'm' || e[1] == 'M') && e[2] == '2') return 1;
  }
  return 0;
}

static int lualoadscript(const char *path);
static int isaluafile(const char *path);
static void luastep(void);
static uint8_t luapadbits;

static int loadthescript(const char *path) {
  if (isitamoviefile(path)) return loadthemovie(path);
  if (isaluafile(path)) return lualoadscript(path);
  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  static char buf[16384];
  size_t n = fread(buf, 1, sizeof(buf) - 1, f);
  fclose(f);
  buf[n] = 0;
  parsescripttext(buf);
  strncpy(thescriptpath, path, MAXPATHTHING - 1);
  thescriptpath[MAXPATHTHING - 1] = 0;
  return howmanylinesinscript;
}

static uint8_t whatdoesscriptwant(int f) {
  uint8_t m = 0;
  for (int i = 0; i < howmanylinesinscript; i++)
    if (f >= thescriptlines[i].from && f < thescriptlines[i].to) m |= thescriptlines[i].mask;
  return m;
}

#include "lua/lua.h"
#include "lua/lauxlib.h"
#include "lua/lualib.h"

static lua_State *theneslua = NULL, *theluathread = NULL;
#define LUACBMAX 24
#define LUAEVMAX 16
static struct { int type, from, to, ref; } luacbs[LUACBMAX];
static int nluacbs = 0, luacbany = 0, luaincallback = 0;
static struct { int type, ref; } luaevs[LUAEVMAX];
static int nlunaevs = 0;

static void luatell(const char *s);

static void luaclearcallbacks(void) {
  nluacbs = 0; luacbany = 0; nlunaevs = 0; luaincallback = 0;
}

static void luarunevent(int type) {
  if (!theneslua || !nlunaevs) return;
  for (int i = nlunaevs - 1; i >= 0; i--) {
    if (luaevs[i].type != type) continue;
    lua_State *L = theneslua;
    lua_rawgeti(L, LUA_REGISTRYINDEX, luaevs[i].ref);
    if (lua_pcall(L, 0, 0, 0) != LUA_OK) {
      const char *e = lua_tostring(L, -1);
      luatell(e ? e : "lua event callback failed");
      lua_pop(L, 1);
    }
  }
}

static uint8_t luarunreadcb(uint16_t a, uint8_t v) {
  if (!luacbany || luaincallback || !theneslua) return v;
  luaincallback = 1;
  for (int i = nluacbs - 1; i >= 0; i--) {
    if (luacbs[i].type != 0) continue;
    if (a < luacbs[i].from || a > luacbs[i].to) continue;
    lua_State *L = theneslua;
    lua_rawgeti(L, LUA_REGISTRYINDEX, luacbs[i].ref);
    lua_pushinteger(L, a);
    lua_pushinteger(L, v);
    if (lua_pcall(L, 2, 1, 0) == LUA_OK) {
      if (lua_isnumber(L, -1)) v = (uint8_t)lua_tointeger(L, -1);
      lua_pop(L, 1);
    } else {
      const char *e = lua_tostring(L, -1);
      luatell(e ? e : "lua read callback failed");
      lua_pop(L, 1);
    }
  }
  luaincallback = 0;
  return v;
}

static void luarunwritecb(uint16_t a, uint8_t v) {
  if (!luacbany || luaincallback || !theneslua) return;
  luaincallback = 1;
  for (int i = nluacbs - 1; i >= 0; i--) {
    if (luacbs[i].type != 1) continue;
    if (a < luacbs[i].from || a > luacbs[i].to) continue;
    lua_State *L = theneslua;
    lua_rawgeti(L, LUA_REGISTRYINDEX, luacbs[i].ref);
    lua_pushinteger(L, a);
    lua_pushinteger(L, v);
    if (lua_pcall(L, 2, 0, 0) != LUA_OK) {
      const char *e = lua_tostring(L, -1);
      luatell(e ? e : "lua write callback failed");
      lua_pop(L, 1);
    }
  }
  luaincallback = 0;
}

static uint8_t readthememory(uint16_t a) {
  uint8_t v = readthememoryinner(a);
  if (luacbany) v = luarunreadcb(a, v);
  return v;
}

static void writethememory(uint16_t a, uint8_t val) {
  writethememoryinner(a, val);
  if (luacbany) luarunwritecb(a, val);
}

static int luaisgoing = 0, luaisdone = 0;
static uint8_t luapadbits = 0;
static char luamsg[160];

static void luatell(const char *s) {
  FILE *f = fopen("badNESs-lua.log", "ab");
  if (f) { fprintf(f, "%s\n", s); fclose(f); }
  snprintf(luamsg, sizeof(luamsg), "%s", s);
}

static int luasay(lua_State *L) {
  int n = lua_gettop(L);
  char line[512];
  line[0] = 0;
  for (int i = 1; i <= n; i++) {
    const char *s = luaL_tolstring(L, i, NULL);
    if (!s) s = "?";
    if (i > 1) strncat(line, "\t", sizeof(line) - strlen(line) - 1);
    strncat(line, s, sizeof(line) - strlen(line) - 1);
    lua_pop(L, 1);
  }
  luatell(line);
  return 0;
}

static int luaframeadvance(lua_State *L) {
  (void)L;
  return lua_yield(L, 0);
}

static struct { const char *key; uint8_t bit; } luapadnames[] = {
  {"right", 0x01}, {"left", 0x02}, {"down", 0x04}, {"up", 0x08},
  {"start", 0x10}, {"select", 0x20}, {"b", 0x40}, {"a", 0x80},
  {"Right", 0x01}, {"Left", 0x02}, {"Down", 0x04}, {"Up", 0x08},
  {"Start", 0x10}, {"Select", 0x20}, {"B", 0x40}, {"A", 0x80},
  {"R", 0x01}, {"L", 0x02}, {"D", 0x04}, {"U", 0x08}, {"S", 0x10}, {"s", 0x20},
  {NULL, 0}
};

static int luapadset(lua_State *L) {
  int which = 1;
  if (lua_gettop(L) >= 2 && lua_isnumber(L, 2)) which = (int)lua_tointeger(L, 2);
  if (which != 1) return 0;
  uint8_t m = 0;
  if (lua_istable(L, 1)) {
    for (int i = 0; luapadnames[i].key; i++) {
      lua_getfield(L, 1, luapadnames[i].key);
      int on = lua_toboolean(L, -1);
      lua_pop(L, 1);
      if (on) m |= luapadnames[i].bit;
    }
  }
  luapadbits = m;
  return 0;
}

static int luapadget(lua_State *L) {
  lua_newtable(L);
  for (int i = 0; luapadnames[i].key; i++) {
    if (strlen(luapadnames[i].key) > 2) continue;
    lua_pushboolean(L, (luapadbits & luapadnames[i].bit) ? 1 : 0);
    lua_setfield(L, -2, luapadnames[i].key);
  }
  return 1;
}

static int luareadbyte(lua_State *L) {
  uint16_t a = (uint16_t)luaL_checkinteger(L, 1);
  lua_pushinteger(L, readthememory(a));
  return 1;
}

static int luawritebyte(lua_State *L) {
  uint16_t a = (uint16_t)luaL_checkinteger(L, 1);
  writethememory(a, (uint8_t)luaL_checkinteger(L, 2));
  return 0;
}

static int luareadword(lua_State *L) {
  uint16_t a = (uint16_t)luaL_checkinteger(L, 1);
  lua_pushinteger(L, (lua_Integer)readthememory(a) | ((lua_Integer)readthememory((uint16_t)(a + 1)) << 8));
  return 1;
}

static int luawriteword(lua_State *L) {
  uint16_t a = (uint16_t)luaL_checkinteger(L, 1);
  int v = (int)luaL_checkinteger(L, 2);
  writethememory(a, (uint8_t)(v & 0xFF));
  writethememory((uint16_t)(a + 1), (uint8_t)((v >> 8) & 0xFF));
  return 0;
}

static int luaframecount(lua_State *L) {
  lua_pushinteger(L, (lua_Integer)howmanyframes);
  return 1;
}

static int luamessage(lua_State *L) {
  const char *s = luaL_checkstring(L, 1);
  luatell(s);
  return 0;
}

static int luapaused(lua_State *L) {
  lua_pushboolean(L, 0);
  return 1;
}

static void luahook(lua_State *L, lua_Debug *ar) {
  (void)ar;
  luaL_error(L, "lua script spun for too long without emu.frameadvance()");
}

static int luaaddmemcb(lua_State *L) {
  if (!lua_isfunction(L, 1)) return 0;
  int type = (int)luaL_checkinteger(L, 2);
  int from = (int)luaL_checkinteger(L, 3) & 0xFFFF;
  int to = (lua_gettop(L) >= 4 && lua_isnumber(L, 4)) ? ((int)lua_tointeger(L, 4) & 0xFFFF) : from;
  if (type < 0 || type > 1) return 0;
  if (nluacbs >= LUACBMAX) { luatell("too many memory callbacks"); return 0; }
  lua_pushvalue(L, 1);
  int ref = luaL_ref(L, LUA_REGISTRYINDEX);
  luacbs[nluacbs].type = type;
  luacbs[nluacbs].from = from;
  luacbs[nluacbs].to = to;
  luacbs[nluacbs].ref = ref;
  nluacbs++;
  luacbany = 1;
  return 0;
}

static int luaremovememcb(lua_State *L) {
  int type = (int)luaL_checkinteger(L, 2);
  int addr = (int)luaL_checkinteger(L, 3) & 0xFFFF;
  for (int i = 0; i < nluacbs; i++) {
    if (luacbs[i].type == type && luacbs[i].from == addr) {
      luaL_unref(theneslua, LUA_REGISTRYINDEX, luacbs[i].ref);
      luacbs[i] = luacbs[nluacbs - 1];
      nluacbs--;
      i--;
    }
  }
  luacbany = nluacbs > 0;
  return 0;
}

static int luaaddevent(lua_State *L) {
  if (!lua_isfunction(L, 1)) { lua_pushinteger(L, -1); return 1; }
  int type = (int)luaL_checkinteger(L, 2);
  if (nlunaevs >= LUAEVMAX) { luatell("too many event callbacks"); lua_pushinteger(L, -1); return 1; }
  lua_pushvalue(L, 1);
  int ref = luaL_ref(L, LUA_REGISTRYINDEX);
  luaevs[nlunaevs].type = type;
  luaevs[nlunaevs].ref = ref;
  nlunaevs++;
  lua_pushinteger(L, ref);
  return 1;
}

static int luaremoveevent(lua_State *L) {
  int id = (int)luaL_checkinteger(L, 1);
  for (int i = 0; i < nlunaevs; i++) {
    if (luaevs[i].ref == id) {
      luaL_unref(theneslua, LUA_REGISTRYINDEX, luaevs[i].ref);
      luaevs[i] = luaevs[nlunaevs - 1];
      nlunaevs--;
      break;
    }
  }
  return 0;
}

static int luareset(lua_State *L) {
  (void)L;
  softreset();
  return 0;
}

static void luatablestart(lua_State *L, const char *name) {
  lua_newtable(L);
  lua_setglobal(L, name);
  lua_getglobal(L, name);
}

static void luatablefn(lua_State *L, const char *fn, lua_CFunction f) {
  lua_pushcfunction(L, f);
  lua_setfield(L, -2, fn);
}

static void luatableend(lua_State *L) {
  lua_pop(L, 1);
}

static int lualoadscript(const char *path) {
  if (theneslua) { lua_close(theneslua); theneslua = NULL; theluathread = NULL; }
  luaclearcallbacks();
  luaisgoing = 0; luaisdone = 0; luapadbits = 0;
  howmanylinesinscript = 0;
  theneslua = luaL_newstate();
  if (!theneslua) return 0;
  luaL_openlibs(theneslua);
  lua_register(theneslua, "print", luasay);

  luatablestart(theneslua, "emu");
  luatablefn(theneslua, "frameadvance", luaframeadvance);
  luatablefn(theneslua, "framecount", luaframecount);
  luatablefn(theneslua, "message", luamessage);
  luatablefn(theneslua, "paused", luapaused);
  luatablefn(theneslua, "addMemoryCallback", luaaddmemcb);
  luatablefn(theneslua, "removeMemoryCallback", luaremovememcb);
  luatablefn(theneslua, "addEventCallback", luaaddevent);
  luatablefn(theneslua, "removeEventCallback", luaremoveevent);
  luatablefn(theneslua, "reset", luareset);
  lua_pushstring(theneslua, "callbackType");
  lua_newtable(theneslua);
  lua_pushinteger(theneslua, 0); lua_setfield(theneslua, -2, "read");
  lua_pushinteger(theneslua, 1); lua_setfield(theneslua, -2, "write");
  lua_pushinteger(theneslua, 2); lua_setfield(theneslua, -2, "exec");
  lua_rawset(theneslua, -3);
  lua_pushstring(theneslua, "eventType");
  lua_newtable(theneslua);
  lua_pushinteger(theneslua, LUAEV_RESET); lua_setfield(theneslua, -2, "reset");
  lua_pushinteger(theneslua, LUAEV_STARTFRAME); lua_setfield(theneslua, -2, "startFrame");
  lua_pushinteger(theneslua, LUAEV_ENDFRAME); lua_setfield(theneslua, -2, "endFrame");
  lua_pushinteger(theneslua, LUAEV_NMI); lua_setfield(theneslua, -2, "nmi");
  lua_rawset(theneslua, -3);
  luatableend(theneslua);

  luatablestart(theneslua, "joypad");
  luatablefn(theneslua, "set", luapadset);
  luatablefn(theneslua, "get", luapadget);
  luatableend(theneslua);

  luatablestart(theneslua, "memory");
  luatablefn(theneslua, "readbyte", luareadbyte);
  luatablefn(theneslua, "writebyte", luawritebyte);
  luatablefn(theneslua, "readword", luareadword);
  luatablefn(theneslua, "writeword", luawriteword);
  luatableend(theneslua);

  theluathread = lua_newthread(theneslua);
  if (luaL_loadfile(theluathread, path) != LUA_OK) {
    const char *e = lua_tostring(theluathread, -1);
    luatell(e ? e : "cannot load lua file");
    return 0;
  }
  lua_sethook(theluathread, luahook, LUA_MASKCOUNT, 5000000);
  strncpy(thescriptpath, path, MAXPATHTHING - 1);
  thescriptpath[MAXPATHTHING - 1] = 0;
  luaisgoing = 1;
  luaisdone = 0;
  return 1;
}

static void luastep(void) {
  if (!luaisgoing || luaisdone || !theluathread) return;
  luapadbits = 0;
  int nres = 0;
  int r = lua_resume(theluathread, theneslua, 0, &nres);
  if (r == LUA_YIELD) return;
  luaisgoing = 0;
  luaisdone = 1;
  luapadbits = 0;
  if (r != LUA_OK) {
    const char *e = lua_tostring(theluathread, -1);
    luatell(e ? e : "lua script failed");
  }
}

static int isaluafile(const char *path) {
  size_t n = strlen(path);
  if (n > 4 && path[n - 4] == '.') {
    const char *e = path + n - 3;
    if ((e[0] == 'l' || e[0] == 'L') && (e[1] == 'u' || e[1] == 'U') && (e[2] == 'a' || e[2] == 'A')) return 1;
  }
  return 0;
}

static uint8_t *themoviepads = NULL;
static uint8_t *themoviecommands = NULL;
static int howlongthefilmis = 0, wherethefilmisat = 0;
static char theromthefilmwants[MAXPATHTHING];

static uint8_t movieframeletters(const char *f) {
  uint8_t m = 0;
  for (int i = 0; i < 8 && f[i]; i++)
    if (f[i] != '.' && f[i] != ' ') m |= (uint8_t)(1u << (7 - i));
  return m;
}

static int loadthemovie(const char *path) {
  bye(themoviepads); themoviepads = NULL;
  bye(themoviecommands); themoviecommands = NULL;
  howlongthefilmis = wherethefilmisat = 0;
  theromthefilmwants[0] = 0;

  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  static char buf[1 << 20];
  size_t n = fread(buf, 1, sizeof(buf) - 1, f);
  fclose(f);
  buf[n] = 0;

  int cap = 0, inLog = 0, limit = -1, binary = 0;
  char *line = buf;
  while (line && *line) {
    char *eol = strchr(line, '\n');
    if (eol) *eol = 0;
    size_t len = strlen(line);
    if (len && line[len - 1] == '\r') line[len - 1] = 0;

    if (!inLog && line[0] == '|') inLog = 1;

    if (!inLog) {
      if (!strncmp(line, "romFilename ", 12)) {
        const char *v = line + 12;
        const char *sl = strrchr(v, '\\'); if (!sl) sl = strrchr(v, '/');
        snprintf(theromthefilmwants, sizeof(theromthefilmwants), "%s", sl ? sl + 1 : v);
      } else if (!strncmp(line, "length ", 7)) {
        limit = atoi(line + 7);
      } else if (!strncmp(line, "binary ", 7)) {
        binary = atoi(line + 7);
      }
    } else if (line[0] == '|') {
      const char *f1 = strchr(line + 1, '|');
      int cmd = atoi(line + 1);
      uint8_t pad0 = 0;
      if (f1) {
        const char *f2 = strchr(f1 + 1, '|');
        int flen = f2 ? (int)(f2 - f1 - 1) : (int)strlen(f1 + 1);
        char port[16]; if (flen > 15) flen = 15;
        memcpy(port, f1 + 1, flen); port[flen] = 0;
        pad0 = movieframeletters(port);
      }
      if (limit >= 0 && howlongthefilmis >= limit) { line = eol ? eol + 1 : NULL; continue; }
      if (howlongthefilmis >= cap) {
        cap = cap ? cap * 2 : 4096;
        themoviepads = realloc(themoviepads, (size_t)cap);
        themoviecommands = realloc(themoviecommands, (size_t)cap);
      }
      themoviepads[howlongthefilmis] = pad0;
      themoviecommands[howlongthefilmis] = (uint8_t)cmd;
      howlongthefilmis++;
    }
    if (!eol) break;
    line = eol + 1;
  }

  if (binary) { howlongthefilmis = 0; return 0; }
  snprintf(thescriptpath, MAXPATHTHING, "%s", path);
  return howlongthefilmis;
}

static int isthemoviestillgoing(void) { return howlongthefilmis > 0 && wherethefilmisat < howlongthefilmis; }

static int openwhatever(const char *path, char *romOut) {
  if (isitamoviefile(path)) {
    if (!loadthemovie(path) || !theromthefilmwants[0]) return 0;
    char thefolder[2 * MAXPATHTHING], theactualfile[3 * MAXPATHTHING];
    snprintf(thefolder, sizeof(thefolder), "%s", path);
    char *sl = strrchr(thefolder, '\\'); if (!sl) sl = strrchr(thefolder, '/');
    if (sl) sl[1] = 0; else thefolder[0] = 0;
    snprintf(theactualfile, sizeof(theactualfile), "%s%s", thefolder, theromthefilmwants);
    if (!loadthecart(theactualfile)) return 0;
    wherethefilmisat = 0;
    strncpy(romOut, theactualfile, MAXPATHTHING - 1);
    return 1;
  }
  if (!loadthecart(path)) return 0;
  strncpy(romOut, path, MAXPATHTHING - 1);
  {
    char cand[MAXPATHTHING];
    snprintf(cand, sizeof(cand), "%s", path);
    char *dot = strrchr(cand, '.');
    if (dot && !strchr(dot, '\\') && !strchr(dot, '/')) strcpy(dot, ".fm2");
    else strncat(cand, ".fm2", sizeof(cand) - strlen(cand) - 1);
    if (loadthemovie(cand)) wherethefilmisat = 0;
  }
  return 1;
}

static uint8_t whatdoesthemoviewant(void) {
  uint8_t m = 0;
  if (howlongthefilmis > 0) {
    if (wherethefilmisat < howlongthefilmis) {
      if (themoviecommands[wherethefilmisat] & 3) startover();
      m = themoviepads[wherethefilmisat];
    }
    wherethefilmisat++;
  }
  return m;
}

static uint8_t padfromthepast(uint8_t raw) {
  uint8_t out = thepadhistory[wherethepadhistorysat];
  thepadhistory[wherethepadhistorysat] = raw;
  wherethepadhistorysat = (wherethepadhistorysat + 1) % INPUTLAGTHING;
  return out;
}

#ifdef _WIN32
#define ABUF 512
static HWAVEOUT g_wo = NULL;
static WAVEHDR g_wh[6];
static uint8_t g_abuf[6][ABUF];
static int g_anext = 0, g_queued[6];
static volatile LONG g_arun = 0;
static HANDLE g_athread = NULL;

static DWORD WINAPI audio_proc(LPVOID arg) {
  (void)arg;
  while (g_arun) {
    int wrote = 0;
    for (int i = 0; i < 6 && !wrote; i++) {
      int k = (g_anext + i) % 6;
      if (!g_queued[k] || (g_wh[k].dwFlags & WHDR_DONE)) {
        if (g_queued[k]) { waveOutUnprepareHeader(g_wo, &g_wh[k], sizeof(WAVEHDR)); g_queued[k] = 0; }
        apu_fill(g_abuf[k], ABUF);
        ZeroMemory(&g_wh[k], sizeof(WAVEHDR));
        g_wh[k].lpData = (LPSTR)g_abuf[k];
        g_wh[k].dwBufferLength = ABUF;
        waveOutPrepareHeader(g_wo, &g_wh[k], sizeof(WAVEHDR));
        if (waveOutWrite(g_wo, &g_wh[k], sizeof(WAVEHDR)) == MMSYSERR_NOERROR) {
          g_queued[k] = 1; g_anext = (k + 1) % 6; wrote = 1;
        }
      }
    }
    Sleep(4);
  }
  return 0;
}

static void starttheaudio(void) {
  if (soundsituation != SND_REAL || g_wo) return;
  WAVEFORMATEX wf;
  ZeroMemory(&wf, sizeof(wf));
  wf.wFormatTag = WAVE_FORMAT_PCM; wf.nChannels = 1;
  wf.nSamplesPerSec = AUDIO_RATE; wf.wBitsPerSample = 8;
  wf.nBlockAlign = 1; wf.nAvgBytesPerSec = AUDIO_RATE;
  if (waveOutOpen(&g_wo, WAVE_MAPPER, &wf, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
    g_wo = NULL;
    soundsituation = SND_OFF;
    noaudiothing = 1;
    fixsoundmenuthing();
    fixthewindowtitle();
    return;
  }
  g_arun = 1; g_anext = 0;
  ZeroMemory(g_queued, sizeof(g_queued));
  g_athread = CreateThread(NULL, 0, audio_proc, NULL, 0, NULL);
}

static void stoptheaudio(void) {
  g_arun = 0;
  if (g_athread) { WaitForSingleObject(g_athread, 500); CloseHandle(g_athread); g_athread = NULL; }
  if (g_wo) {
    waveOutReset(g_wo);
    for (int i = 0; i < 4; i++) if (g_queued[i]) { waveOutUnprepareHeader(g_wo, &g_wh[i], sizeof(WAVEHDR)); g_queued[i] = 0; }
    waveOutClose(g_wo); g_wo = NULL;
  }
}

static HWND g_hwnd;
static HMENU g_menu;

static void showthecontrols(void) {
  MessageBoxA(g_hwnd,
    "arrows = d-pad\n"
    "X = A\n"
    "Z = B\n"
    "Enter = Start\n"
    "Shift = Select\n"
    "\n"
    "M = cycle sound output\n"
    "V = pause\n"
    "F1 = this list\n",
    "badNESs - controls", MB_OK | MB_ICONINFORMATION);
}

static char therompath[MAX_PATH] = "";

static uint8_t g_tapped;
static uint8_t key_bit(WPARAM vk) {
  switch (vk) {
    case VK_UP:     return 0x08;
    case VK_DOWN:   return 0x04;
    case VK_LEFT:   return 0x02;
    case VK_RIGHT:  return 0x01;
    case 'X':       return 0x80;
    case 'Z':       return 0x40;
    case VK_RETURN: return 0x10;
    case VK_SHIFT:  return 0x20;
  }
  return 0;
}

static uint8_t getthekeysnow(void) {
  uint8_t b = 0;
  if (GetAsyncKeyState(VK_UP) & 0x8000) b |= 0x08;
  if (GetAsyncKeyState(VK_DOWN) & 0x8000) b |= 0x04;
  if (GetAsyncKeyState(VK_LEFT) & 0x8000) b |= 0x02;
  if (GetAsyncKeyState(VK_RIGHT) & 0x8000) b |= 0x01;
  if (GetAsyncKeyState('X') & 0x8000) b |= 0x80;
  if (GetAsyncKeyState('Z') & 0x8000) b |= 0x40;
  if (GetAsyncKeyState(VK_RETURN) & 0x8000) b |= 0x10;
  if (GetAsyncKeyState(VK_SHIFT) & 0x8000) b |= 0x20;
  b |= g_tapped;
  g_tapped = 0;
  return b;
}

static int thefps = 0;
static void fixsoundmenuthing(void) {
  if (!g_menu) return;
  CheckMenuRadioItem(g_menu, 1011, 1013,
      soundsituation == SND_OFF ? 1011 : soundsituation == SND_REAL ? 1012 : 1013, MF_BYCOMMAND);
}
static void cycle_sound(void) {
  int old = soundsituation;
  soundsituation = (soundsituation == SND_REAL) ? SND_BEEP : (soundsituation == SND_BEEP) ? SND_OFF : SND_REAL;
  if (g_menu) CheckMenuRadioItem(g_menu, 1011, 1013,
      soundsituation == SND_OFF ? 1011 : soundsituation == SND_REAL ? 1012 : 1013, MF_BYCOMMAND);
  if (old == SND_REAL && soundsituation != SND_REAL) stoptheaudio();
  if (soundsituation == SND_REAL) starttheaudio();
}

static void fixthewindowtitle(void) {
  char buf[192], pad[12];
  const char *order = "ABseUDLR";
  for (int k = 0; k < 8; k++)
    pad[k] = (thepadthing & (1u << (7 - k))) ? order[k] : '-';
  pad[8] = 0;
  const char *name = therompath[0] ? therompath : "(no cartridge)";
  const char *slash = strrchr(name, '\\');
  if (slash) name = slash + 1;
  char scr[64];
  scr[0] = 0;
  if (howlongthefilmis) snprintf(scr, sizeof(scr), "  fm2:%d/%d", wherethefilmisat > howlongthefilmis ? howlongthefilmis : wherethefilmisat, howlongthefilmis);
  else if (theneslua) snprintf(scr, sizeof(scr), "  lua:%ld", howmanyframes);
  else if (howmanylinesinscript) snprintf(scr, sizeof(scr), "  script:%d", howmanylinesinscript);
  const char *snd = (soundsituation == SND_OFF) ? (noaudiothing ? " - no audio device" : " - silent")
                  : (soundsituation == SND_BEEP) ? " - beeps" : "";
  if (isitpaused)
    snprintf(buf, sizeof(buf), "badNESs - %s [paused]  pad %s%s%s", name, pad, scr, snd);
  else
    snprintf(buf, sizeof(buf), "badNESs - %s - %d fps  pad %s%s%s", name, thefps, pad, scr, snd);
  SetWindowTextA(g_hwnd, buf);
}

static void openmytextfile(void) {
  OPENFILENAMEA ofn;
  char file[MAX_PATH] = "";
  ZeroMemory(&ofn, sizeof(ofn));
  ofn.lStructSize = sizeof(ofn);
  ofn.hwndOwner = g_hwnd;
  ofn.lpstrFilter = "Input scripts and movies (*.txt;*.fm2;*.lua)\0*.txt;*.fm2;*.lua\0All files\0*.*\0";
  ofn.lpstrFile = file;
  ofn.nMaxFile = MAX_PATH;
  ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
  if (GetOpenFileNameA(&ofn)) {
    int n = loadthescript(file);
    fixthewindowtitle();
    if (!n) MessageBoxA(g_hwnd, "No instructions in that file.", "badNESs", MB_ICONWARNING);
  }
}

static void openmyromfile(void) {
  OPENFILENAMEA ofn;
  char file[MAX_PATH] = "";
  ZeroMemory(&ofn, sizeof(ofn));
  ofn.lStructSize = sizeof(ofn);
  ofn.hwndOwner = g_hwnd;
  ofn.lpstrFilter = "NES ROMs and movies (*.nes;*.fm2)\0*.nes;*.fm2\0All files\0*.*\0";
  ofn.lpstrFile = file;
  ofn.nMaxFile = MAX_PATH;
  ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
  if (GetOpenFileNameA(&ofn)) {
    char romOut[MAX_PATH] = "";
    if (openwhatever(file, romOut)) {
      startover();
      strncpy(therompath, romOut, MAX_PATH - 1);
      fixthewindowtitle();
    } else {
      MessageBoxA(g_hwnd, "That is not a ROM this thing can read.", "badNESs", MB_ICONERROR);
    }
  }
}

static void present(HDC hdc) {
  BITMAPINFO bi;
  ZeroMemory(&bi, sizeof(bi));
  bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  bi.bmiHeader.biWidth = 256;
  bi.bmiHeader.biHeight = -240;
  bi.bmiHeader.biPlanes = 1;
  bi.bmiHeader.biBitCount = 32;
  bi.bmiHeader.biCompression = BI_RGB;
  RECT rc;
  GetClientRect(g_hwnd, &rc);
  SetStretchBltMode(hdc, COLORONCOLOR);
  StretchDIBits(hdc, 0, 0, rc.right, rc.bottom, 0, 0, 256, 240,
                thePIXELS, &bi, DIB_RGB_COLORS, SRCCOPY);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_CREATE:
      g_menu = CreateMenu();
      HMENU mFile = CreatePopupMenu();
      AppendMenuA(mFile, MF_STRING, 1001, "&Open ROM...\tCtrl+O");
      AppendMenuA(mFile, MF_STRING, 1002, "&Reset");
      AppendMenuA(mFile, MF_SEPARATOR, 0, NULL);
      AppendMenuA(mFile, MF_STRING, 1004, "Load input &script...");
      AppendMenuA(mFile, MF_SEPARATOR, 0, NULL);
      AppendMenuA(mFile, MF_STRING, 1003, "E&xit");
      AppendMenuA(g_menu, MF_POPUP, (UINT_PTR)mFile, "&File");
      HMENU mEmu = CreatePopupMenu();
      AppendMenuA(mEmu, MF_STRING, 1010, "&Pause\tSpace");
      AppendMenuA(mEmu, MF_SEPARATOR, 0, NULL);
      AppendMenuA(mEmu, MF_STRING, 1011, "Sound &off");
      AppendMenuA(mEmu, MF_STRING, 1012, "&Audio output (awful)");
      AppendMenuA(mEmu, MF_STRING, 1013, "&PC speaker beeps (blocks)");
      AppendMenuA(mEmu, MF_SEPARATOR, 0, NULL);
      AppendMenuA(mEmu, MF_STRING, 1015, "Video &NTSC (262 lines)");
      AppendMenuA(mEmu, MF_STRING, 1016, "Video &PAL (312 lines)");
      AppendMenuA(g_menu, MF_POPUP, (UINT_PTR)mEmu, "&Emulation");
      CheckMenuRadioItem(g_menu, 1011, 1013, 1012, MF_BYCOMMAND);
      CheckMenuRadioItem(g_menu, 1015, 1016, ispal ? 1016 : 1015, MF_BYCOMMAND);
      HMENU mHelp = CreatePopupMenu();
      AppendMenuA(mHelp, MF_STRING, 1020, "&Controls\tF1");
      AppendMenuA(g_menu, MF_POPUP, (UINT_PTR)mHelp, "&Help");
      SetMenu(hwnd, g_menu);
      DragAcceptFiles(hwnd, TRUE);
      fixthewindowtitle();
      return 0;

    case WM_COMMAND:
      switch (LOWORD(wp)) {
        case 1001: openmyromfile(); return 0;
        case 1002: startover(); return 0;
        case 1004: openmytextfile(); return 0;
        case 1003: DestroyWindow(hwnd); return 0;
        case 1010:
          isitpaused = !isitpaused;
          CheckMenuItem(g_menu, 1010, MF_BYCOMMAND | (isitpaused ? MF_CHECKED : MF_UNCHECKED));
          fixthewindowtitle();
          return 0;
        case 1011: case 1012: case 1013: {
          int old = soundsituation;
          if (LOWORD(wp) == 1015 || LOWORD(wp) == 1016) {
            ispal = (LOWORD(wp) == 1016);
            FRAMEDOTS = 341L * (ispal ? 312 : 262);
            CheckMenuRadioItem(g_menu, 1015, 1016, ispal ? 1016 : 1015, MF_BYCOMMAND);
            if (PRG) startover();
            fixthewindowtitle();
            break;
          }
          soundsituation = (LOWORD(wp) == 1011) ? SND_OFF : (LOWORD(wp) == 1012) ? SND_REAL : SND_BEEP;
          CheckMenuRadioItem(g_menu, 1011, 1013, LOWORD(wp), MF_BYCOMMAND);
          if (old == SND_REAL && soundsituation != SND_REAL) stoptheaudio();
          if (soundsituation == SND_REAL) starttheaudio();
          return 0;
        }
        case 1020:
          showthecontrols();
          return 0;
      }
      return 0;

    case WM_DROPFILES: {
      char f[MAX_PATH];
      HDROP hd = (HDROP)wp;
      if (DragQueryFileA(hd, 0, f, MAX_PATH)) {
        if (loadthecart(f)) { startover(); strncpy(therompath, f, MAX_PATH - 1); fixthewindowtitle(); }
      }
      DragFinish(hd);
      return 0;
    }

    case WM_ERASEBKGND: return 1;
    case WM_GETMINMAXINFO: {
      MINMAXINFO *mm = (MINMAXINFO *)lp;
      mm->ptMinTrackSize.x = 256 * SCALE + 16;
      mm->ptMinTrackSize.y = 240 * SCALE + 60;
      return 0;
    }
    case WM_PAINT: {
      PAINTSTRUCT ps;
      HDC hdc = BeginPaint(hwnd, &ps);
      present(hdc);
      EndPaint(hwnd, &ps);
      return 0;
    }
    case WM_KEYDOWN:
      if (wp == VK_F1) { showthecontrols(); return 0; }
      g_tapped |= key_bit(wp);
      if (wp == VK_SPACE) { SendMessage(hwnd, WM_COMMAND, 1010, 0); return 0; }
      if (wp == VK_ESCAPE) { DestroyWindow(hwnd); return 0; }
      return 0;
    case WM_CLOSE: DestroyWindow(hwnd); return 0;
    case WM_DESTROY: stoptheaudio(); PostQuitMessage(0); return 0;
  }
  return DefWindowProcA(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR cmdline, int show) {
  (void)hPrev;
  maketheuglycolours();

  WNDCLASSA wc;
  ZeroMemory(&wc, sizeof(wc));
  wc.lpfnWndProc = WndProc;
  wc.hInstance = hInst;
  wc.hCursor = LoadCursor(NULL, IDC_ARROW);
  wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
  wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
  wc.lpszClassName = "badNESsWindow";
  RegisterClassA(&wc);

  RECT r = {0, 0, 256 * SCALE, 240 * SCALE};
  AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, TRUE);
  g_hwnd = CreateWindowA("badNESsWindow", "badNESs", WS_OVERLAPPEDWINDOW,
                         CW_USEDEFAULT, CW_USEDEFAULT,
                         r.right - r.left, r.bottom - r.top,
                         NULL, NULL, hInst, NULL);
  if (!g_hwnd) return 1;
  ShowWindow(g_hwnd, show);
  UpdateWindow(g_hwnd);
  SetTimer(g_hwnd, 1, 1, NULL);
  starttheaudio();

  char romArg[MAX_PATH] = "", scrArg[MAX_PATH] = "", romOut[MAX_PATH] = "";
  if (cmdline && *cmdline) {
    const char *q = cmdline;
    while (*q == ' ') q++;
    const char *end = q + strlen(q);
    if (*q == '"') {
      q++;
      const char *cl = strchr(q, '"');
      if (cl) { size_t rl = (size_t)(cl - q); if (rl >= MAX_PATH) rl = MAX_PATH - 1; memcpy(romArg, q, rl); romArg[rl] = 0; end = cl + 1; }
    } else {
      const char *best = NULL;
      for (const char *p = q; p + 3 < end; p++) {
        if (p[0] == '.' && (p[1] == 'n' || p[1] == 'N') && (p[2] == 'e' || p[2] == 'E') && (p[3] == 's' || p[3] == 'S')) best = p + 4;
      }
      if (!best) best = strchr(q, ' ');
      if (!best) best = end;
      size_t rl = (size_t)(best - q);
      if (rl >= MAX_PATH) rl = MAX_PATH - 1;
      memcpy(romArg, q, rl); romArg[rl] = 0;
      end = best;
    }
    while (*end == ' ') end++;
    if (*end) strncpy(scrArg, end, MAX_PATH - 1);
    size_t a = strlen(romArg), b = strlen(scrArg);
    while (a > 0 && (romArg[a - 1] == ' ' || romArg[a - 1] == '"')) romArg[--a] = 0;
    while (b > 0 && (scrArg[b - 1] == ' ' || scrArg[b - 1] == '"')) scrArg[--b] = 0;
  }
  if (romArg[0] && openwhatever(romArg, romOut)) {
    if (scrArg[0]) loadthescript(scrArg);
    startover();
    strncpy(therompath, romOut, MAX_PATH - 1);
    if (MAPPER != 0 && MAPPER != 1 && MAPPER != 2 && MAPPER != 3 && MAPPER != 4 && MAPPER != 116)
      MessageBoxA(g_hwnd, "This cart uses a mapper badNESs does not implement (0, 1, 2, 3, 4 and 116 only). It will not run correctly.", "badNESs", MB_OK | MB_ICONWARNING);
    fixthewindowtitle();
  } else {
    MessageBoxA(g_hwnd, "No ROM loaded.\n\nFile > Open ROM, or drop a .nes on the window.",
                "badNESs", MB_OK | MB_ICONINFORMATION);
  }

  for (;;) {
    MSG msg;
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
      if (msg.message == WM_QUIT) return 0;
      TranslateMessage(&msg);
      DispatchMessageA(&msg);
    }
    if (!isitpaused && PRG) {
      {
        static int pm = 0, pv = 0;
        int m = (GetAsyncKeyState('M') & 0x8000) != 0;
        int v = (GetAsyncKeyState('V') & 0x8000) != 0;
        if (m && !pm) cycle_sound();
        if (v && !pv) isitpaused = !isitpaused;
        pm = m; pv = v;
      }
      {
        uint8_t mp = whatdoesthemoviewant();
        luastep();
        uint8_t held = isthemoviestillgoing() ? 0 : padfromthepast(getthekeysnow());
        thepadthing = (uint8_t)(held | mp | luapadbits | (howmanylinesinscript ? whatdoesscriptwant((int)howmanyframes) : 0));
      }
      dooneframe();
      InvalidateRect(g_hwnd, NULL, FALSE);
      UpdateWindow(g_hwnd);

      {
        static ULONGLONG next = 0;
        ULONGLONG now = GetTickCount64();
        if (!next) next = now;
        next += ispal ? 20 : 16;
        if (next > now) {
          DWORD w = (DWORD)(next - now);
          if (w > 1) Sleep(w - 1);
          while (GetTickCount64() < next) { }
        } else if (now > next + 100) {
          next = now + (ispal ? 20 : 16);
        }
      }

      {
        static DWORD t0 = 0; static int n = 0;
        DWORD now = GetTickCount();
        if (!t0) t0 = now;
        n++;
        if (now - t0 >= 2000) {
          thefps = (int)((long)n * 1000 / (long)(now - t0));
          t0 = now; n = 0;
          if (noaudiothing && soundsituation == SND_OFF) {
            soundsituation = SND_REAL;
            noaudiothing = 0;
            starttheaudio();
          }
          fixthewindowtitle();
        }
      }
    } else {
      Sleep(10);
    }
  }
}

#else
int main(int argc, char **argv) {
  maketheuglycolours();
  if (argc < 2) { fprintf(stderr, "usage: %s rom.nes [frames] [out.rgb]\n", argv[0]); return 1; }
  char romOut[MAXPATHTHING] = "";
  if (!openwhatever(argv[1], romOut)) { fprintf(stderr, "cannot load %s\n", argv[1]); return 1; }
  int nf = (argc > 2) ? atoi(argv[2]) : 120;
  if (getenv("BADNES_KEYS")) parsescripttext(getenv("BADNES_KEYS"));
  if (argc > 5) loadthescript(argv[5]);
  FILE *wav = (argc > 4) ? fopen(argv[4], "wb") : NULL;
  unsigned wavBytes = 0;
  if (wav) { unsigned char h[44] = {0}; memcpy(h, "RIFF", 4); memcpy(h + 8, "WAVEfmt ", 8);
             h[16] = 16; h[20] = 1; h[22] = 1; h[24] = (uint8_t)(AUDIO_RATE & 255); h[25] = (uint8_t)(AUDIO_RATE >> 8);
             h[28] = (uint8_t)(AUDIO_RATE & 255); h[29] = (uint8_t)(AUDIO_RATE >> 8); h[34] = 8;
             memcpy(h + 36, "data", 4); fwrite(h, 1, 44, wav); }
  startover();
  for (int i = 0; i < nf; i++) {
    {
      uint8_t mp = whatdoesthemoviewant();
      luastep();
      uint8_t kb = (isthemoviestillgoing() || howmanylinesinscript) ? 0 : padfromthepast(0);
      thepadthing = (uint8_t)(mp | kb | luapadbits | (howmanylinesinscript ? whatdoesscriptwant(i) : 0));
    }
    dooneframe();
    if (wav) { uint8_t ab[512]; int ns = (AUDIO_RATE + (ispal ? 25 : 30)) / (ispal ? 50 : 60); apu_fill(ab, ns); fwrite(ab, 1, ns, wav); wavBytes += ns; }
  }
  if (wav) {
    fseek(wav, 0, SEEK_SET);
    unsigned char h[44] = {0};
    unsigned riff = 36 + wavBytes;
    memcpy(h, "RIFF", 4); h[4] = riff & 255; h[5] = (riff >> 8) & 255; h[6] = (riff >> 16) & 255; h[7] = (riff >> 24) & 255;
    memcpy(h + 8, "WAVEfmt ", 8); h[16] = 16; h[20] = 1; h[22] = 1;
    h[24] = (uint8_t)(AUDIO_RATE & 255); h[25] = (uint8_t)(AUDIO_RATE >> 8);
    h[28] = (uint8_t)(AUDIO_RATE & 255); h[29] = (uint8_t)(AUDIO_RATE >> 8); h[34] = 8;
    memcpy(h + 36, "data", 4);
    h[40] = wavBytes & 255; h[41] = (wavBytes >> 8) & 255; h[42] = (wavBytes >> 16) & 255; h[43] = (wavBytes >> 24) & 255;
    fwrite(h, 1, 44, wav); fclose(wav);
    fprintf(stderr, "wrote %s (%u samples)\n", argv[4], wavBytes);
  }
  printf("frames=%ld pc=%04X mapper=%d guard=%ld\n", howmanyframes, PC, MAPPER, g_guardTrips);
  if (argc > 3) {
    FILE *o = fopen(argv[3], "wb");
    for (int i = 0; i < 256 * 240; i++) {
      uint32_t c = thePIXELS[i];
      uint8_t px[3] = { (uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c };
      fwrite(px, 1, 3, o);
    }
    fclose(o);
  }
  return 0;
}
#endif
