#!/bin/sh
# Builds Heavy Weight as a native PengVIn mod (Linux x86-64): build/pengvin/heavy-weight/, a package folder to copy into
# PengVIn's mods folder. Needs g++ (GCC 9 or newer) and Kerosene's sources beside this folder (for its addon header and
# the ViceHook SDK headers): git clone https://github.com/ACDevkit/Kerosene ../Kerosene, or set KSRC.
set -eu
cd "$(dirname "$0")"
KSRC="${KSRC:-../Kerosene}"
CXX="${CXX:-g++}"
if [ ! -f "$KSRC/include/kerosene_addon.h" ] || [ ! -f "$KSRC/sdk/vicehook/inc/natives.h" ]; then
    echo "Kerosene's sources were not found at $KSRC: git clone https://github.com/ACDevkit/Kerosene ../Kerosene (or set KSRC)" >&2
    exit 1
fi
OUT=build/pengvin/heavy-weight
mkdir -p "$OUT"
# -maccumulate-outgoing-args and the frame pointer: the game's Win64 functions are called through ms_abi pointers.
# -fno-gnu-unique: a GNU unique symbol would pin the library and share statics with other mods. The C++ runtime is linked
# in, so the mod does not depend on the libstdc++ of the system it runs on; only pengvin_mod_entry is exported.
"$CXX" -std=c++17 -O2 -g1 -shared -fPIC -fvisibility=hidden -fno-gnu-unique -fno-omit-frame-pointer -maccumulate-outgoing-args \
    -DPENGVIN_NATIVE=1 -D_GNU_SOURCE -Wall -Wno-unused-function -Wno-unknown-pragmas -Wno-class-memaccess \
    -Ipengvin/compat -Ipengvin -Ipengvin/include -I"$KSRC/include" -I"$KSRC/sdk/vicehook/inc" \
    heavy_weight.cpp -o "$OUT/libheavy_weight.so" \
    -static-libstdc++ -static-libgcc -Wl,--exclude-libs,ALL -Wl,-z,defs -Wl,-z,noexecstack -Wl,--version-script=pengvin/exports.map -lpthread
cp pengvin/mod.toml "$OUT/mod.toml"
cp pengvin/README.md "$OUT/README.md"
cp pengvin/icon.svg "$OUT/icon.svg"
rm -rf "$OUT/images"
mkdir -p "$OUT/images"
# The Mods page shows these beside the README, in file-name order.
cp screenshots/lucia-on-the-couch.jpg "$OUT/images/1-lucia-on-the-couch.jpg"
cp screenshots/jason.jpg "$OUT/images/2-jason.jpg"
cp screenshots/lucia-at-the-store.jpg "$OUT/images/3-lucia-at-the-store.jpg"
rm -rf "$OUT/settings"
cp -R settings "$OUT/settings"
echo "Built $OUT (copy the heavy-weight folder into PengVIn's mods folder)"
