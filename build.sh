#!/bin/bash
# Builds umac.bin for the Nokia 215 4G (UMS9117) on a Mac, with Homebrew LLVM.
# The sources are built inside an fpdoom tree in _build/ (not in git).
# Extra arguments go to make, e.g.  ./build.sh DISP_WIDTH=640 DISP_HEIGHT=480
set -euo pipefail
cd "$(dirname "$0")"

LLVM="${LLVM:-/opt/homebrew/opt/llvm/bin}"
FPDOOM_REPO=https://github.com/ilyakurdyukov/fpdoom
FPDOOM_COMMIT=0311a6d5166a94066463ce65bad0d214daa394ed

B=_build/fpdoom
if [ ! -d "$B" ]; then
  git clone "$FPDOOM_REPO" "$B"
  git -C "$B" checkout -q "$FPDOOM_COMMIT"
fi

APP=$B/umac
mkdir -p "$APP"
cp -R src/. "$APP/"
make -C "$APP" -f helper.make all patch prepare

# make does not see changed settings, so rebuild everything when they change
CONF="$*"
if [ "$(cat "$APP/.fp_conf" 2>/dev/null)" != "$CONF" ]; then
  rm -rf "$APP/obj"
  echo "$CONF" > "$APP/.fp_conf"
fi

make -C "$APP" T117=1 \
  CC="$LLVM/clang --target=armv7a-linux-androideabi21" \
  EXTRA_CFLAGS="-mno-movt -isystem $PWD/$APP/include" \
  OBJCOPY="$LLVM/llvm-objcopy" NM="$LLVM/llvm-nm" LD_EXTRA=-fuse-ld=lld \
  PACK_RELOC="python3 pack_reloc.py" "$@"
cp "$APP/umac.bin" .
ls -l umac.bin
