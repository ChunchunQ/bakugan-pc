// [pcwords] No console words in the game's texts (NEW_PORT 11): "Xbox 360 console" -> "PC" and so on, in memory, when the game opens
// a text table (font/common_<Language>.txb, "pastrtbl": be32 count at +C, offsets from the table's start at +[+10], UTF-16BE strings
// with a 0 at the end). Every new text is shorter than the old one, so it is written over it in place. Nothing on disc is changed.
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

#include <string>
#include <utility>

namespace {
const std::pair<const char16_t*, const char16_t*> kReplace[] = {   // longest first
    {u"your Xbox 360 console", u"your PC"},
    {u"in the Xbox Dashboard", u"in the save folder"},
    {u"Xbox 360 Controllers", u"controllers"},
    {u"Xbox 360 Controller", u"controller"},
    {u"Xbox 360-Konsole", u"PC"},
    {u"consola Xbox 360", u"PC"},
    {u"console Xbox 360", u"PC"},
    {u"Xbox 360-console", u"PC"},
    {u"Xbox 360-konsol", u"PC"},
    {u"Xbox Dashboard", u"PC"},
    {u"Xbox 360", u"PC"},
    {u"Xbox", u"PC"},
};
}  // namespace

// sub_8212ED40, once the header is found good: r4 = the table.
void BakuganTextTableHook(PPCRegister& r4) {
  uint8_t* base = rex::system::kernel_state()->memory()->virtual_membase();
  uint8_t* t = base + r4.u32;
  auto be = [](const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; };
  const uint32_t n = be(t + 0xC), offs = be(t + 0x10);
  if (n > 0x4000) return;
  int changed = 0;
  for (uint32_t i = 0; i < n; ++i) {
    uint8_t* s = base + uint32_t(r4.u32 + be(t + offs + i * 4));
    std::u16string w;
    for (uint8_t* p = s; (p[0] | p[1]) && w.size() < 4096; p += 2) w += char16_t(p[0] << 8 | p[1]);
    const size_t was = w.size();
    auto plain = [&w] { std::u16string x = w; for (char16_t& c : x) if (c == 0xA0 || c == 0x202F) c = u' '; return x; };   // French: "Xbox<no-break space>360"
    bool hit = false;
    for (const auto& [from, to] : kReplace)
      for (size_t at = plain().find(from); at != std::u16string::npos; at = plain().find(from, at)) {
        w.replace(at, std::u16string_view(from).size(), to);
        hit = true;
      }
    if (!hit || w.size() > was) continue;
    for (size_t k = 0; k <= was; ++k) {
      const char16_t c = k < w.size() ? w[k] : u'\0';
      s[k * 2] = uint8_t(c >> 8);
      s[k * 2 + 1] = uint8_t(c);
    }
    ++changed;
  }
  if (changed) REXLOG_INFO("[texts] {} of {} texts without console words", changed, n);
}
