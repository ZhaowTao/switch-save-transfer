#!/bin/bash
# 在 macOS arm64 上准备 libmtp 1.1.23 + 编译 Switch DBI MTP 工具
# 依赖：OpenMTP 已安装于 /Applications/OpenMTP.app，Xcode CLT (cc)
set -e
ROOT="${1:-/tmp/libmtp-bottle}"
BOTTLE="$ROOT/libmtp.tar.gz"
LIB="$ROOT/libmtp/1.1.23/lib"
INC="$ROOT/libmtp/1.1.23/include"
BIN="$ROOT/libmtp/1.1.23/bin"

mkdir -p "$ROOT"
if [ ! -f "$BOTTLE" ]; then
  curl -L --retry 3 -o "$BOTTLE" \
    "https://ghcr.io/v2/homebrew/core/libmtp/blobs/sha256:6bd6b1027d7491cce853f34578cfecad1645e95c5002619c51f28e261122b7ba"
fi
if [ ! -f "$LIB/libmtp.9.dylib" ]; then
  mkdir -p "$ROOT/libmtp"
  tar -xzf "$BOTTLE" -C "$ROOT/libmtp"
fi

# 修复 dylib 依赖：指向 OpenMTP 自带 libusb
OLD_USB=$(otool -L "$LIB/libmtp.9.dylib" | grep libusb | awk '{print $1}' | head -1)
if [ -n "$OLD_USB" ]; then
  install_name_tool -change "$OLD_USB" \
    "/Applications/OpenMTP.app/Contents/Resources/bin/arm64/libusb.dylib" "$LIB/libmtp.9.dylib"
fi
install_name_tool -id "@executable_path/../lib/libmtp.9.dylib" "$LIB/libmtp.9.dylib" || true

cd "$(dirname "$0")"
for f in mtp_gettree mtp_upload_tree mtp_pathput mtp_put mtp_delpath; do
  cc -I"$INC" -L"$LIB" "$f.c" -lmtp -o "$BIN/$f"
done
echo "READY $BIN"
echo "export DYLD_LIBRARY_PATH=$LIB"
