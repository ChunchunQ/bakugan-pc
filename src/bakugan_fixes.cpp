// Faults of the game itself that the console's timing hid.
#include <rex/cvar.h>
#include <rex/ppc/context.h>
#include <rex/ppc/func.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

#include <cstring>

// [lostwake] Two reader threads (sub_8212FA48: archive reads, sub_82134720: plain files) look for a request under their lock, find
// none, mark themselves idle, ResetEvent and wait without a limit. A request that comes between the look and the ResetEvent sets the
// event for nothing: the thread sleeps for ever with work waiting ("Now Loading..." never ends; seen in the first battle, 25 Dec 2026:
// request flag +4C = 1 while the thread waited). With a short wait it looks again; an idle look costs nothing.
void BakuganReaderWaitHook(PPCRegister& r4) { r4.s64 = 4; }  // milliseconds

// [zeroheap] The game's objects are not cleared when they are made (_aligned_malloc, sub_823DCE38, under every "new"), and some members
// are read before anything is written to them. Select Character leaves out the characters that are "already taken" in four player
// slots, empty ones too: whatever lay in that memory before decided who could be drawn. (25 Dec 2026). Every new block starts as zeros now.
thread_local uint32_t g_new_size = 0;
void BakuganNewSizeHook(PPCRegister& r3) { g_new_size = r3.u32; }       // 823DCE98: malloc(size + room for the alignment)
void BakuganNewBlockHook(PPCRegister& r11) {                             // 823DCEA4: r11 = the block
  if (r11.u32 && g_new_size) std::memset(rex::system::kernel_state()->memory()->virtual_membase() + r11.u32, 0, g_new_size);
  g_new_size = 0;
}

// [lang] The game's language (bakugan_language). The game asks for the language in sub_823B6AE0 (1 English, 2 German, 3 French, 4 Spanish, 5 Italian, 6 Dutch, 7 Swedish); the last two
// it only knows by the console's country. And its Language Settings page at every start (sub_822D79C0, +14 state 3: +C0 counts 150 steps or an A) goes on at once: the choice is a setting.
REX_EXTERN(__imp__sub_823B6AE0);
REX_EXTERN(sub_823B6AE0) {
  __imp__sub_823B6AE0(ctx, base);
  const uint32_t l = rex::cvar::Query<uint32_t>("user_language");
  if (l == 16) ctx.r3.u64 = 6;
  if (l == 13) ctx.r3.u64 = 7;
}
REX_EXTERN(__imp__sub_822D79C0);
REX_EXTERN(sub_822D79C0) {
  uint8_t* o = base + ctx.r3.u32;
  if (!o[0x14] && !o[0x15] && !o[0x16]) {
    if (o[0x17] == 2) o[0x28] = 2;                               // still black: no fading in
    if (o[0x17] == 3) { o[0xC0] = o[0xC1] = o[0xC2] = 0; o[0xC3] = 0xC8; }
  }
  __imp__sub_822D79C0(ctx, base);
}

// [scene720] The game draws its 3D scene at 1120 x 584 with 2x MSAA, the most that fits into the console's 10 MB of EDRAM, and stretches it over 1280 x 720. Here it is 1280 x 720 without
// MSAA (1,800 of 2,048 EDRAM tiles): sharper at every resolution, and DLSS / FSR / DLSS5 NR find the scene (they take a full-width one; before, the rows did nothing). Anti-aliasing comes
// from the settings. sub_82189920 makes a target (r4, r5 size, r9 MSAA), sub_8239C960 the battle's still picture of the same size, sub_8217F660 sets the view.
REXCVAR_DEFINE_BOOL(bakugan_scene720, true, "BAKUGAN", "The 3D scene at 1280 x 720 instead of the console's 1120 x 584");
namespace { bool SceneSize(const PPCRegister& w, const PPCRegister& h) { return w.u32 == 0x460 && h.u32 == 0x248 && REXCVAR_GET(bakugan_scene720); } }
REX_EXTERN(__imp__sub_82189920);
REX_EXTERN(sub_82189920) {
  if (SceneSize(ctx.r4, ctx.r5)) { ctx.r4.u64 = 0x500; ctx.r5.u64 = 0x2D0; ctx.r9.u64 = 0; }
  __imp__sub_82189920(ctx, base);
}
REX_EXTERN(__imp__sub_8239C960);
REX_EXTERN(sub_8239C960) {
  if (SceneSize(ctx.r4, ctx.r5)) { ctx.r4.u64 = 0x500; ctx.r5.u64 = 0x2D0; ctx.r7.u64 = 0; }
  __imp__sub_8239C960(ctx, base);
}
REX_EXTERN(__imp__sub_8217F660);
REX_EXTERN(sub_8217F660) {
  if (SceneSize(ctx.r6, ctx.r7)) { ctx.r6.u64 = 0x500; ctx.r7.u64 = 0x2D0; }
  __imp__sub_8217F660(ctx, base);
}
