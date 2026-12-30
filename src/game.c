// DoDonPachi Resurrection HD: extra iOS functions and data, watchdog, sleep/resume, measurements and game hooks.
// C++ runtime, mach time, stdio, extra Objective-C runtime calls, CoreFoundation constants, keychain.
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <kubridge.h>
#include <stdarg.h>
#include <psp2/io/fcntl.h>
#include <time.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/power.h>
#include "objc.h"

// ---------------- C++ runtime ----------------
static void *ios_new(uint32_t n) { void *p = malloc(n ? n : 1); if (!p) dslog("[RAM-bound] [error] operator new(%u): out of memory [memory exhaustion]", n); return p; }
static void ios_delete(void *p) { free(p); }
static int ios_cxa_atexit(void (*f)(void *), void *arg, void *dso) { return 0; }   // global destructors: the game never exits
static void ios_cxa_pure_virtual(void) { dslog("[CPU-bound] [error] pure virtual function called"); dslog_flush(); for (;;) sceKernelDelayThread(1000000); }
static void ios_terminate(void) { dslog("[CPU-bound] [error] std::terminate called (C++ exception not handled)"); dslog_flush(); for (;;) sceKernelDelayThread(1000000); }
static void *ios_cxa_begin_catch(void *e) { dslog("[warning] __cxa_begin_catch called (C++ exception)"); return e; }
static void ios_unwind_resume(void *e) { dslog("[CPU-bound] [error] _Unwind_SjLj_Resume: C++ exception thrown; exceptions are not supported"); dslog_flush(); for (;;) sceKernelDelayThread(1000000); }
static int ios_personality(void) { return 0; }
static uint32_t g_typeinfo_vtbl[3][16];   // __cxxabiv1 typeinfo vtables (only used for RTTI/exceptions)

// ---------------- mach time ----------------
// mach_absolute_time in nanoseconds, timebase 1/1
static uint64_t ios_mach_absolute_time(void) { return sceKernelGetProcessTimeWide() * 1000ull; }
static int ios_mach_timebase_info(uint32_t *tb) { tb[0] = 1; tb[1] = 1; return 0; }
static int ios_host_info(uint32_t host, int flavor, int *info, uint32_t *count) {
  // HOST_BASIC_INFO (1): max_cpus, avail_cpus, memory_size, cpu_type, cpu_subtype, ...
  if (flavor == 1 && info && count && *count >= 5) { info[0] = 1; info[1] = 1; info[2] = 512 << 20; info[3] = 12; info[4] = 9; return 0; }
  return 5;   // KERN_FAILURE
}
static int g_mb_cur_max = 1;

// ---------------- stdio: to the log ----------------
char *ns_vformat(const char *fmt, va_list ap);
static int ios_printf(const char *fmt, ...) {
  va_list ap; va_start(ap, fmt); char *t = ns_vformat(fmt, ap); va_end(ap);
  int n = strlen(t); while (n && (t[n - 1] == '\n' || t[n - 1] == '\r')) t[--n] = 0;
  if (n) dslogv("game printf: %s", t);
  free(t); return n;
}
// The game's main state machine prints its state ("GC_WARNING", "GC_INITIAL"...) on every frame: only changes are logged.
static int ios_puts(const char *s) {
  static char last[4][48]; static int n; char b[48]; snprintf(b, sizeof b, "%s", s ? s : "");
  for (int i = 0; i < 4; i++) if (!strcmp(last[i], b)) return 1;
  memcpy(last[n++ & 3], b, sizeof b); dslogv("game puts: %s", b); return 1;
}
static int ios_putchar(int c) { return c; }
static int ios_vsnprintf(char *dst, size_t n, const char *fmt, va_list ap) {
  char *t = ns_vformat(fmt, ap); int r = strlen(t);
  if (n) { size_t k = (size_t)r < n - 1 ? (size_t)r : n - 1; memcpy(dst, t, k); dst[k] = 0; }
  free(t); return r;
}
static int64_t ios_divdi3(int64_t a, int64_t b) { return b ? a / b : 0; }
static int64_t ios_moddi3(int64_t a, int64_t b) { return b ? a % b : 0; }
static int ios_toupper_(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
static int ios_vsprintf(char *dst, const char *fmt, va_list ap) {
  char *t = ns_vformat(fmt, ap); int r = strlen(t); memcpy(dst, t, r + 1); free(t); return r;
}

// ---------------- float conversions (softfp) ----------------
SOFTFP static uint64_t ios_fixunssfdi(float x) { return x <= 0 ? 0 : (uint64_t)x; }
SOFTFP static double ios_floatundidf(uint64_t x) { return (double)x; }

// ---------------- extra Objective-C runtime ----------------
static int ios_class_addMethod(Class_t *c, SEL s, IMP imp, const char *types) {
  if (!c || !s) return 0;
  if (class_lookup(c, s)) { dslogv("class_addMethod %s %s: already present", class_name(c), s); }
  class_add(c, s, (void *)imp); dslog("class_addMethod -[%s %s]", class_name(c), s); return 1;
}
static void *ios_class_getInstanceMethod(Class_t *c, SEL s) {
  // Returns a non-NULL token when the method exists (callers in the game only test it for NULL)
  return c && s && class_lookup(c, s) ? (void *)class_lookup(c, s) : NULL;
}
typedef struct { int32_t *offset; const char *name, *type; uint32_t align, size; } Ivar_t;
static Ivar_t *ios_class_getInstanceVariable(Class_t *c, const char *name) {
  for (; c && name; c = c->superclass) {
    ivar_list_t *l = RO(c)->ivars; if (!l) continue;
    uint32_t es = l->entsize ? l->entsize : sizeof(Ivar_t);
    for (uint32_t i = 0; i < l->count; i++) {
      Ivar_t *v = (Ivar_t *)((uint8_t *)l->v + i * es);
      if (v->name && !strcmp(v->name, name)) return v;
    }
  }
  return NULL;
}
static const uint8_t *ios_class_getIvarLayout(Class_t *c) { return c ? RO(c)->ivarLayout : NULL; }
static const char *ios_ivar_getName(Ivar_t *v) { return v ? v->name : NULL; }
static int32_t ios_ivar_getOffset(Ivar_t *v) { return v && v->offset ? *v->offset : 0; }
static void ios_object_setIvar(id o, Ivar_t *v, id val) { if (o && v && v->offset) *(id *)((uint8_t *)o + *v->offset) = val; }
typedef struct { SEL name; const char *types; } MethodDesc;
static MethodDesc ios_protocol_getMethodDescription(void *proto, SEL s, int req, int inst) { MethodDesc d = {NULL, NULL}; return d; }

static SEL ios_NSSelectorFromString(id s) { return s ? sel_registerName(nsstring_utf8(s)) : NULL; }
static id ios_class_createInstance(Class_t *c, uint32_t extra) { return c ? objc_alloc(c, extra) : NULL; }
static Class_t *ios_objc_lookUpClass(const char *n) { return n ? objc_getClass(n) : NULL; }
static void *ios_class_getProperty(Class_t *c, const char *n) { return NULL; }
static const char *ios_property_getAttributes(void *p) { return ""; }

// ---------------- CoreFoundation ----------------
static double g_cf_1970 = 978307200.0;   // kCFAbsoluteTimeIntervalSince1970 (data)
static void *g_cf_alloc_default = NULL;         // kCFAllocatorDefault (NULL = default allocator)
static id g_cf_true;                            // kCFBooleanTrue
static float g_cg_identity[6] = {1, 0, 0, 1, 0, 0};   // CGAffineTransformIdentity (used by OpenFeint)
SOFTFP static void ios_CGAffineTransformMakeRotation(float *o, float a) { float c = cosf(a), s = sinf(a); o[0] = c; o[1] = s; o[2] = -s; o[3] = c; o[4] = o[5] = 0; }   // struct returned through r0
static int ios_CFNumberGetType(id n) { return 4; }   // kCFNumberSInt64Type: our NSNumber answers longLongValue
static void ios_CFStringAppendCharacters(id s, const uint16_t *ch, int n) {
  char *u = malloc(n * 3 + 1), *q = u;
  for (int i = 0; i < n; i++) { uint32_t c = ch[i];
    if (c < 0x80) *q++ = c; else if (c < 0x800) { *q++ = 0xc0 | c >> 6; *q++ = 0x80 | (c & 63); }
    else { *q++ = 0xe0 | c >> 12; *q++ = 0x80 | ((c >> 6) & 63); *q++ = 0x80 | (c & 63); } }
  *q = 0; id t = nsstring_from_cstr(u); free(u);
  MSG(s, "appendString:", t); objc_release_(t);
}

// ---------------- UIKit drawing context stack ----------------
void cg_push(void *c); void cg_pop(void);
static void ios_UIGraphicsPushContext(void *c) { cg_push(c); }
static void ios_UIGraphicsPopContext(void) { cg_pop(); }

// ---------------- keychain ----------------
// Keychain (build 2e): kept in GAME_DIR/keychain.txt. Black Label ties its purchases (save.dat PD_n / purcheck) to the
// "uniqueInstallationIdentifier" item (service = bundle id); if the item is missing at start it makes a new one and
// erases the purchases with the "switching devices" notice. Items are keyed by service|account; the value (kSecValueData)
// is kept as hex. CopyMatching: kSecReturnData -> the NSData, otherwise (kSecReturnAttributes) the query as attributes.
#define KC_FILE GAME_DIR "/keychain.txt"
#define KC_MAX 8
static struct { char key[160]; uint8_t val[256]; int len; } g_kc[KC_MAX]; static int g_kc_n = -1;
static id kc_get(id d, const char *k) { return d ? MSG(d, "objectForKey:", objc_autorelease_(nsstring_from_cstr(k))) : NULL; }
static void kc_key(id d, char *o, int n) {
  id sv = kc_get(d, "kSecAttrService"), ac = kc_get(d, "kSecAttrAccount");
  const char *a = sv ? nsstring_utf8(sv) : NULL, *b = ac ? nsstring_utf8(ac) : NULL;
  snprintf(o, n, "%s|%s", a ? a : "", b ? b : "");
}
static void kc_load(void) {
  if (g_kc_n >= 0) return;
  g_kc_n = 0; char buf[4096] = {0}; SceUID fd = sceIoOpen(KC_FILE, SCE_O_RDONLY, 0);
  if (fd < 0) return;
  int r = sceIoRead(fd, buf, sizeof buf - 1); sceIoClose(fd); if (r <= 0) return;
  for (char *l = buf; l && *l && g_kc_n < KC_MAX; ) {
    char *t = strchr(l, '\t'), *e = strchr(l, '\n'); if (!t || (e && t > e)) break;
    int kl = t - l; if (kl > 159) kl = 159; memcpy(g_kc[g_kc_n].key, l, kl); g_kc[g_kc_n].key[kl] = 0;
    int len = 0; for (char *h = t + 1; h[0] && h[1] && h[0] != '\n' && len < 256; h += 2) { unsigned v; if (sscanf(h, "%2x", &v) != 1) break; g_kc[g_kc_n].val[len++] = v; }
    g_kc[g_kc_n].len = len; g_kc_n++;
    l = e ? e + 1 : NULL;
  }
  dslog("keychain: %d item(s) loaded from keychain.txt", g_kc_n);
}
static void kc_save(void) {
  SceUID fd = sceIoOpen(KC_FILE, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777); if (fd < 0) return;
  char line[160 + 520];
  for (int i = 0; i < g_kc_n; i++) { int n = snprintf(line, sizeof line, "%s\t", g_kc[i].key);
    for (int j = 0; j < g_kc[i].len; j++) n += snprintf(line + n, sizeof line - n, "%02x", g_kc[i].val[j]);
    line[n++] = '\n'; sceIoWrite(fd, line, n); }
  sceIoClose(fd);
}
static int kc_find(const char *k) { for (int i = 0; i < g_kc_n; i++) if (!strcmp(g_kc[i].key, k)) return i; return -1; }
static int ios_SecItemAdd(id attrs, id *result) {
  kc_load(); if (result) *result = NULL;
  char k[160]; kc_key(attrs, k, sizeof k);
  id v = kc_get(attrs, "kSecValueData"); int i = kc_find(k);
  if (i >= 0) { dslog("keychain: SecItemAdd %s: already there (errSecDuplicateItem)", k); return -25299; }
  if (g_kc_n >= KC_MAX) return -34;   // errSecAllocate
  i = g_kc_n++; snprintf(g_kc[i].key, sizeof g_kc[i].key, "%s", k);
  int len = v ? (int)(intptr_t)MSG(v, "length") : 0; if (len > 256) len = 256;
  if (len) memcpy(g_kc[i].val, (const void *)MSG(v, "bytes"), len);
  g_kc[i].len = len; kc_save();
  dslog("keychain: SecItemAdd %s (%d bytes), saved to keychain.txt", k, len);
  return 0;
}
static int ios_SecItemCopyMatching(id query, id *result) {
  kc_load(); if (result) *result = NULL;
  char k[160]; kc_key(query, k, sizeof k); int i = kc_find(k);
  int want_data = kc_get(query, "kSecReturnData") != NULL;
  if (i < 0) { dslog("keychain: SecItemCopyMatching %s -> not found", k); return -25300; }   // errSecItemNotFound
  if (result) {
    if (want_data) *result = objc_retain_(MSG((id)objc_getClass("NSData"), "dataWithBytes:length:", g_kc[i].val, g_kc[i].len));
    else *result = objc_retain_(MSG((id)objc_getClass("NSMutableDictionary"), "dictionaryWithDictionary:", query));
  }
  dslog("keychain: SecItemCopyMatching %s -> found (%s)", k, want_data ? "data" : "attributes");
  return 0;
}
static int ios_SecItemDelete(id query) {
  kc_load(); char k[160]; kc_key(query, k, sizeof k); int i = kc_find(k);
  if (i < 0) return -25300;
  g_kc[i] = g_kc[--g_kc_n]; kc_save(); dslog("keychain: SecItemDelete %s", k); return 0;
}

// ---------------- small C / C++ functions (used by OpenFeint's tables when the program starts) ----------------
static int ios_guard_acquire(uint8_t *g) { return !(g[0] & 1); }
static void ios_guard_release(uint8_t *g) { g[0] = 1; }
static void ios_guard_abort(uint8_t *g) { (void)g; }
extern void rb_insert(int left, void *x, void *p, void *header) __asm__("_ZSt29_Rb_tree_insert_and_rebalancebPSt18_Rb_tree_node_baseS0_RS_");
extern void *rb_decrement(void *x) __asm__("_ZSt18_Rb_tree_decrementPSt18_Rb_tree_node_base");

static void ios_dyld_stub_binder(void) { dslog("[CPU-bound] [error] dyld_stub_binder called (lazy symbol not bound)"); }

uintptr_t mushi_resolve_symbol(const char *name) {
  static const struct { const char *n; void *p; } t[] = {
    {"__Znwm", ios_new}, {"__ZdlPv", ios_delete}, {"__Znam", ios_new}, {"__ZdaPv", ios_delete}, {"___cxa_atexit", ios_cxa_atexit}, {"___cxa_pure_virtual", ios_cxa_pure_virtual},
    {"__ZSt9terminatev", ios_terminate}, {"___cxa_begin_catch", ios_cxa_begin_catch}, {"__Unwind_SjLj_Resume", ios_unwind_resume},
    {"___gxx_personality_sj0", ios_personality}, {"___objc_personality_v0", ios_personality},
    {"__ZTVN10__cxxabiv117__class_type_infoE", g_typeinfo_vtbl[0]}, {"__ZTVN10__cxxabiv120__si_class_type_infoE", g_typeinfo_vtbl[1]},
    {"__ZTVN10__cxxabiv121__vmi_class_type_infoE", g_typeinfo_vtbl[2]},
    {"_mach_absolute_time", ios_mach_absolute_time}, {"_mach_timebase_info", ios_mach_timebase_info}, {"_host_info", ios_host_info},
    {"___mb_cur_max", &g_mb_cur_max},
    {"_printf", ios_printf}, {"_puts", ios_puts}, {"_vsprintf", ios_vsprintf}, {"_vsnprintf", ios_vsnprintf}, {"_putchar", ios_putchar}, {"___toupper", ios_toupper_},
    {"___divdi3", ios_divdi3}, {"___moddi3", ios_moddi3},
    {"_NSSelectorFromString", ios_NSSelectorFromString}, {"_sel_registerName", sel_registerName}, {"_class_createInstance", ios_class_createInstance},
    {"_objc_lookUpClass", ios_objc_lookUpClass}, {"_class_getProperty", ios_class_getProperty}, {"_property_getAttributes", ios_property_getAttributes},
    {"___fixunssfdi", ios_fixunssfdi}, {"___floatundidf", ios_floatundidf},
    {"_class_addMethod", ios_class_addMethod}, {"_class_getInstanceMethod", ios_class_getInstanceMethod},
    {"_class_getInstanceVariable", ios_class_getInstanceVariable}, {"_class_getIvarLayout", ios_class_getIvarLayout},
    {"_ivar_getName", ios_ivar_getName}, {"_ivar_getOffset", ios_ivar_getOffset}, {"_object_setIvar", ios_object_setIvar},
    {"_protocol_getMethodDescription", ios_protocol_getMethodDescription},
    {"_kCFAbsoluteTimeIntervalSince1970", &g_cf_1970}, {"_kCFAllocatorDefault", &g_cf_alloc_default}, {"_kCFBooleanTrue", &g_cf_true},
    {"_CFNumberGetType", ios_CFNumberGetType}, {"_CFStringAppendCharacters", ios_CFStringAppendCharacters},
    {"_UIGraphicsPushContext", ios_UIGraphicsPushContext}, {"_UIGraphicsPopContext", ios_UIGraphicsPopContext},
    {"_SecItemAdd", ios_SecItemAdd}, {"_SecItemCopyMatching", ios_SecItemCopyMatching}, {"_SecItemDelete", ios_SecItemDelete},
    {"dyld_stub_binder", ios_dyld_stub_binder},
    {"_strcpy", strcpy}, {"___cxa_guard_acquire", ios_guard_acquire}, {"___cxa_guard_release", ios_guard_release}, {"___cxa_guard_abort", ios_guard_abort},
    {"__ZSt29_Rb_tree_insert_and_rebalancebPSt18_Rb_tree_node_baseS0_RS_", rb_insert}, {"__ZSt18_Rb_tree_decrementPSt18_Rb_tree_node_base", rb_decrement},
    {"_CGAffineTransformIdentity", g_cg_identity}, {"_CGAffineTransformMakeRotation", ios_CGAffineTransformMakeRotation},
  };
  if (!g_cf_true && objc_getClass("NSNumber")) g_cf_true = objc_retain_(MSG((id)objc_getClass("NSNumber"), "numberWithBool:", 1));
  for (unsigned i = 0; i < sizeof(t) / sizeof(t[0]); i++) if (!strcmp(t[i].n, name)) return (uintptr_t)t[i].p;
  return 0;
}

// ---------------- frame time breakdown (measurement) ----------------
// g_t_mainloop = the game's logic of a frame (+[GameMain MainLoop]); reported every 5 s together with
// the time spent drawing and presenting (uikit.c).
uint64_t g_t_mainloop;
volatile uint32_t g_mainloop_count;
void lowfix_report(void);
// ---- memory measurement ----
// Every 10 s and at each new peak above 90 % of the heap: heap in use (newlib mallinfo), its peak, and free memory.
#include <malloc.h>
static void mem_report(void) {
  static uint32_t peak, last_log_frame, warned; extern int _newlib_heap_size_user;
  struct mallinfo mi = mallinfo(); uint32_t used = (uint32_t)mi.uordblks, heap = (uint32_t)_newlib_heap_size_user;
  int newpeak = used > peak; if (newpeak) peak = used;
  if (g_mainloop_count - last_log_frame >= (DS_VERBOSE ? 600 : 3600) || (newpeak && used > heap / 10 * 9 && !warned)) {
    if (used > heap / 10 * 9) warned = 1;
    last_log_frame = g_mainloop_count;
    SceKernelFreeMemorySizeInfo fm = {sizeof(fm)}; sceKernelGetFreeMemorySize(&fm);
    dslog("%s memory: heap in use %u KiB (peak %u KiB) of %u KiB, heap arena %u KiB; free outside the heap %u KiB (user), %u KiB (CDRAM)",
          peak > heap / 10 * 9 ? "[RAM-bound] [warning] heap almost full [memory pressure]" : "[RAM-bound] [OK]",
          used >> 10, peak >> 10, heap >> 10, (uint32_t)mi.arena >> 10, fm.size_user >> 10, fm.size_cdram >> 10);
  }
}
// ---------------- the game's state ----------------
// _GameConrtrolMain (0x58b7c) keeps its state at 0x929b04: 0 start, 1 "warning" screen, 2 reset, 3 initial tasks (logos, title,
// menus, demonstration), 5 GameManager: the menus and the game, 6 end. pad.c tells them apart (and logs every change).
#define A_CONTROL 0x929b04
static int control(void) { return g_base ? G32(A_CONTROL) : -1; }
extern int pad_run_active(void), pad_in_play(void);
// ---------------- saving ----------------
// On the iPhone the save is written when the player leaves the game (Home button: -[EAGLView backupResource], which calls
// _saveload_saveData at 0x16354). Here also: at the end of a run, two seconds after the last touch in the menus (options), when
// the Vita goes to sleep and on START + SELECT. Never before the game has loaded its own save.
#define A_SAVE_FN   0x16354
#define A_SAVELOAD  0x3e8480    // the saveload object
#define A_SAV_OFF   0x3b61b0    // offset of its variable "sav" (the savedata object)
static volatile int g_save_req; static const char *volatile g_save_why;
void game_save(const char *why) {   // main thread only
  id sl = *(id *)G(A_SAVELOAD);
  if (!sl || !*(id *)((uint8_t *)sl + G32(A_SAV_OFF))) { dslogv("save: nothing loaded yet (%s)", why); return; }
  uint64_t t0 = sceKernelGetProcessTimeWide(); void *pool = pool_push();
  ((void (*)(void))G(A_SAVE_FN))();
  pool_pop(pool); dslog("save: save.dat written (%s) in %.1f ms", why, (sceKernelGetProcessTimeWide() - t0) / 1000.0);
}
void game_save_request(const char *why) { g_save_why = why; g_save_req = 1; }   // any thread: done at the next frame
volatile uint32_t g_touch_ends;   // touches lifted (input.c)
static void save_tick(void) {
  static int last = -1; static uint32_t te, wait; int c = pad_run_active();
  if (c != last) { if (last == 1) game_save_request("end of the run"); last = c; te = g_touch_ends; wait = 0; }
  if (c) te = g_touch_ends;
  else if (g_touch_ends != te) { te = g_touch_ends; wait = 120; }
  else if (wait && !--wait) game_save_request("menus");
  if (g_save_req) { g_save_req = 0; game_save(g_save_why ? g_save_why : "?"); }
}
// ---------------- frame measurement ----------------
// +[GameMain MainLoop] (0xa9e4) = the logic of a frame; the rest of -[ES1Renderer render] = drawing.
void gfx_phase_mainloop(int inside, uint64_t ml_us);
volatile uint32_t g_ssd_total, g_ssd_calls;   // sprites (all frames / this frame), for the slow-frame lines of uikit.c
uint64_t g_core_us;
static struct { uint64_t t, ml, ml_max; uint32_t n, spr, spr_max; } W;
static void play_report(uint64_t now) {
  if (!DS_VERBOSE) return;
  if (!W.t) W.t = now;
  if (now - W.t < 5000000) return;
  if (W.n) dslog("[CPU-bound: one core, main thread] state %d, %u frames in 5 s: game logic %.2f ms avg, %.2f max; sprites %u avg, %u max", control(),
                 (unsigned)W.n, W.ml / 1000.0 / W.n, W.ml_max / 1000.0, (unsigned)(W.spr / W.n), (unsigned)W.spr_max);
  memset(&W, 0, sizeof W); W.t = now;
}
volatile int g_cur_loadid = -1;   // (texture diagnostics of gl.c)
static IMP g_mainloop_orig;
IMPL static void mainLoop_timed(id self, SEL c) {
  g_mainloop_count++;
  mem_report(); save_tick();
  gfx_phase_mainloop(1, 0);   // drawing detail (gl.c): what happens inside the logic is counted apart
  uint64_t t0 = sceKernelGetProcessTimeWide(); play_report(t0);
  { extern void waitctl_step_begin(void), waitctl_step_end(void);       // WAIT CONTROL (waitctl.c)
    waitctl_step_begin(); ((IMPL void (*)(id, SEL))g_mainloop_orig)(self, c); waitctl_step_end(); }
  uint64_t ml = sceKernelGetProcessTimeWide() - t0; g_core_us = ml;
  g_t_mainloop += ml; gfx_phase_mainloop(0, ml);
  uint32_t ns = ((uint32_t (*)(void))G(0x9838))();   // _CVSpGetSpriteCount: sprites the logic asked for in this frame
  g_ssd_calls = ns; g_ssd_total += ns;
  W.n++; W.ml += ml; if (ml > W.ml_max) W.ml_max = ml; W.spr += ns; if (ns > W.spr_max) W.spr_max = ns;
}
// ---------------- watchdog: main-thread stall diagnosis (Game Over hang) ----------------
// If the main run loop has not completed an iteration for 3 s, the log gets: what the main thread was running
// (breadcrumb set by the run loop), the state of every thread of the port, and then, once each, every wait
// function that is called while stalled, with the thread and the game address that called it.
volatile uint32_t g_loop_iter; const char *volatile g_crumb = "start"; volatile const char *g_crumb_sel = "";
volatile int g_stall;
static SceUID g_wd_uids[24]; static const char *g_wd_names[24]; static int g_wd_n;
void wd_register(SceUID uid, const char *name) { if (g_wd_n < 24) { g_wd_uids[g_wd_n] = uid; g_wd_names[g_wd_n] = name; g_wd_n++; } }
static const char *addr_txt(void *ra, char *b) {
  uintptr_t a = (uintptr_t)ra;
  if (a >= g_base && a < g_base + g_vmsize) sprintf(b, "game+%#x", GAMEADDR(a)); else sprintf(b, "eboot:%p", ra);
  return b;
}
void stall_note(const char *what, void *ra, const char *extra) {
  if (!g_stall) return;
  static struct { const char *w; void *ra; SceUID t; } seen[48]; static int n;
  SceUID t = sceKernelGetThreadId();
  for (int i = 0; i < n; i++) if (seen[i].w == what && seen[i].ra == ra && seen[i].t == t) return;
  if (n >= 48) return;
  seen[n].w = what; seen[n].ra = ra; seen[n].t = t; n++;
  extern int threads_is_main(void);
  char b[32]; SceKernelThreadInfo ti; ti.size = sizeof(ti); const char *nm = "?";
  if (sceKernelGetThreadInfo(t, &ti) >= 0) nm = ti.name;
  dslog("[CPU-bound] stall: %s thread '%s' waiting in %s%s%s, called from %s", threads_is_main() ? "MAIN" : "other", nm, what,
        extra ? " " : "", extra ? extra : "", addr_txt(ra, b));
}
static void wd_threads(const char *when) {
  static const char *st[] = {"?", "running", "ready", "?", "standby", "?", "?", "?", "waiting"};
  for (int i = 0; i < g_wd_n; i++) {
    SceKernelThreadInfo ti; ti.size = sizeof(ti);
    if (sceKernelGetThreadInfo(g_wd_uids[i], &ti) < 0) continue;   // ended
    dslog("  %s thread '%s' (%s): status %s (%u), wait type %#x on %#x, priority %d, core %d, CPU time %llu us",
          when, ti.name, g_wd_names[i], ti.status <= 8 ? st[ti.status] : "dormant/dead", ti.status, ti.waitType, ti.waitId,
          ti.currentPriority, ti.currentCpuId, (unsigned long long)ti.runClocks);
  }
}
static int wd_thread(SceSize n, void *p) {
  uint32_t last = g_loop_iter, lastml = g_mainloop_count; int still = 0, reported = 0;
  for (;;) {
    sceKernelDelayThread(500000);
    { void lowfix_report(void); lowfix_report(); }
    { static int reg; extern int threads_main_uid(void); if (!reg && threads_main_uid()) { reg = 1; wd_register(threads_main_uid(), "main thread"); } }
    uint32_t it = g_loop_iter;
    if (it != last) { last = it; lastml = g_mainloop_count;
      if (reported) { dslog("stall: the main loop is running again"); g_stall = 0; reported = 0; } still = 0; continue; }
    if (++still == 6 && !reported) {   // 3 s
      reported = 1;
      dslog("[CPU-bound] stall: main-thread stall, the main loop has not advanced for 3 s (inside: %s %s; game logic frames %s)",
            g_crumb, g_crumb_sel ? (const char *)g_crumb_sel : "", g_mainloop_count != lastml ? "still advancing" : "stopped");
      wd_threads("at 3 s:");
      g_stall = 1;
    }
    if (still == 16 && reported) { dslog("stall: 8 s (CPU time growing = busy loop, not a wait)"); wd_threads("at 8 s:"); }
  }
  return 0;
}
void watchdog_start(void) {
  SceUID t = sceKernelCreateThread("mh_watchdog", wd_thread, 0x10000100 - 0x20, 0x4000, 0, 0, NULL);
  if (t >= 0) sceKernelStartThread(t, 0, NULL);
}

// ---------------- sleep / resume (1.01) ----------------
// One log line when the Vita goes to sleep and one when it wakes up; on resume the CPU speed is set again (gl.c).
static int power_cb(int id, int count, int notify, void *common) {
  static int asleep;   // the system and the app notices both arrive: one line per sleep and per wake
  if ((notify & (SCE_POWER_CB_SYSTEM_SUSPEND | SCE_POWER_CB_APP_SUSPEND)) && !asleep) { asleep = 1; dslog("power: the Vita is going to sleep"); game_save_request("sleep"); dslog_flush(); }
  if (notify & (SCE_POWER_CB_SYSTEM_RESUME | SCE_POWER_CB_APP_RESUME)) {
    if (asleep) { asleep = 0; dslog("power: the Vita woke up (CPU %d MHz)", scePowerGetArmClockFrequency()); }
    void gfx_clock_reapply(void); gfx_clock_reapply(); }   // (on every resume, logged or not)
  return 0;
}
static int power_thread(SceSize n, void *p) {
  SceUID cb = sceKernelCreateCallback("power_cb", 0, power_cb, NULL);
  int r = cb >= 0 ? scePowerRegisterCallback(cb) : cb;
  dslog("power: sleep / resume callback %s (%#x)", r >= 0 ? "registered" : "NOT registered", r);
  for (;;) sceKernelDelayThreadCB(1000000);
  return 0;
}
static void power_watch_start(void) {
  SceUID t = sceKernelCreateThread("mh_power", power_thread, 0x10000100 - 0x20, 0x4000, 0, 0, NULL);
  if (t >= 0) sceKernelStartThread(t, 0, NULL);
}

// Inline caches of the message call sites (objc.c): stage 2. No block is installed.
uint32_t g_ic_nblocks;
// ---------------- parts of the earlier ports that this game does not use ----------------
volatile int g_bgm_releasing;                                                       // imports.c, usleep
// ---------------- online services: off ----------------
IMPL static int off_no(id self, SEL c) { static int n; if (n++ < 20) dslog("online: %s -> NO (offline)", c ? (const char *)c : "?"); return 0; }
IMPL static void off_nop(id self, SEL c) { static int n; if (n++ < 20) dslog("online: %s ignored (offline)", c ? (const char *)c : "?"); }
IMPL static uint64_t off_quiet(id self, SEL c) { return 0; }
// OpenFeint and Game Center: every class method answers 0 / nil at once, so none of their code runs (servers closed long ago).
static uint32_t off_class(const char *name) {
  Class_t *k = objc_getClass(name); if (!k) { dslog("[warning] online: class %s not found", name); return 0; }
  uint32_t n = 0; const GameSection *cs = game_section("__objc_catlist");
  int ncat = cs ? (int)(cs->size / 4) : 0;
  for (int j = -1; j < ncat; j++) {
    method_list_t *ml = RO(k->isa)->baseMethods;
    if (j >= 0) { category_t *c = ((category_t **)cs->addr)[j]; if (c->cls != k) continue; ml = c->cmeth; }
    if (!ml) continue;
    uint32_t es = ml->entsize_flags & ~3u;
    for (uint32_t i = 0; i < ml->count; i++) { SEL s = *(SEL *)((uint8_t *)ml->m + i * es);
      if (!strcmp(s, "load") || !strcmp(s, "initialize") || !strncmp(s, "alloc", 5) || !strcmp(s, "class")) continue;
      class_add_meta(k, s, off_quiet); n++; }
  }
  return n;
}
IMPL static int off_url(id self, SEL c, id url) { dslog("online: openURL ignored"); return 0; }
// +[evacUtil DecodBinary:size:] (0xcc88): XOR of a file with a 4-byte key, one byte at a time (0.15 s for a 5 MB music). The same, 16 bytes at a time.
#include <arm_neon.h>
IMPL static int decod_binary(id self, SEL c, uint8_t *p, int n) {
  const uint8_t *k = (const uint8_t *)G(0x383e38); uint32_t w; memcpy(&w, k, 4); uint32x4_t v = vdupq_n_u32(w); int i = 0;
  for (; i + 16 <= n; i += 16) vst1q_u8(p + i, veorq_u8(vld1q_u8(p + i), vreinterpretq_u8_u32(v)));
  for (; i < n; i++) p[i] ^= k[i & 3];
  return 1;
}
// ---------------- small iOS methods this game uses and the earlier ports did not ----------------
IMPL static int X_api1(id s, SEL c) { return 1; }              // -[EAGLContext API]: OpenGL ES 1
IMPL static id X_nil(id s, SEL c) { return NULL; }
IMPL static id X_self(id s, SEL c) { return s; }
IMPL static void X_nop(id s, SEL c) {}
IMPL static int X_getCString(id s, SEL c, char *b, uint32_t max, uint32_t enc) {
  const char *u = nsstring_utf8(s); uint32_t n = u ? strlen(u) : 0; if (!b || n + 1 > max) return 0;
  memcpy(b, u ? u : "", n + 1); return 1;
}
IMPL static id X_spinner(id s, SEL c, int style) { return MSG(s, "init"); }
static void add_if(const char *cls, const char *sel, void *fn, int meta) {
  Class_t *k = objc_getClass(cls); if (!k) { dslog("[warning] class %s not found (-%s)", cls, sel); return; }
  if (meta) class_add_meta(k, sel, fn); else class_add(k, sel, fn);
}
static void ios_extras(void) {
  add_if("EAGLContext", "API", X_api1, 0);
  add_if("NSString", "getCString:maxLength:encoding:", X_getCString, 0);
  add_if("UIActivityIndicatorView", "initWithActivityIndicatorStyle:", X_spinner, 0);
  add_if("UIActivityIndicatorView", "setActivityIndicatorViewStyle:", X_nop, 0);
  add_if("UIActivityIndicatorView", "startAnimating", X_nop, 0); add_if("UIActivityIndicatorView", "stopAnimating", X_nop, 0);
  add_if("UITextView", "scrollRangeToVisible:", X_nop, 0); add_if("UIButton", "setTintColor:", X_nop, 0);
  add_if("UIImage", "resizableImageWithCapInsets:", X_self, 0);
  add_if("UIAccelerometer", "sharedAccelerometer", X_nil, 1);
  add_if("NSMutableURLRequest", "requestWithURL:", X_nil, 1); add_if("NSURLConnection", "connectionWithRequest:delegate:", X_nil, 1);
  add_if("NSSet", "setWithArray:", X_nil, 1);                  // (only for the shop's product request, never sent)
  add_if("UIViewController", "dismissModalViewControllerAnimated:", X_nop, 0);
}
static void hook_i(Class_t *k, const char *cls, const char *sel, void *fn, IMP *orig) {
  IMP o = k ? class_lookup(k, sel_registerName(sel)) : NULL;
  if (orig) *orig = o;
  if (!o) { dslog("[warning] -[%s %s] not found: hook not installed", cls, sel); return; }
  class_add(k, sel, fn);
}
void game_hooks(void) {
  watchdog_start();
  power_watch_start();
  ios_extras();
  static const char *const off[] = {"OpenFeint", "evacOF", "OFHighScoreService", "OFAchievementService", "OFNotification", "OFNotificationData",
                                    "OFDelegatesContainer", "OpenFeintGameCenter"};
  uint32_t n = 0; for (unsigned i = 0; i < sizeof off / sizeof *off; i++) n += off_class(off[i]);
  dslog("online: OpenFeint and Game Center off (%u methods)", (unsigned)n);
  hook_i(objc_getClass("caveNews"), "caveNews", "checkUpdate", off_nop, NULL);   // the news server is closed
  Class_t *k;
  if ((k = objc_getClass("UIApplication"))) class_add(k, "openURL:", off_url);
  if ((k = objc_getClass("GameMain"))) {
    g_mainloop_orig = class_lookup(k->isa, sel_registerName("MainLoop"));
    if (g_mainloop_orig) class_add_meta(k, "MainLoop", mainLoop_timed); else dslog("[warning] +[GameMain MainLoop] not found: no measurements, no automatic save");
  }
  if ((k = objc_getClass("evacUtil")) && class_lookup(k->isa, sel_registerName("DecodBinary:size:"))) class_add_meta(k, "DecodBinary:size:", decod_binary);
  { void sprites_hooks(void); sprites_hooks(); }
  { void tc_hooks(void); tc_hooks(); }   // converted sheets (texcache.c)
}
