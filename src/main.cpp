// AudioScope for M5Stack Cardputer Adv
// 麦克风 → FFT → 频谱 / 瀑布 / 波形 / 调音器 / 电平，5 个页面，音高彩虹配色
// Keys:  , /  页面   ; .  增益   M 演示信号   Enter 麦克风   F/空格 冻结   H 峰值   L 频率轴   C 配色   1-5 跳页
#include <M5Cardputer.h>
#include <math.h>
#include "fonts_inter.h"

// ---------------- 常量 ----------------
static constexpr int W = 240, H = 135;
static constexpr int SR = 16000;                 // 采样率
static constexpr int N = 1024;                   // FFT 点数
static constexpr int NB = N / 2;                 // 频点数
static constexpr int HOP = 256;                  // 每块录音样本数（16 ms）
static constexpr int NBUF = 8;
static constexpr float MIN_DB = -100.f, MAX_DB = -15.f;
static constexpr float FLO = 50.f, FHI = 8000.f;
static constexpr float SMOOTH = 0.6f;

static inline uint16_t C565(uint8_t r, uint8_t g, uint8_t b) { return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3); }
static const uint16_t C_BG = 0, C_DIM = C565(0x17, 0x30, 0x2d), C_GRID = C565(0x14, 0x2c, 0x29), C_CY = C565(0x3f, 0xd6, 0xc6),
                      C_AM = C565(0xff, 0xb0, 0x20), C_RED = C565(0xff, 0x30, 0x30), C_GRN = C565(0x20, 0xe0, 0xa0),
                      C_WH = C565(0xe8, 0xf0, 0xee), C_MUT = C565(0x7f, 0x91, 0x8e), C_BAR = C565(0x0a, 0x1a, 0x18),
                      C_TABTXT = C565(0x00, 0x1a, 0x16), C_OFF = C565(0x0d, 0x1a, 0x18);

// ---------------- 状态 ----------------
enum Page { P_SPEC, P_WF, P_SCOPE, P_TUNER, P_LEVEL };
static const char* PAGES[] = {"SPEC", "WFALL", "SCOPE", "TUNER", "LEVEL"};
struct State { int page = 0; int gainDb = 0; bool hold = true, logAx = true, frozen = false, pitch = true, demo = false; } st;

M5Canvas spr(&M5Cardputer.Display);
M5Canvas wfs(&spr);

static float win[N];                 // 滑动窗口（-1..1）
static float re_[N], im_[N], hann[N], twc[N / 2], tws[N / 2];
static uint16_t bitrev[N];
static float magS[NB];               // 平滑后的幅度
static float dB[NB], peaks[NB];
static float hist[W]; static int hi = 0;
static float rmsDb = -120, pkDb = -120, rmsHold = -90, domF = 0;
static bool clipFlag = false;

// ---------------- 字体 ----------------
static lgfx::PointerWrapper fw[4];
static lgfx::VLWfont vf[4];
static void loadFonts() {
  const uint8_t* d[4] = {INTER10, INTER15, INTER26, INTER36};
  for (int i = 0; i < 4; i++) { fw[i].set(d[i]); vf[i].loadFont(&fw[i]); }
}
// sz: 0=10px 1=15px 2=26px 3=36px   al: 'l' 'r' 'c'
static int txt(const char* s, int x, int y, uint16_t col, int sz = 0, char al = 'l') {
  spr.setFont(&vf[sz]);
  spr.setTextColor(col);
  spr.setTextDatum(al == 'r' ? textdatum_t::top_right : al == 'c' ? textdatum_t::top_center : textdatum_t::top_left);
  spr.drawString(s, x, y);
  return spr.textWidth(s);
}

// ---------------- 配色 ----------------
static constexpr int HUE_N = 128, LV_N = 8;
static uint16_t PCOL[HUE_N][LV_N];
static uint8_t PRGB[HUE_N][3];
static uint16_t HEAT[256];
static void hsl(float h, float s, float l, uint8_t out[3]) {
  auto f = [&](float n) { float k = fmodf(n + h / 30.f, 12.f); float a = s * fminf(l, 1 - l);
    return l - a * fmaxf(-1.f, fminf(fminf(k - 3.f, 9.f - k), 1.f)); };
  out[0] = roundf(f(0) * 255); out[1] = roundf(f(8) * 255); out[2] = roundf(f(4) * 255);
}
static void buildPalettes() {
  uint8_t c[3];
  for (int i = 0; i < HUE_N; i++) {
    float h = i / float(HUE_N - 1) * 285.f;
    hsl(h, 1, .55f, PRGB[i]);
    for (int j = 0; j < LV_N; j++) { hsl(h, 1, .28f + j / float(LV_N - 1) * .4f, c); PCOL[i][j] = C565(c[0], c[1], c[2]); }
  }
  const float sp[6] = {0, .28f, .52f, .74f, .9f, 1};
  const uint8_t sc[6][3] = {{5, 6, 10}, {30, 20, 100}, {170, 30, 110}, {250, 110, 30}, {255, 210, 60}, {255, 255, 230}};
  for (int i = 0; i < 256; i++) {
    float v = i / 255.f; int k = 0; while (k < 4 && v > sp[k + 1]) k++;
    float t = (v - sp[k]) / (sp[k + 1] - sp[k]); uint8_t o[3];
    for (int j = 0; j < 3; j++) o[j] = roundf(sc[k][j] + (sc[k + 1][j] - sc[k][j]) * t);
    HEAT[i] = C565(o[0], o[1], o[2]);
  }
}

// ---------------- 工具函数 ----------------
static inline float clampf(float v, float a = 0, float b = 1) { return v < a ? a : v > b ? b : v; }
static inline float normDb(float d) { return clampf((d - MIN_DB) / (MAX_DB - MIN_DB)); }
static inline float tF(float t) { return st.logAx ? FLO * powf(FHI / FLO, t) : FLO + t * (FHI - FLO); }
static inline float fT(float f) { return st.logAx ? logf(f / FLO) / logf(FHI / FLO) : (f - FLO) / (FHI - FLO); }
static inline float pT(float f) { return clampf(logf(fmaxf(f, FLO) / FLO) / logf(FHI / FLO)); }
static inline int hIdx(float f) { return (int)roundf(pT(f) * (HUE_N - 1)); }
static inline uint16_t pCol(float f, int lv = LV_N - 2) { return PCOL[hIdx(f)][lv]; }
static float dbAt(const float* a, float f) {
  float b = f / (SR / 2.f) * NB; int i = (int)b; float r = b - i;
  if (i < 0) return a[0]; if (i >= NB - 1) return a[NB - 1];
  return a[i] + (a[i + 1] - a[i]) * r;
}
static float band(const float* a, float f0, float f1) {
  float k = NB / (SR / 2.f); int i0 = (int)floorf(f0 * k), i1 = (int)ceilf(f1 * k);
  if (i1 <= i0 + 1) return dbAt(a, (f0 + f1) / 2);
  float m = -1e9; for (int i = i0; i < i1 && i < NB; i++) if (a[i] > m) m = a[i]; return m;
}
static void fmtF(char* b, size_t n, float f) { snprintf(b, n, f >= 1000 ? "%gk" : "%g", f >= 1000 ? f / 1000 : f); }
static void noteOf(float f, char* name, int* cents) {
  static const char* NN[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
  float m = 69 + 12 * log2f(f / 440.f); int r = (int)roundf(m);
  sprintf(name, "%s%d", NN[((r % 12) + 12) % 12], (int)floorf(r / 12.f) - 1);
  *cents = (int)roundf((m - r) * 100);
}

// ---------------- FFT ----------------
static void fftInit() {
  int bits = 0; while ((1 << bits) < N) bits++;
  for (int i = 0; i < N; i++) { int r = 0; for (int b = 0; b < bits; b++) if (i & (1 << b)) r |= 1 << (bits - 1 - b); bitrev[i] = r;
    hann[i] = 0.5f - 0.5f * cosf(2 * M_PI * i / (N - 1)); }
  for (int i = 0; i < N / 2; i++) { twc[i] = cosf(2 * M_PI * i / N); tws[i] = -sinf(2 * M_PI * i / N); }
}
static void fft() {
  for (int i = 0; i < N; i++) { re_[bitrev[i]] = win[i] * hann[i]; im_[bitrev[i]] = 0; }
  for (int len = 2; len <= N; len <<= 1) {
    int half = len >> 1, step = N / len;
    for (int i = 0; i < N; i += len)
      for (int j = 0; j < half; j++) {
        float wr = twc[j * step], wi = tws[j * step];
        int a = i + j, b = a + half;
        float xr = re_[b] * wr - im_[b] * wi, xi = re_[b] * wi + im_[b] * wr;
        re_[b] = re_[a] - xr; im_[b] = im_[a] - xi; re_[a] += xr; im_[a] += xi;
      }
  }
  const float norm = 2.f / (N * 0.5f);   // 汉宁窗相干增益 0.5 → 满幅正弦 = 0 dB
  for (int k = 0; k < NB; k++) {
    float m = sqrtf(re_[k] * re_[k] + im_[k] * im_[k]) * norm;
    magS[k] = SMOOTH * magS[k] + (1 - SMOOTH) * m;
    dB[k] = 20.f * log10f(magS[k] + 1e-9f);
  }
}

// ---------------- 音频输入 ----------------
static int16_t recBuf[NBUF][HOP];
static QueueHandle_t readyQ;
static volatile int nextIssue = 0;
static void onRelease(void*, void* data, size_t) {
  int idx = ((int16_t*)data - &recBuf[0][0]) / HOP;
  xQueueSend(readyQ, &idx, 0);
  int nx = nextIssue; nextIssue = (nx + 1) % NBUF;
  M5.Mic.record(recBuf[nx], HOP);
}
static void micPrime() {
  xQueueReset(readyQ);
  nextIssue = 2;
  M5.Mic.record(recBuf[0], HOP, SR);
  M5.Mic.record(recBuf[1], HOP, SR);
}
static void pushSamples(const int16_t* s, int n) {
  float g = powf(10.f, st.gainDb / 20.f) / 32768.f;
  memmove(win, win + n, (N - n) * sizeof(float));
  for (int i = 0; i < n; i++) { float v = s[i] * g; win[N - n + i] = v > 1 ? 1 : v < -1 ? -1 : v; }
}
// 演示信号：扫频锯齿波 + 3 kHz 正弦 + 白噪声（和网页版一致）
static double demoPh = 0, lfoPh = 0, sinPh = 0; static uint32_t demoT0 = 0; static uint64_t demoDone = 0;
static void genDemo() {
  uint64_t due = (uint64_t)(micros() - demoT0) * SR / 1000000ULL;
  static int16_t tmp[HOP];
  while (demoDone + HOP <= due) {
    for (int i = 0; i < HOP; i++) {
      lfoPh += 0.12 / SR; float f = 600 + 450 * sinf(2 * M_PI * lfoPh);
      demoPh += f / SR; if (demoPh >= 1) demoPh -= 1; sinPh += 3000.0 / SR; if (sinPh >= 1) sinPh -= 1;
      float v = 0.25f * (2 * (float)demoPh - 1) + 0.08f * sinf(2 * M_PI * sinPh) + 0.015f * (esp_random() / 2147483648.f - 1);
      tmp[i] = (int16_t)(v * 32767);
    }
    pushSamples(tmp, HOP); demoDone += HOP;
  }
}
static void drainMic() {
  int idx;
  while (xQueueReceive(readyQ, &idx, 0) == pdTRUE) if (!st.demo) pushSamples(recBuf[idx], HOP);
  if (!M5.Mic.isRecording()) micPrime();   // 链条断了就重新起
}

// ---------------- 分析 ----------------
static void analyse(float dt) {
  double ss = 0; float pk = 0; clipFlag = false;
  for (int i = 0; i < N; i++) { float v = win[i]; ss += v * v; float a = fabsf(v); if (a > pk) pk = a; if (a >= .99f) clipFlag = true; }
  rmsDb = 20 * log10f(sqrtf(ss / N) + 1e-9f); pkDb = 20 * log10f(pk + 1e-9f);
  float decay = 24.f * dt;   // 峰值保持每秒回落 24 dB
  for (int i = 0; i < NB; i++) { float v = fmaxf(dB[i], MIN_DB); peaks[i] = v > peaks[i] ? v : fmaxf(MIN_DB, peaks[i] - decay); }
  rmsHold = fmaxf(rmsDb, rmsHold - 15.f * dt);
  float k = (SR / 2.f) / NB; int bi = -1; float bv = -1e9;
  for (int i = (int)ceilf(40 / k); i < NB - 1; i++) if (dB[i] > bv) { bv = dB[i]; bi = i; }
  domF = 0;
  if (bi > 0 && bv > -75) {
    float a = dB[bi - 1], b = dB[bi], c = dB[bi + 1], dn = a - 2 * b + c;
    domF = (bi + clampf(dn != 0 ? .5f * (a - c) / dn : 0, -.5f, .5f)) * k;
  }
}

// ---------------- 瀑布 ----------------
static constexpr int WY = 13, WH = 112;
static void wfPush() {
  wfs.scroll(-1, 0);
  for (int y = 0; y < WH; y++) {
    float f = tF(1 - y / float(WH - 1)), v = normDb(dbAt(dB, f));
    uint16_t c;
    if (!st.pitch) c = HEAT[(int)roundf(v * 255)];
    else {
      const uint8_t* p = PRGB[hIdx(f)];
      float e = powf(clampf((v - .1f) / .7f), 1.1f), w = clampf((v - .72f) / .28f) * .7f;
      c = C565(p[0] * e * (1 - w) + 255 * w, p[1] * e * (1 - w) + 255 * w, p[2] * e * (1 - w) + 255 * w);
    }
    wfs.drawPixel(W - 1, y, c);
  }
}

// ---------------- 页面 ----------------
static void fAxis(int y) {
  static const float LG[] = {100, 300, 1000, 3000, 8000}, LN[] = {1000, 2000, 4000, 6000, 8000};
  const float* t = st.logAx ? LG : LN; char b[8];
  for (int i = 0; i < 5; i++) {
    int x = (int)roundf(fT(t[i]) * (W - 1)); fmtF(b, sizeof b, t[i]);
    spr.fillRect(x, y - 2, 1, 2, C_DIM);
    txt(b, x > W - 14 ? W - 1 : x < 8 ? 1 : x, y, C_MUT, 0, x > W - 14 ? 'r' : x < 8 ? 'l' : 'c');
  }
}
static void pSpec() {
  const int y0 = 122, h = 102, nb = 48, bw = 5;
  for (int d = -20; d > MIN_DB; d -= 20) { int y = (int)roundf(y0 - normDb(d) * h); for (int x = 0; x < W; x += 3) spr.drawPixel(x, y, C_GRID); }
  if (st.pitch) for (int x = 0; x < W; x++) spr.fillRect(x, y0 + 1, 1, 2, pCol(tF(x / float(W - 1)), 3));
  for (int i = 0; i < nb; i++) {
    float f0 = tF(i / float(nb)), f1 = tF((i + 1) / float(nb)), fc = sqrtf(f0 * f1);
    int n = (int)roundf(normDb(band(dB, f0, f1)) * h / 2), x = i * bw;
    for (int s = 0; s < n; s++) {
      float v = s * 2.f / h; uint16_t c;
      if (st.pitch) c = PCOL[hIdx(fc)][min(LV_N - 1, (int)roundf(v * 1.3f * (LV_N - 1)))];
      else c = v > .85f ? C_RED : v > .65f ? C_AM : C_GRN;
      spr.fillRect(x, y0 - s * 2 - 1, bw - 1, 1, c);
    }
    if (st.hold) { int p = (int)roundf(normDb(band(peaks, f0, f1)) * h); spr.fillRect(x, y0 - p - 1, bw - 1, 1, C_WH); }
  }
  if (domF > 0) { char nm[8], b[24]; int c; noteOf(domF, nm, &c); snprintf(b, sizeof b, "%dHz %s", (int)roundf(domF), nm);
    txt(b, W - 2, 14, st.pitch ? pCol(domF) : C_AM, 0, 'r'); }
  fAxis(126);
}
static void pWf() {
  wfs.pushSprite(&spr, 0, WY);
  const float LG[] = {100, 1000, 4000}, LN[] = {2000, 4000, 6000}; char b[8];
  for (int i = 0; i < 3; i++) { float f = st.logAx ? LG[i] : LN[i]; int y = WY + (int)roundf((1 - fT(f)) * (WH - 1));
    spr.fillRect(0, y, 3, 1, C_WH); fmtF(b, sizeof b, f); txt(b, 4, y - 5, C_WH); }
  txt("8k", 4, WY, C_WH); if (st.logAx) txt("50", 4, WY + WH - 11, C_WH);
  txt("<- TIME", W - 2, 125, C_MUT, 0, 'r');
}
static void pScope() {
  const int y0 = 13, h = 110, mid = y0 + h / 2;
  for (int x = 0; x < W; x += 2) spr.drawPixel(x, mid, C_DIM);
  for (int x = 0; x < W; x += 6) { spr.drawPixel(x, y0 + h / 4, C_GRID); spr.drawPixel(x, y0 + 3 * h / 4, C_GRID); }
  int t0 = 0; for (int i = 1; i < N / 2; i++) if (win[i - 1] < 0 && win[i] >= 0) { t0 = i; break; }
  int len = min(N - t0, SR / 50);   // 20 ms
  uint16_t wc = st.pitch && domF > 0 ? pCol(domF) : C_CY, cc = st.pitch ? C_WH : C_RED;
  int py = -1;
  for (int x = 0; x < W; x++) {
    float v = win[t0 + x * len / W]; int y = (int)roundf(mid - clampf(v, -1, 1) * (h / 2 - 2)); int a = py < 0 ? y : py;
    spr.fillRect(x, min(a, y), 1, abs(a - y) + 1, clipFlag ? cc : wc); py = y;
  }
  char b[24]; txt("20ms", 1, 125, C_MUT);
  if (pkDb < -99) snprintf(b, sizeof b, "PK --"); else snprintf(b, sizeof b, "PK %.1fdB", pkDb);
  txt(b, W - 2, 125, clipFlag ? (st.pitch ? C_WH : C_RED) : C_MUT, 0, 'r');
}
static void pTuner() {
  if (!(domF > 0)) { txt("NO PITCH", W / 2, 52, C_MUT, 1, 'c'); return; }
  char nm[8], b[24]; int c; noteOf(domF, nm, &c);
  bool ok = abs(c) <= 5; uint16_t col = ok ? C_GRN : abs(c) <= 20 ? C_AM : C_RED;
  txt(nm, W / 2, 20, st.pitch ? pCol(domF, LV_N - 1) : col, 3, 'c');
  snprintf(b, sizeof b, "%.1f Hz", domF); txt(b, W / 2, 62, C_WH, 0, 'c');
  const int y = 86, x0 = 20, w = 200;
  spr.fillRect(x0, y, w, 1, C_DIM);
  for (int k = -50; k <= 50; k += 10) { int x = x0 + (int)roundf((k + 50) / 100.f * w);
    spr.fillRect(x, y - (k == 0 ? 6 : 3), 1, k == 0 ? 13 : 7, k == 0 ? C_WH : C_MUT); }
  int nx = x0 + (int)roundf((clampf(c, -50, 50) + 50) / 100.f * w); spr.fillRect(nx - 1, y - 9, 3, 19, col);
  txt("-50", x0, 100, C_MUT, 0, 'c'); txt("+50", x0 + w, 100, C_MUT, 0, 'c');
  snprintf(b, sizeof b, "%+d CENT", c); txt(b, W / 2, 100, col, 0, 'c');
  if (st.pitch) {
    for (int x = 0; x < w; x++) spr.fillRect(x0 + x, 119, 1, 3, pCol(FLO * powf(FHI / FLO, x / float(w - 1)), 2));
    spr.fillRect(x0 + (int)roundf(pT(domF) * (w - 1)), 115, 1, 10, C_WH);
  }
}
static void pLevel() {
  char b[24];
  if (rmsDb < -99) snprintf(b, sizeof b, "--"); else snprintf(b, sizeof b, "%.1f", rmsDb);
  txt(b, 8, 15, rmsDb > -6 ? C_RED : C_CY, 2); txt("dBFS RMS", 10, 43, C_MUT);
  if (pkDb < -99) snprintf(b, sizeof b, "PEAK --"); else snprintf(b, sizeof b, "PEAK %.1f", pkDb); txt(b, W - 4, 18, C_AM, 0, 'r');
  snprintf(b, sizeof b, "HOLD %.1f", rmsHold); txt(b, W - 4, 30, C_WH, 0, 'r');
  const int y = 54, segs = 40, sw = 6;
  for (int s = 0; s < segs; s++) { float d = -60 + s * 1.5f; bool on = rmsDb >= d;
    spr.fillRect(s * sw, y, sw - 1, 10, on ? (d > -6 ? C_RED : d > -18 ? C_AM : C_GRN) : C_OFF); }
  int hx = (int)roundf(clampf((rmsHold + 60) / 60) * segs * sw); spr.fillRect(min(hx, W - 1), y - 2, 1, 14, C_WH);
  const int gy = 72, gh = 52;
  for (int x = 0; x < W; x += 4) { spr.drawPixel(x, gy, C_GRID); spr.drawPixel(x, gy + gh / 2, C_GRID); }
  int py = -1;
  for (int x = 0; x < W; x++) { float v = hist[(hi + 1 + x) % W]; int yy = gy + gh - (int)roundf(clampf((v + 60) / 60) * gh);
    int a = py < 0 ? yy : py; spr.fillRect(x, min(a, yy), 1, abs(a - yy) + 1, C_CY); py = yy; }
  txt("-60", 1, 125, C_MUT); txt("LAST 8s", W - 2, 125, C_MUT, 0, 'r');
}
static void statusBar() {
  spr.fillRect(0, 0, W, 11, C_BAR);
  int x = 1; char b[16];
  for (int i = 0; i < 5; i++) {
    if (i == st.page) { spr.setFont(&vf[0]); int w = spr.textWidth(PAGES[i]); spr.fillRect(x, 0, w + 5, 11, C_CY); txt(PAGES[i], x + 2, 0, C_TABTXT); x += w + 7; }
    else { snprintf(b, sizeof b, "%d", i + 1); x += txt(b, x + 1, 0, C_MUT) + 4; }
  }
  int r = W - 2;
  auto put = [&](const char* s, uint16_t c) { r -= txt(s, r, 0, c, 0, 'r') + 4; };
  put(st.demo ? "DEMO" : "MIC", C_GRN);
  if (st.gainDb) { snprintf(b, sizeof b, "+%ddB", st.gainDb); put(b, C_AM); }
  if (st.frozen) put("FRZ", C_RED);
  if (!st.logAx) put("LIN", C_WH);
  spr.fillRect(0, 11, W, 1, C_DIM);
}
static void splash() {
  spr.fillScreen(C_BG);
  txt("AUDIO SCOPE", W / 2, 34, C_CY, 1, 'c');
  txt("v0.1   240x135   16 kHz", W / 2, 58, C_MUT, 0, 'c');
  txt(", /  page      ; .  gain", W / 2, 82, C_WH, 0, 'c');
  txt("M demo   Enter mic   C color", W / 2, 96, C_WH, 0, 'c');
  spr.pushSprite(0, 0);
}

// ---------------- 按键 ----------------
static void onKey(char k) {
  switch (k) {
    case ',': st.page = (st.page + 4) % 5; break;
    case '/': st.page = (st.page + 1) % 5; break;
    case ';': st.gainDb = min(30, st.gainDb + 3); break;
    case '.': st.gainDb = max(0, st.gainDb - 3); break;
    case 'm': case 'M': st.demo = true; demoT0 = micros(); demoDone = 0; break;
    case 'f': case 'F': case ' ': st.frozen = !st.frozen; break;
    case 'h': case 'H': st.hold = !st.hold; for (int i = 0; i < NB; i++) peaks[i] = MIN_DB; break;
    case 'l': case 'L': st.logAx = !st.logAx; break;
    case 'c': case 'C': st.pitch = !st.pitch; break;
    default: if (k >= '1' && k <= '5') st.page = k - '1';
  }
}

// ---------------- 主程序 ----------------
void setup() {
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true);
  // 新版 M5GFX 默认已经是横屏 240x135；只有检测到竖屏时才转 90°（兼容旧库）
  if (M5Cardputer.Display.width() < M5Cardputer.Display.height())
    M5Cardputer.Display.setRotation((M5Cardputer.Display.getRotation() + 1) & 3);
  M5Cardputer.Display.setBrightness(110);

  buildPalettes(); fftInit(); loadFonts();
  for (int i = 0; i < NB; i++) { magS[i] = 0; dB[i] = MIN_DB; peaks[i] = MIN_DB; }
  for (int i = 0; i < W; i++) hist[i] = -90;

  spr.setColorDepth(16); spr.createSprite(W, H);
  wfs.setColorDepth(16); wfs.createSprite(W, WH); wfs.fillScreen(HEAT[0]);
  splash();

  M5.Speaker.end();
  auto mc = M5.Mic.config(); mc.sample_rate = SR; mc.noise_filter_level = 0; M5.Mic.config(mc);
  M5.Mic.begin();
  readyQ = xQueueCreate(NBUF * 2, sizeof(int));
  M5.Mic.setBufferReleaseCallback(nullptr, onRelease);
  micPrime();
  delay(1200);
}

void loop() {
  static uint32_t lastUs = micros(), lastHist = 0;
  M5Cardputer.update();
  if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
    auto& ks = M5Cardputer.Keyboard.keysState();
    if (ks.enter) st.demo = false;
    if (ks.space) onKey(' ');
    for (char c : ks.word) if (c != ' ') onKey(c);
  }

  drainMic();
  if (st.demo) genDemo();

  uint32_t now = micros(); float dt = (now - lastUs) / 1e6f; lastUs = now; if (dt > .2f) dt = .2f;
  if (!st.frozen) {
    fft(); analyse(dt); wfPush();
    if (millis() - lastHist >= 33) { lastHist = millis(); hi = (hi + 1) % W; hist[hi] = rmsDb; }
  }

  spr.fillScreen(C_BG);
  statusBar();
  switch (st.page) { case P_SPEC: pSpec(); break; case P_WF: pWf(); break; case P_SCOPE: pScope(); break; case P_TUNER: pTuner(); break; default: pLevel(); }
  spr.pushSprite(0, 0);
}
