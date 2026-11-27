#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SPEC="$ROOT/packaging/rpm-install-gui.spec"
NAME="rpm-install-gui"
VERSION="$(awk '/^Version:/ {print $2; exit}' "$SPEC")"

if [[ -z "$VERSION" ]]; then
  echo "无法从 $SPEC 读取 Version" >&2
  exit 1
fi

if ! command -v rpmbuild >/dev/null 2>&1; then
  echo "未找到 rpmbuild，请先安装 rpm-build（sudo zypper in rpm-build）。" >&2
  exit 1
fi

WORK_TMP="$(mktemp -d)"
trap 'rm -rf "$WORK_TMP"' EXIT

TOPDIR="$WORK_TMP/rpmbuild"
STAGE_DIR="$WORK_TMP/${NAME}-${VERSION}"
mkdir -p "$TOPDIR"/{BUILD,BUILDROOT,RPMS,SOURCES,SPECS,SRPMS} "$STAGE_DIR"

tar -C "$ROOT" \
  --exclude='.git' \
  --exclude='build' \
  --exclude='build-*' \
  --exclude='dist' \
  --exclude='*.rpm' \
  --exclude='__pycache__' \
  --exclude='.pytest_cache' \
  -cf - . | tar -C "$STAGE_DIR" -xf -

tar -C "$WORK_TMP" -czf "$TOPDIR/SOURCES/${NAME}-${VERSION}.tar.gz" "${NAME}-${VERSION}"

rpmbuild --define "_topdir $TOPDIR" -bb "$SPEC"

mkdir -p "$ROOT/dist"
BUILT_RPM="$(find "$TOPDIR/RPMS" -type f -name "${NAME}-${VERSION}-*.rpm" | grep -v debug | head -n 1 || true)"
if [[ -z "$BUILT_RPM" || ! -f "$BUILT_RPM" ]]; then
  echo "未找到生成的 RPM 文件" >&2
  exit 1
fi

OUT_RPM="$ROOT/dist/$(basename "$BUILT_RPM")"
cp -f "$BUILT_RPM" "$OUT_RPM"

echo "构建成功：$OUT_RPM"
echo "--- RPM 文件清单 ---"
rpm -qp -l "$OUT_RPM"
echo "--- RPM 依赖 ---"
rpm -qp --requires "$OUT_RPM"
