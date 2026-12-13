#!/bin/sh
# layout_counts.sh <file.pbw> [...] -- run the plugin's own layout detector (src/pbwpatch.h, pbw::commonForm) on layout
# files and print, per file, its form, the index scan's candidate counts (selects, slots, panels) and the MINI form
# (mini=select/fixed/none). No second
# implementation: the harness is compiled from the plugin's header, so what it reports is what the HMI will do.
#
# Validate a layout set (e.g. an IDEmu cache) before relying on the detector's exclusivity for it:
#   tools/layout_counts.sh <cache>/006_017_006/.../ro/common/widget/generated/Spec_State_Merged.pbw \
#                          <cache>/006_006_006/.../ro/common/widget/generated/Spec_State_Merged.pbw \
#                          <cache>/1903/.../ro/common/widget/generated/Spec_State_Merged.pbw \
#                          <cache>/007_001_016/.../ro/common/widget/generated/Spec_State_Merged.pbw \
#                          <cache>/1703-490-1650HA_Build_79/.../ro/common/widget/generated/Spec_State_Merged.pbw
# A select-form file with slots > 0, or a reference/literal file with selects > 0, is refused by commonForm today
# (ambiguous); recording the counts per layout hash is how such a file would be caught before it reaches a car.
# The read buffer is the plugin's common-layout cap (2 MiB, src/cpm.cpp): a file at or over it prints "oversize".
set -u

if [ $# -eq 0 ]; then
    echo "usage: $0 <file.pbw> [...]" >&2
    exit 2
fi

CXX=${CXX:-}
if [ -z "$CXX" ]; then
    if command -v clang++ >/dev/null 2>&1; then CXX=clang++;
    elif command -v c++ >/dev/null 2>&1; then CXX=c++;
    else echo "layout_counts: no C++ compiler (clang++ or c++) found" >&2; exit 3; fi
fi

SRC=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)/src
TMP=$(mktemp -d) || exit 3
trap 'rm -rf "$TMP"' EXIT

cat > "$TMP/harness.cpp" <<'EOF'
#include <cstdio>
#include <cstring>
#include "pbwpatch.h"
static unsigned char b[1 << 21];
int main(int argc, char **argv) {
  for (int a = 1; a < argc; a++) {
    FILE *f = fopen(argv[a], "rb");
    if (!f) { printf("unreadable\n"); continue; }
    unsigned n = fread(b, 1, sizeof b, f);
    fclose(f);
    if (n == sizeof b) { printf("oversize\n"); continue; }  // at/over the plugin's cap: it would refuse the file too
    pbw::Slot sl;
    pbw::Form form = pbw::commonForm(b, n, sl);
    printf("%s selects=%u slots=%u panels=%u mini=%s\n", pbw::formName(form), sl.selects, sl.slots, sl.panels,
           pbw::miniFormName(pbw::miniForm(b, n)));
  }
  return 0;
}
EOF

"$CXX" -std=c++11 -I "$SRC" "$TMP/harness.cpp" -o "$TMP/counts" || exit 3

for f in "$@"; do
    size=$(wc -c < "$f" | tr -d ' ')
    if command -v shasum >/dev/null 2>&1; then sha=$(shasum -a 256 "$f" | cut -c1-16);
    else sha=$(sha256sum "$f" | cut -c1-16); fi
    printf '%s  %s bytes  %s  %s\n' "$sha" "$size" "$($TMP/counts "$f")" "$f"
done
