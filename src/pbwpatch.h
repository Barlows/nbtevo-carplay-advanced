// pbwpatch.h — "Full-screen CarPlay": the patch of the CarPlay layout, made on the head unit by the plugin.
// In the MINI iDrive 5 layout of HMI 006_017_006 (mini/id5/widget/generated/Spec_State_Merged.pbw), the width of the "Table" slot of state
// LT_State_CarPlay, where the CarPlay video goes, is the literal 844. It becomes "IsCarPlayFullscreen ? screenW - 112 : 844" (as in HMI
// 007_047_001), and the HMI gives the video 1180 px when CARPLAY_FULLSCREEN is coded. The file is protobuf: the operand is replaced and the
// length of every message that contains it is recomputed. No libc: memcpy only. Tested on the Mac against a reference implementation.
// BMW and the other brands use the HMI's common layout (see "BMW" below).
#pragma once

namespace pbw {

typedef unsigned char u8;
typedef unsigned u32;

// The operand "literal 844" with the context that identifies it: field 3 (operand) of vec3(844, defaultD, eParam_WidgetHeight).
// clang-format off
static const u8 kOld[] = { 0x1a, 0x0b, 0x12, 0x09, 0x0a, 0x07, 0x2a, 0x05, 0x1d, 0x00, 0x00, 0x53, 0x44,   // operand 844.0f
                           0x1a, 0x0a, 0x0a, 0x04, 0x08, 0x86, 0xb4, 0x01 };                             // next: ref defaultD (23046)
const u32 kOpOff = 2, kOpLen = 11;          // the field's value inside kOld
// sub(IsCarPlayFullscreen ? screenW - 112 : 844), name indices of 006_017_006
static const u8 kNew[] = {
  0x12,0x46,0x2a,0x44,0x08,0x12,0x10,0x0b,0x10,0x02,0x10,0x02,0x1a,0x09,0x0a,0x03,0x08,0xc3,0x11,0x12,0x02,0x20,0x00,0x1a,0x22,0x12,
  0x20,0x2a,0x1e,0x08,0x07,0x10,0x02,0x10,0x02,0x1a,0x09,0x0a,0x03,0x08,0x97,0x24,0x12,0x02,0x20,0x04,0x1a,0x0b,0x12,0x09,0x0a,0x07,
  0x2a,0x05,0x1d,0x00,0x00,0xe0,0x42,0x1a,0x0b,0x12,0x09,0x0a,0x07,0x2a,0x05,0x1d,0x00,0x00,0x53,0x44 };
// clang-format on

inline bool varint(const u8 *b, u32 n, u32 &i, u32 &v) {
  v = 0;
  for (u32 s = 0; i < n && s < 35; s += 7) {
    u8 c = b[i++];
    v |= (u32)(c & 0x7f) << s;
    if (!(c & 0x80))
      return true;
  }
  return false;
}
inline u32 putVarint(u8 *o, u32 v) {
  u32 k = 0;
  while (v >= 0x80) {
    o[k++] = (u8)(v | 0x80);
    v >>= 7;
  }
  o[k++] = (u8)v;
  return k;
}

// A value to replace: the one that takes exactly [t, t + ol) of the whole file becomes nw[0..nl).
struct Rep {
  u32 t, ol;
  const u8 *nw;
  u32 nl;
};
// Copies the message b[0..n), which starts at offset base of the file, to o, replacing the values r[0..rn) (they must not overlap) and
// fixing the lengths of the messages that contain them. Returns the size written, or 0 if the message does not decode.
inline u32 rewrite(const u8 *b, u32 n, u32 base, const Rep *r, u32 rn, u8 *o) {
  u32 i = 0, w = 0;
  while (i < n) {
    u32 f0 = i, tag, v;
    if (!varint(b, n, i, tag))
      return 0;
    switch (tag & 7) {
      case 0:
        if (!varint(b, n, i, v))
          return 0;
        break;
      case 1:
        i += 8;
        break;
      case 5:
        i += 4;
        break;
      case 2: {
        u32 len;
        if (!varint(b, n, i, len) || len > n - i)
          return 0;
        u32 s = i;
        i += len;
        const Rep *hit = 0;
        bool inside = false;
        for (u32 k = 0; k < rn; k++)
          if (r[k].t >= base + s && r[k].t + r[k].ol <= base + i) {  // a value to replace is inside this one
            inside = true;
            if (r[k].t == base + s && r[k].ol == len)
              hit = r + k;
          }
        if (inside) {
          u32 hdr = 0;
          u8 tmp[5];
          hdr = putVarint(tmp, tag);
          memcpy(o + w, tmp, hdr);
          w += hdr;
          if (hit) {
            w += putVarint(o + w, hit->nl);
            memcpy(o + w, hit->nw, hit->nl);
            w += hit->nl;
          } else {
            u8 *sub = o + w + 5;  // writes the content 5 bytes ahead and moves it after the length
            u32 sl = rewrite(b + s, len, base + s, r, rn, sub);
            if (!sl)
              return 0;
            u32 k = putVarint(tmp, sl);
            memcpy(o + w, tmp, k);
            for (u32 q = 0; q < sl; q++)
              o[w + k + q] = sub[q];
            w += k + sl;
          }
          continue;
        }
        break;
      }
      default:
        return 0;
    }
    if (i > n)
      return 0;
    memcpy(o + w, b + f0, i - f0);
    w += i - f0;
  }
  return w;
}
// One value: b[t, t + ol) -> nw[0..nl).
inline u32 rewriteAt(const u8 *b, u32 n, u32 t, u32 ol, const u8 *nw, u32 nl, u8 *o) {
  Rep r = { t, ol, nw, nl };
  return rewrite(b, n, 0, &r, 1, o);
}

// Finds the operand (exactly once); out needs n + 64 bytes. Returns the new size, 0 if it is not the expected layout (or already changed).
inline u32 patch(const u8 *b, u32 n, u8 *out) {
  u32 hit = 0, cnt = 0;
  for (u32 i = 0; i + sizeof kOld <= n; i++) {
    u32 k = 0;
    while (k < sizeof kOld && b[i + k] == kOld[k])
      k++;
    if (k == sizeof kOld) {
      hit = i + kOpOff;
      cnt++;
    }
  }
  if (cnt != 1)
    return 0;
  u32 r = rewriteAt(b, n, hit, kOpLen, kNew, sizeof kNew, out);
  return (r == n - kOpLen + sizeof kNew) ? r : 0;
}

// MINI iDrive 5 layout of HMI ID5_1703-490 Build 139: the names are in the file itself (strings, not indices), and CCarPlayActivity has
// no IsCarPlayFullscreen. The "Table" slot of LT_State_CarPlay is vec3(844, defaultD, eParam_WidgetHeight); with the option on the width
// becomes the literal 1328 (screenW 1440 - 2 * 56, the 1180 px of 007_047_001 at x 49), always: the file is only linked with the option on.
// Same size (a float in place), no length changes. Tested against the car's file.
// clang-format off
static const u8 kOld1703[] = {
  0x08,0x15,0x10,0x02,0x10,0x02,0x10,0x02,                                    // vec3(float, float, float)
  0x1a,0x0b,0x12,0x09,0x0a,0x07,0x2a,0x05,0x1d, 0x00,0x00,0x53,0x44,           // literal 844.0f
  0x1a,0x10,0x0a,0x0a,0x12,0x08,'d','e','f','a','u','l','t','D',0x12,0x02,0x20,0x04,
  0x1a,0x1b,0x0a,0x15,0x12,0x13,'e','P','a','r','a','m','_','W','i','d','g','e','t','H','e','i','g','h','t',0x12,0x02,0x20,0x01 };
const u32 kWidthOff1703 = 17;
static const u8 kWide1703[4] = { 0x00, 0x00, 0xa6, 0x44 };                    // 1328.0f

// The side panel ("Apple CarPlay / iPhone", widget ContentPreview of LT_State_CarPlay) sits at x = smallScreenW, inside the wide slot.
// 007 hides it in code when CARPLAY_FULLSCREEN is coded; this HMI has no such flag, so the layout moves it off the screen: the operand
// smallScreenW of its position vec3(smallScreenW, 0, contentPreviewMB) becomes the literal 2000 (the design screen is 1440 wide).
static const u8 kPanel1703[] = {
  0x08,0x15,0x10,0x02,0x10,0x02,0x10,0x02,                                    // vec3(float, float, float)
  0x1a,0x14,0x0a,0x0e,0x12,0x0c,'s','m','a','l','l','S','c','r','e','e','n','W',0x12,0x02,0x20,0x04,   // ref smallScreenW (constant)
  0x1a,0x0b,0x12,0x09,0x0a,0x07,0x2a,0x05,0x1d,0x00,0x00,0x00,0x00 };          // literal 0
const u32 kPanelOff1703 = 10, kPanelLen1703 = 20;                             // the operand's value
static const u8 kPanelNew1703[] = { 0x12,0x09,0x0a,0x07,0x2a,0x05,0x1d, 0x00,0x00,0xfa,0x44 };   // literal 2000.0f
// clang-format on

inline u32 findOnce(const u8 *b, u32 n, const u8 *p, u32 pn) {
  u32 hit = 0, cnt = 0;
  for (u32 i = 0; i + pn <= n; i++) {
    u32 k = 0;
    while (k < pn && b[i + k] == p[k])
      k++;
    if (k == pn) {
      hit = i;
      cnt++;
    }
  }
  return cnt == 1 ? hit + 1 : 0;  // position + 1, 0 = not exactly once
}
// The slot's position, vec3(55, 0, 0) before TabletCurrentContentOffset_Table: x 55 of 1440 is the 49 px margin on the screen.
// clang-format off
static const u8 kPos1703[] = {
  0x08,0x15,0x10,0x02,0x10,0x02,0x10,0x02,                                    // vec3(float, float, float)
  0x1a,0x0b,0x12,0x09,0x0a,0x07,0x2a,0x05,0x1d, 0x00,0x00,0x5c,0x42,           // literal 55.0f
  0x1a,0x0b,0x12,0x09,0x0a,0x07,0x2a,0x05,0x1d, 0x00,0x00,0x00,0x00,           // literal 0
  0x1a,0x0b,0x12,0x09,0x0a,0x07,0x2a,0x05,0x1d, 0x00,0x00,0x00,0x00,           // literal 0
  0x1a,0x28,0x0a,0x22,0x12,0x20,'T','a','b','l','e','t','C','u','r','r','e','n','t','C','o','n','t','e','n','t',
  'O','f','f','s','e','t','_','T','a','b','l','e' };
const u32 kPosOff1703 = 17;
static const u8 kFull1703[4] = { 0x00, 0x00, 0xb4, 0x44 };                    // 1440.0f: the whole design screen
// clang-format on

// out needs n + 64 bytes. Width (one byte) and the side panel's position; 0 if either place is not found exactly once.
// full (test switch mini_full_width): the slot 1440 wide at x 0, the whole 1280 px screen, instead of 1328 at x 55.
inline u32 patchFixed(const u8 *b, u32 n, u8 *out, bool full = false) {
  u32 w = findOnce(b, n, kOld1703, sizeof kOld1703), p = findOnce(b, n, kPanel1703, sizeof kPanel1703);
  u32 x = full ? findOnce(b, n, kPos1703, sizeof kPos1703) : 0;
  if (!w || !p || (full && !x))
    return 0;
  u32 r = rewriteAt(b, n, p - 1 + kPanelOff1703, kPanelLen1703, kPanelNew1703, sizeof kPanelNew1703, out);
  if (r != n - kPanelLen1703 + sizeof kPanelNew1703)
    return 0;
  u32 wo = w - 1 + kWidthOff1703;
  if (wo > p - 1)
    wo -= kPanelLen1703 - sizeof kPanelNew1703;  // the width comes after the panel?
  if (out[wo] != 0x00 || out[wo + 2] != 0x53 || out[wo + 3] != 0x44)
    return 0;
  memcpy(out + wo, full ? kFull1703 : kWide1703, 4);
  if (full) {
    u32 xo = x - 1 + kPosOff1703;
    if (xo > p - 1)
      xo -= kPanelLen1703 - sizeof kPanelNew1703;
    if (out[xo] != 0x00 || out[xo + 2] != 0x5c || out[xo + 3] != 0x42)
      return 0;
    out[xo] = out[xo + 1] = out[xo + 2] = out[xo + 3] = 0;
  }
  return r;
}

// The MINI layout's form, from the file: the 006 MINI slot (its width the literal 844 as an index-named operand, widened by
// patch() to a select) or the 1703 MINI slot (the same 844 as a named operand, widened in place by patchFixed()). The two patterns
// are in different encodings (indices vs strings), so a real file carries at most one; if both somehow appear, the named one wins.
enum MiniForm { kMiniNone, kMiniSelect, kMiniFixed };
inline const char *miniFormName(MiniForm f) {
  switch (f) {
    case kMiniSelect: return "select";
    case kMiniFixed: return "fixed";
    default: return "none";
  }
}
inline MiniForm miniForm(const u8 *b, u32 n) {
  if (findOnce(b, n, kOld1703, sizeof kOld1703) && findOnce(b, n, kPanel1703, sizeof kPanel1703))
    return kMiniFixed;
  if (findOnce(b, n, kOld, sizeof kOld))
    return kMiniSelect;
  return kMiniNone;
}
inline u32 applyMini(const u8 *b, u32 n, MiniForm f, u8 *out) {
  return f == kMiniFixed ? patchFixed(b, n, out) : f == kMiniSelect ? patch(b, n, out) : 0;
}

// ---- BMW ------------------------------------------------------------------------------------------------------------------------
// The brand packages of BMW (bmw/), BMW i (bmwi/) and Rolls-Royce (rr/) have no LT_State_CarPlay of their own for iDrive 5 (bmw/id5
// has no Spec_State_Merged.pbw at all; rr/id5 has one without it), so the HMI uses the state in its common layout,
// /opt/hmi/ID5/data/ro/common/widget/generated/Spec_State_Merged.pbw (HMI package). Its design screen is 1440 x 540 (common
// constregistry: screenW 1440, smallScreenW 900; the 10.25" 1440 x 540 screen 1:1, the 8.8" 1280 x 480 at 8/9). The CarPlay "Table"
// slot is at x 0, and the side panel (ContentPreview, 540 wide) at x smallScreenW, shown while the tablet is wider than
// smallScreenW. (A third constant group, the small screen, has screenW = smallScreenW = 972: no side panel there, and the changes
// below change nothing on it.)

// Advance over the top-level fields to the next field-1 (state) message: 1 = [s,e) is a state, 0 = clean end, -1 = malformed.
// Other well-formed fields (varint, fixed32/64, length-delimited) are skipped: a layout that carries one beside its states is
// still the layout it says it is, while a malformed field refuses the file outright.
inline int nextState(const u8 *b, u32 n, u32 &i, u32 &s, u32 &e) {
  while (i < n) {
    u32 tag, p = i;
    if (!varint(b, n, p, tag))
      return -1;
    switch (tag & 7) {
      case 2: {
        u32 len;
        if (!varint(b, n, p, len) || len > n - p)
          return -1;
        if (tag == 0x0a) {
          s = p;
          e = p + len;
          i = e;
          return 1;
        }
        i = p + len;
        break;
      }
      case 0: {
        u32 v;
        if (!varint(b, n, p, v))
          return -1;
        i = p;
        break;
      }
      case 1:
        if (p + 8 > n)
          return -1;
        i = p + 8;
        break;
      case 5:
        if (p + 4 > n)
          return -1;
        i = p + 4;
        break;
      default:
        return -1;
    }
  }
  return 0;
}
// The common LT_State_CarPlay state, by its header (field 1: the name): exactly one top-level state starts with hdr. Its message is
// b[s..e). Other top-level fields are skipped (nextState); a malformed one refuses the file.
inline bool stateRange(const u8 *b, u32 n, const u8 *hdr, u32 hn, u32 &s, u32 &e) {
  u32 i = 0, cnt = 0, s0, e0;
  int r;
  while ((r = nextState(b, n, i, s0, e0)) == 1) {
    u32 len = e0 - s0, k = 0;
    while (k < hn && k < len && b[s0 + k] == hdr[k])
      k++;
    if (k == hn) {
      s = s0;
      e = e0;
      cnt++;
    }
  }
  return r == 0 && cnt == 1;
}

// HMI 006_017_006: the common slot is already "vec3(IsCarPlayFullscreen ? screenW : smallScreenW, defaultD, eParam_WidgetHeight)"
// (as in 007_047_001), and the side panel is hidden with IsCarPlayFullscreen. The flag the plugin forces on (kFsCode in cpm.cpp) is
// all it takes: 1440 design units, the whole screen. Nothing is written; this only checks that the layout is that one (name indices
// of 006_017_006).
// clang-format off
static const u8 kState006[] = { 0x0a,0x04,0x08,0xa2,0xd9,0x01 };                 // LT_State_CarPlay (27810)
static const u8 kSlot006[] = {
  0x08,0x15,0x10,0x02,0x10,0x02,0x10,0x02,                                      // vec3(float, float, float)
  0x1a,0x2e,0x12,0x2c,0x2a,0x2a,0x08,0x12,0x10,0x0b,0x10,0x02,0x10,0x02,           //   select(bool, float, float)
  0x1a,0x09,0x0a,0x03,0x08,0xc3,0x11,0x12,0x02,0x20,0x00,                         //     IsCarPlayFullscreen (2243, own)
  0x1a,0x09,0x0a,0x03,0x08,0x97,0x24,0x12,0x02,0x20,0x04,                         //     screenW (4631, constant)
  0x1a,0x0a,0x0a,0x04,0x08,0x86,0xc4,0x01,0x12,0x02,0x20,0x04,                    //     smallScreenW (25094, constant)
  0x1a,0x0a,0x0a,0x04,0x08,0x86,0xb4,0x01,0x12,0x02,0x20,0x04,                    //   defaultD (23046, constant)
  0x1a,0x09,0x0a,0x03,0x08,0x81,0x22,0x12,0x02,0x20,0x01 };                      //   eParam_WidgetHeight (4353, own)
// clang-format on
inline bool hasFullscreen006(const u8 *b, u32 n) {
  u32 s, e;
  return stateRange(b, n, kState006, sizeof kState006, s, e) && findOnce(b + s, e - s, kSlot006, sizeof kSlot006);
}

// HMI ID5_1903-490-1837J Build 41 (issue #10, read from the car's backup): the names are strings (as in 1703), but LT_State_CarPlay is
// 006's: the slot is "vec3(IsCarPlayFullscreen ? screenW : smallScreenW, defaultD, eParam_WidgetHeight)" and the side panel's
// eParam_Visible has "!IsCarPlayFullscreen". As on 006 the flag the plugin forces on is all it takes; this only checks the slot.
// clang-format off
static const u8 kSlotNamed[] = {
  0x08,0x15,0x10,0x02,0x10,0x02,0x10,0x02,                                      // vec3(float, float, float)
  0x1a,0x50,0x12,0x4e,0x2a,0x4c,0x08,0x12,0x10,0x0b,0x10,0x02,0x10,0x02,           //   select(bool, float, float)
  0x1a,0x1b,0x0a,0x15,0x12,0x13,'I','s','C','a','r','P','l','a','y','F','u','l','l','s','c','r','e','e','n',0x12,0x02,0x20,0x00,
  0x1a,0x0f,0x0a,0x09,0x12,0x07,'s','c','r','e','e','n','W',0x12,0x02,0x20,0x04,
  0x1a,0x14,0x0a,0x0e,0x12,0x0c,'s','m','a','l','l','S','c','r','e','e','n','W',0x12,0x02,0x20,0x04,
  0x1a,0x10,0x0a,0x0a,0x12,0x08,'d','e','f','a','u','l','t','D',0x12,0x02,0x20,0x04,
  0x1a,0x1b,0x0a,0x15,0x12,0x13,'e','P','a','r','a','m','_','W','i','d','g','e','t','H','e','i','g','h','t',0x12,0x02,0x20,0x01 };
// clang-format on
inline bool hasFullscreenNamed(const u8 *b, u32 n) {
  // clang-format off
  static const u8 hdr[] = { 0x0a,0x12,0x12,0x10,'L','T','_','S','t','a','t','e','_','C','a','r','P','l','a','y' };   // LT_State_CarPlay
  // clang-format on
  u32 s, e;
  return stateRange(b, n, hdr, sizeof hdr, s, e) && findOnce(b + s, e - s, kSlotNamed, sizeof kSlotNamed);
}

enum Form { kFsNone, kFsSelect, kFsNamedFlag, kFsPlain1703, kFsRef, kFsLit };
inline const char *formName(Form f) {
  switch (f) {
    case kFsSelect: return "select";
    case kFsNamedFlag: return "namedflag";
    case kFsPlain1703: return "plain1703";
    case kFsRef: return "ref";
    case kFsLit: return "lit";
    default: return "none";
  }
}
// Where a slot and its side panel are, so the write needs no second scan.
struct Slot {
  u32 wvs, wvl;  // the width value: a reference's body, a literal's four bytes, or a named operand's value
  u32 pvs, pvl;  // the panel's x, a reference's body (or the named operand's value)
  // the index scan's candidate counts (for the log line: why a form was refused): found so far, panels only in the slot's state
  u32 selects, slots, panels;
};

// HMI ID5_1703-490 Build 139: names in strings, no IsCarPlayFullscreen. The slot is vec3(smallScreenW, defaultD,
// eParam_WidgetHeight) at x 0; its width becomes the constant screenW (1440: the whole screen; the 972 small screen keeps its
// width). The side panel is moved off the screen as on the MINI (kPanel1703: x smallScreenW -> 2000). Both places must be found
// exactly once inside LT_State_CarPlay.
// clang-format off
static const u8 kState1703[] = { 0x0a,0x12,0x12,0x10,'L','T','_','S','t','a','t','e','_','C','a','r','P','l','a','y' };
static const u8 kSlotCommon1703[] = {
  0x08,0x15,0x10,0x02,0x10,0x02,0x10,0x02,                                      // vec3(float, float, float)
  0x1a,0x14,0x0a,0x0e,0x12,0x0c,'s','m','a','l','l','S','c','r','e','e','n','W',0x12,0x02,0x20,0x04,   // ref smallScreenW (constant)
  0x1a,0x10,0x0a,0x0a,0x12,0x08,'d','e','f','a','u','l','t','D',0x12,0x02,0x20,0x04,
  0x1a,0x1b,0x0a,0x15,0x12,0x13,'e','P','a','r','a','m','_','W','i','d','g','e','t','H','e','i','g','h','t',0x12,0x02,0x20,0x01 };
const u32 kSlotOff1703 = 10, kSlotLen1703 = 20;                               // the width operand's value
static const u8 kScreenW1703[] = { 0x0a,0x09,0x12,0x07,'s','c','r','e','e','n','W',0x12,0x02,0x20,0x04 };   // ref screenW (constant)
// clang-format on
// The named slot's places in the file, without writing: LT_State_CarPlay with a unique slot and panel in it.
inline bool findPlain1703(const u8 *b, u32 n, Slot &sl) {
  u32 s, e;
  if (!stateRange(b, n, kState1703, sizeof kState1703, s, e))
    return false;
  u32 w = findOnce(b + s, e - s, kSlotCommon1703, sizeof kSlotCommon1703),
      p = findOnce(b + s, e - s, kPanel1703, sizeof kPanel1703);
  if (!w || !p)
    return false;
  sl.wvs = s + w - 1 + kSlotOff1703;
  sl.wvl = kSlotLen1703;
  sl.pvs = s + p - 1 + kPanelOff1703;
  sl.pvl = kPanelLen1703;
  return true;
}
// The named write for those places: width -> ref screenW, panel x -> literal 2000.0f. 0 if the file does not decode.
inline u32 applyReps1703(const u8 *b, u32 n, const Slot &sl, u8 *out) {
  Rep r[2] = { { sl.wvs, sl.wvl, kScreenW1703, sizeof kScreenW1703 },
               { sl.pvs, sl.pvl, kPanelNew1703, sizeof kPanelNew1703 } };
  u32 m = rewrite(b, n, 0, r, 2, out);
  return m == n - sl.wvl + sizeof kScreenW1703 - sl.pvl + sizeof kPanelNew1703 ? m : 0;
}
// out needs n + 64 bytes. Returns the new size (n - 14), 0 if it is not the expected layout (or already changed).
inline u32 patchCommon1703(const u8 *b, u32 n, u8 *out) {
  Slot sl;
  return findPlain1703(b, n, sl) ? applyReps1703(b, n, sl, out) : 0;
}

// HMI ID5_1703-490-1650HA Build 79 (BMW F22, head unit NBTevo_K17052I, issue #40): the common layout names everything by index, as
// 1607, but its CarPlay state has 1703 Build 139's shape: the slot is vec3(smallScreenW, defaultD, eParam_WidgetHeight) with the width a
// reference (no literal 900, no IsCarPlayFullscreen), and the side panel's position is vec3(smallScreenW, 0, contentPreviewMB). The
// indices differ from build to build, so the state is found by that shape, not by its header: exactly one slot in the whole file is a
// vec3(ref W [constant], ref [constant], ref [own]), and the state that holds it has exactly one position vec3(ref W, literal 0, ref).
// In Build 79 that is the state 26192 (W = 23606); the A4A state with the literal 819 slot is 26188 (21234 / 21238 on 1607). As on 1607
// the slot's width becomes the literal 1440.0 (the design screenW) and the panel's x the literal 2000.0 (off the screen); a layout
// already changed has a literal there and is refused. Named layouts (1703 Build 139) never match: their references are strings.
// clang-format off
static const u8 kVec3[] = { 0x08,0x15,0x10,0x02,0x10,0x02,0x10,0x02 };            // vec3(float, float, float)
static const u8 kLit1440[] = { 0x12,0x09,0x0a,0x07,0x2a,0x05,0x1d, 0x00,0x00,0xb4,0x44 };   // literal 1440.0f
static const u8 kWide1440[] = { 0x00,0x00,0xb4,0x44 };                                 // 1440.0f, the float alone
static const u8 kLitZero[] = { 0x1a,0x0b,0x12,0x09,0x0a,0x07,0x2a,0x05,0x1d, 0x00,0x00,0x00,0x00 };  // operand: literal 0
// clang-format on
// The operand at b[p] (field 3: 1a <len> 0a <len> 08 <index> 12 02 20 <kind>) as a reference by index: its index, kind and the value
// range [vs, vs + vl) inside the operand; next is the byte after it. False for any other operand (a literal, a string name, an expression).
inline bool refOperand(const u8 *b, u32 e, u32 p, u32 &idx, u32 &kind, u32 &vs, u32 &vl, u32 &next) {
  u32 i = p, tag, len;
  if (i >= e || !varint(b, e, i, tag) || tag != 0x1a || !varint(b, e, i, len) || len > e - i)
    return false;
  u32 ve = i + len, j = i, t, il;
  if (!varint(b, ve, j, t) || t != 0x0a || !varint(b, ve, j, il) || il > ve - j)
    return false;
  u32 ie = j + il;
  if (!varint(b, ie, j, t) || t != 0x08 || !varint(b, ie, j, idx) || j != ie)
    return false;
  if (ie + 4 != ve || b[ie] != 0x12 || b[ie + 1] != 0x02 || b[ie + 2] != 0x20)
    return false;
  kind = b[ie + 3];
  vs = i;
  vl = len;
  next = ve;
  return true;
}
inline bool sameBytes(const u8 *a, const u8 *b, u32 n) {
  for (u32 k = 0; k < n; k++)
    if (a[k] != b[k])
      return false;
  return true;
}
// The offset of pat in b[0..n), or n if absent. Anchoring the search on a pattern whose first byte is rare in a protobuf file
// (the 'L' of a name, say) makes the scan cheap; callers verify the bytes around the hit.
inline u32 findBytes(const u8 *b, u32 n, const u8 *pat, u32 pn) {
  if (pn > n)
    return n;
  for (u32 i = 0; i + pn <= n; i++)
    if (sameBytes(b + i, pat, pn))
      return i;
  return n;
}
// The CarPlay slot, found by shape. Precedence (commonForm): 006's exact state+slot pattern first; then, if the named layout's
// state header is present, the named forms by their patterns (the encoding is file-wide, so the index scan is skipped: its shapes
// cannot occur in a named file's string operands, and a byte-wise match there would be coincidence); then the index-named forms
// in one pass (exactly one of them, with its panel where one is written). The index-named forms:
//   select   vec3(IsCarPlayFullscreen ? screenW : smallScreenW, defaultD, own)  -> nothing to write, the flag code does it
//            (006, and 1807 / 1911 / 2103 / 2111 with their own indices)
//   ref      vec3(ref W [constant], ref [constant], ref own)                    -> 1703-490-1650HA Build 79
//   literal  vec3(non-zero literal, ref [constant], ref own)                    -> 1607-490 Build 153; the value is not checked
// The named layouts (LT_State_CarPlay with string references) are found by their byte patterns: hasFullscreenNamed (keyed on
// IsCarPlayFullscreen, nothing to write) or plain1703 (1703 Build 139's slot, patched); findPlain1703 gives applyForm its places.
// clang-format off
static const u8 kSelect3[] = { 0x08,0x12,0x10,0x0b,0x10,0x02,0x10,0x02 };         // select(bool, float, float)
static const u8 kLitHdr[] = { 0x1a,0x0b,0x12,0x09,0x0a,0x07,0x2a,0x05,0x1d };    // a literal operand; the four bytes after are the float
// clang-format on
// The operand at b[p] as "select(ref own, ref constant, ref constant)" (1a <len> 12 <len> 2a <len> select, three references,
// nothing else); next is the byte after it.
inline bool selectOperand(const u8 *b, u32 e, u32 p, u32 &next) {
  u32 i = p, t, len;
  if (i >= e || !varint(b, e, i, t) || t != 0x1a || !varint(b, e, i, len) || len > e - i)
    return false;
  u32 oe = i + len;
  if (!varint(b, oe, i, t) || t != 0x12 || !varint(b, oe, i, len) || i + len != oe)
    return false;
  if (!varint(b, oe, i, t) || t != 0x2a || !varint(b, oe, i, len) || i + len != oe)
    return false;
  if (i + sizeof kSelect3 > oe || !sameBytes(b + i, kSelect3, sizeof kSelect3))
    return false;
  u32 q = i + sizeof kSelect3, idx, kind, vs, vl;
  static const u32 kinds[3] = { 0, 4, 4 };
  for (int k = 0; k < 3; k++)
    if (!refOperand(b, oe, q, idx, kind, vs, vl, q) || kind != kinds[k])
      return false;
  if (q != oe)
    return false;
  next = oe;
  return true;
}

// The index-named slot: one pass over the file's states (repeated field 1). A select slot is the form when exactly one exists and
// no reference/literal slot does; a reference or literal slot must be unique and have exactly one side panel in its state (for a
// reference width the panel's x is the same reference).
inline Form findIndexForm(const u8 *b, u32 n, Slot &sl) {
  sl.selects = sl.slots = sl.panels = 0;
  u32 selects = 0, slots = 0, ss = 0, se = 0, w = 0, wvs = 0, wvl = 0, wlit = 0, wp = 0;
  Form form = kFsNone;
  u32 i = 0, s = 0, e = 0;
  int r;
  while ((r = nextState(b, n, i, s, e)) == 1) {
    for (u32 p = s; p + sizeof kVec3 <= e; p++) {
      if (!sameBytes(b + p, kVec3, sizeof kVec3))
        continue;
      u32 q = p + sizeof kVec3, i0, k0, v0, l0, i1, k1, v1, l1, i2, k2, v2, l2;
      if (selectOperand(b, e, q, q) && refOperand(b, e, q, i1, k1, v1, l1, q) && k1 == 4 &&
          refOperand(b, e, q, i2, k2, v2, l2, q) && k2 == 1) {
        selects++;
        sl.selects = selects;
      } else if (refOperand(b, e, q, i0, k0, v0, l0, q) && k0 == 4 && refOperand(b, e, q, i1, k1, v1, l1, q) && k1 == 4 &&
                 refOperand(b, e, q, i2, k2, v2, l2, q) && k2 == 1) {
        slots++;
        sl.slots = slots;
        form = kFsRef;
        ss = s;
        se = e;
        w = i0;
        wvs = v0;
        wvl = l0;
        wlit = 0;
        wp = p;
      } else if (q + sizeof kLitHdr + 4 <= e && sameBytes(b + q, kLitHdr, sizeof kLitHdr) &&  // a literal width, not 0.0f
                 (b[q + sizeof kLitHdr] | b[q + sizeof kLitHdr + 1] | b[q + sizeof kLitHdr + 2] | b[q + sizeof kLitHdr + 3]) &&
                 refOperand(b, e, q + sizeof kLitHdr + 4, i1, k1, v1, l1, q) && k1 == 4 &&
                 refOperand(b, e, q, i2, k2, v2, l2, q) && k2 == 1) {
        slots++;
        sl.slots = slots;
        form = kFsLit;
        ss = s;
        se = e;
        w = 0;
        wvs = p + sizeof kVec3 + sizeof kLitHdr;
        wvl = 4;
        wlit = 1;
        wp = p;
      }
      if (selects > 1 || slots > 1 || (selects && slots))  // ambiguous: refused however the rest of the file looks
        return kFsNone;
    }
  }
  if (r < 0)  // a malformed top-level field: refused, however good the slots found so far look
    return kFsNone;
  if (selects == 1 && slots == 0)
    return kFsSelect;
  if (selects != 0 || slots != 1)
    return kFsNone;
  u32 panels = 0, pvs = 0, pvl = 0, pp = 0;
  for (u32 p = ss; p + sizeof kVec3 <= se; p++) {
    if (!sameBytes(b + p, kVec3, sizeof kVec3))
      continue;
    u32 q = p + sizeof kVec3, i0, k0, v0, l0, i2, k2, v2, l2;
    if (!refOperand(b, se, q, i0, k0, v0, l0, q) || k0 != 4 || (!wlit && i0 != w))
      continue;
    if (q + sizeof kLitZero > se || !sameBytes(b + q, kLitZero, sizeof kLitZero) ||
        !refOperand(b, se, q + sizeof kLitZero, i2, k2, v2, l2, q) || k2 != 4)
      continue;
    panels++;
    sl.panels = panels;
    pvs = v0;
    pvl = l0;
    pp = p;
  }
  if (panels != 1 || (wlit && pp < wp))
    return kFsNone;
  sl.wvs = wvs;
  sl.wvl = wvl;
  sl.pvs = pvs;
  sl.pvl = pvl;
  return form;
}
inline bool hasFullscreenIndexed(const u8 *b, u32 n) {
  Slot sl;
  return findIndexForm(b, n, sl) == kFsSelect;
}
// The write for the reference and literal forms: the width becomes the literal 1440.0f, the panel's x the literal 2000.0f.
// out needs n + 64 bytes. 0 if the form is not one of those or the file does not decode.
inline u32 applyForm(const u8 *b, u32 n, const Slot &sl, Form f, u8 *out) {
  if (f == kFsPlain1703)
    return applyReps1703(b, n, sl, out);
  if (f == kFsLit) {  // a fixed32 cannot go through rewrite(): it is written after the panel's rewrite, which comes after it
    Rep r = { sl.pvs, sl.pvl, kPanelNew1703, sizeof kPanelNew1703 };
    u32 m = rewrite(b, n, 0, &r, 1, out);
    if (m != n - sl.pvl + sizeof kPanelNew1703)
      return 0;
    memcpy(out + sl.wvs, kWide1440, 4);
    return m;
  }
  if (f == kFsRef) {
    Rep r[2] = { { sl.wvs, sl.wvl, kLit1440, sizeof kLit1440 }, { sl.pvs, sl.pvl, kPanelNew1703, sizeof kPanelNew1703 } };
    u32 m = rewrite(b, n, 0, r, 2, out);
    return m == n - sl.wvl + sizeof kLit1440 - sl.pvl + sizeof kPanelNew1703 ? m : 0;
  }
  return 0;
}
// The reference or literal slot alone (the tests and any caller that wants only that).
inline u32 patchCommonShape(const u8 *b, u32 n, u8 *out) {
  Slot sl;
  Form f = findIndexForm(b, n, sl);
  return f == kFsRef || f == kFsLit ? applyForm(b, n, sl, f, out) : 0;
}
// Which form the common (BMW) layout has, independent of the HMI build. Precedence: the exact 006 pattern (its state and slot,
// named by index) first; then, if the named layouts' state header is present, the named forms (the index scan is skipped: a named
// file has no index operands, and on the largest layouts that scan is the expensive one); then the index-named forms by shape
// (exactly one, with its panel). A file with two candidate slots is kFsNone. Slot is set for the three patchable forms, and the
// counts are the index scan's (0 for a named file, which has no index candidates).
inline Form commonForm(const u8 *b, u32 n, Slot &sl) {
  sl.selects = sl.slots = sl.panels = 0;
  if (hasFullscreen006(b, n)) {
    sl.selects = 1;  // the exact pattern counts as the one select slot; the index scan did not run
    return kFsSelect;
  }
  u32 namedAt = findBytes(b, n, kState1703 + 4, sizeof kState1703 - 4);  // "LT_State_CarPlay", anchored on its first byte
  if (namedAt != n && namedAt >= 4 && sameBytes(b + namedAt - 4, kState1703, 4)) {  // a named layout: its forms only
    if (hasFullscreenNamed(b, n))
      return kFsNamedFlag;
    if (findPlain1703(b, n, sl))
      return kFsPlain1703;
    return kFsNone;
  }
  return findIndexForm(b, n, sl);
}

// HMI ID5_1703-490-1650HA Build 79 (BMW F22, head unit NBTevo_K17052I, issue #40): the common layout names everything by index, as
// 1607, but its CarPlay state has 1703 Build 139's shape: the slot is vec3(smallScreenW, defaultD, eParam_WidgetHeight) with the width a
// reference (no literal 900, no IsCarPlayFullscreen), and the side panel's position is vec3(smallScreenW, 0, contentPreviewMB). The
// indices differ from build to build, so the state is found by that shape, not by its header: exactly one slot in the whole file is a
// vec3(ref W [constant], ref [constant], ref [own]), and the state that holds it has exactly one position vec3(ref W, literal 0, ref).
// In Build 79 that is the state 26192 (W = 23606); the A4A state with the literal 819 slot is 26188 (21234 / 21238 on 1607). As on 1607
// the slot's width becomes the literal 1440.0 (the design screenW) and the panel's x the literal 2000.0 (off the screen); a layout
// already changed has a literal there and is refused. Named layouts (1703 Build 139) never match: their references are strings.
// (kVec3, kLit1440, kLitZero, refOperand and sameBytes are above, shared with the shape matcher)
// out needs n + 64 bytes. Returns the new size (n + 2 in Build 79), 0 if it is not the expected layout (or already changed).
inline u32 patchCommonRef(const u8 *b, u32 n, u8 *out) {
  u32 slots = 0, ss = 0, se = 0, w = 0, wvs = 0, wvl = 0;
  for (u32 i = 0; i < n;) {  // the file: a list of field-1 messages (the states)
    u32 tag, len;
    if (!varint(b, n, i, tag) || tag != 0x0a || !varint(b, n, i, len) || len > n - i)
      return 0;
    u32 s = i, e = i + len;
    i = e;
    for (u32 p = s; p + sizeof kVec3 <= e; p++) {
      if (!sameBytes(b + p, kVec3, sizeof kVec3))
        continue;
      u32 q = p + sizeof kVec3, i0, k0, v0, l0, i1, k1, v1, l1, i2, k2, v2, l2;
      if (refOperand(b, e, q, i0, k0, v0, l0, q) && k0 == 4 && refOperand(b, e, q, i1, k1, v1, l1, q) && k1 == 4 &&
          refOperand(b, e, q, i2, k2, v2, l2, q) && k2 == 1) {
        slots++;
        ss = s;
        se = e;
        w = i0;
        wvs = v0;
        wvl = l0;
      }
    }
  }
  if (slots != 1)
    return 0;
  u32 panels = 0, pvs = 0, pvl = 0;
  for (u32 p = ss; p + sizeof kVec3 <= se; p++) {
    if (!sameBytes(b + p, kVec3, sizeof kVec3))
      continue;
    u32 q = p + sizeof kVec3, i0, k0, v0, l0, i2, k2, v2, l2;
    if (refOperand(b, se, q, i0, k0, v0, l0, q) && i0 == w && k0 == 4 && q + sizeof kLitZero <= se &&
        sameBytes(b + q, kLitZero, sizeof kLitZero) && refOperand(b, se, q + sizeof kLitZero, i2, k2, v2, l2, q)) {
      panels++;
      pvs = v0;
      pvl = l0;
    }
  }
  if (panels != 1)
    return 0;
  Rep r[2] = { { wvs, wvl, kLit1440, sizeof kLit1440 }, { pvs, pvl, kPanelNew1703, sizeof kPanelNew1703 } };
  u32 m = rewrite(b, n, 0, r, 2, out);
  return m == n - wvl + sizeof kLit1440 - pvl + sizeof kPanelNew1703 ? m : 0;
}

}  // namespace pbw
