#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
HOME_DIR="${HOME:?需要设置 HOME 环境变量}"
DATA_HOME="${XDG_DATA_HOME:-$HOME_DIR/.local/share}"
CONFIG_HOME="${XDG_CONFIG_HOME:-$HOME_DIR/.config}"
LOCAL_PREFIX="$HOME_DIR/.local"
BIN_DIR="$LOCAL_PREFIX/bin"
LIBEXEC_DIR="$LOCAL_PREFIX/libexec/rpm-install-gui"
LAUNCHER="$BIN_DIR/rpm-install-gui"
HELPER_PATH="$LIBEXEC_DIR/rpm-install-gui-helper"
ICON_DIR="$DATA_HOME/icons/hicolor/scalable/apps"

WITH_POLKIT=0
FORCE=0
for arg in "$@"; do
  case "$arg" in
    --with-polkit)
      WITH_POLKIT=1
      ;;
    --force)
      FORCE=1
      ;;
    -h|--help)
      cat << 'USAGE'
用法: ./scripts/install.sh [--with-polkit] [--force]

选项:
  --with-polkit   可选，通过 sudo 安装 Polkit 策略文件到 /usr/share/polkit-1/actions/
                  以定制系统密码弹窗的中文提示文案。默认仅用户态编译安装，无需 root。
  --force         即使检测到系统已安装 rpm-install-gui RPM 包，也强制安装用户态副本。
USAGE
      exit 0
      ;;
    *)
      echo "未知参数：$arg" >&2
      exit 1
      ;;
  esac
done

if [[ "$(id -u)" -eq 0 ]]; then
  echo "请使用普通用户运行此安装脚本，不要直接用 root 执行。" >&2
  exit 1
fi

if [[ "$FORCE" -eq 0 ]] && command -v rpm >/dev/null 2>&1 && rpm -q rpm-install-gui >/dev/null 2>&1; then
  cat << 'WARN'
检测到系统已通过 RPM 包安装了 rpm-install-gui（位于 /usr/bin 与 /usr/libexec）。
为避免 ~/.local 副本覆盖系统入口并触发 SELinux 拒绝 pkexec 执行，已跳过用户态安装。
如需更新系统版，请运行：./scripts/build-rpm.sh && sudo zypper in ./dist/rpm-install-gui-*.rpm
如确需用户态覆盖安装，请加 --force 参数。
WARN
  exit 0
fi

if [[ -r /sys/fs/selinux/enforce ]] && [[ "$(cat /sys/fs/selinux/enforce 2>/dev/null || echo 0)" == "1" ]]; then
  echo "提示：检测到系统处于 SELinux enforcing 模式，pkexec 可能会拒绝执行 ~/.local/libexec 下的提权程序。" >&2
  echo "      推荐使用 RPM 包安装：./scripts/build-rpm.sh && sudo zypper in ./dist/rpm-install-gui-*.rpm" >&2
fi

for tool in cmake g++; do
  if ! command -v "$tool" >/dev/null 2>&1; then
    echo "错误：未找到 $tool，请先安装 cmake、gcc-c++、ninja 与 qt6-base-devel。" >&2
    exit 1
  fi
done

BUILD_TMP="$(mktemp -d)"
trap 'rm -rf "$BUILD_TMP"' EXIT

GEN_ARGS=()
if command -v ninja >/dev/null 2>&1; then
  GEN_ARGS=(-G Ninja)
fi

cmake -S "$ROOT" -B "$BUILD_TMP" "${GEN_ARGS[@]}" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX="$LOCAL_PREFIX" \
  -DCMAKE_INSTALL_LIBEXECDIR="$LOCAL_PREFIX/libexec" \
  -DBUILD_TESTING=OFF

cmake --build "$BUILD_TMP"

# Remove obsolete Python-era local copy if present.
rm -rf "$DATA_HOME/rpm-install-gui"

mkdir -p \
  "$BIN_DIR" \
  "$LIBEXEC_DIR" \
  "$ICON_DIR" \
  "$DATA_HOME/applications" \
  "$DATA_HOME/kio/servicemenus" \
  "$CONFIG_HOME"

cmake --install "$BUILD_TMP"
chmod 755 "$LAUNCHER" "$HELPER_PATH"

render_template() {
  local src_file="$1"
  local dst_file="$2"
  sed \
    -e "s|__BIN__|${LAUNCHER}|g" \
    -e "s|__HELPER__|${HELPER_PATH}|g" \
    "$src_file" > "$dst_file"
}

render_template "$ROOT/desktop/rpm-install-gui.desktop.in" \
  "$DATA_HOME/applications/rpm-install-gui.desktop"
render_template "$ROOT/desktop/rpm-install-gui-servicemenu.desktop.in" \
  "$DATA_HOME/kio/servicemenus/rpm-install-gui.desktop"
chmod 644 "$DATA_HOME/applications/rpm-install-gui.desktop"
chmod 755 "$DATA_HOME/kio/servicemenus/rpm-install-gui.desktop"

set_mime_default() {
  local file="$1"
  local mime="$2"
  local desktop="$3"
  touch "$file"
  if grep -q "^${mime}=" "$file"; then
    sed -i "s|^${mime}=.*|${mime}=${desktop}|" "$file"
  elif grep -q '^\[Default Applications\]' "$file"; then
    sed -i "/^\[Default Applications\]/a ${mime}=${desktop}" "$file"
  else
    printf '\n[Default Applications]\n%s=%s\n' "$mime" "$desktop" >> "$file"
  fi
}

if command -v xdg-mime >/dev/null 2>&1; then
  xdg-mime default rpm-install-gui.desktop application/x-rpm >/dev/null 2>&1 || true
  xdg-mime default rpm-install-gui.desktop application/x-redhat-package-manager >/dev/null 2>&1 || true
fi

for mime_file in "$CONFIG_HOME/mimeapps.list" "$CONFIG_HOME/kde-mimeapps.list"; do
  set_mime_default "$mime_file" "application/x-rpm" "rpm-install-gui.desktop"
  set_mime_default "$mime_file" "application/x-redhat-package-manager" "rpm-install-gui.desktop"
done

if [[ "$WITH_POLKIT" -eq 1 ]]; then
  POLICY_TMP="$(mktemp)"
  render_template "$ROOT/desktop/org.rpm-install-gui.policy.in" "$POLICY_TMP"
  sudo install -m 644 "$POLICY_TMP" "/usr/share/polkit-1/actions/org.rpm-install-gui.policy"
  rm -f "$POLICY_TMP"
fi

if command -v gtk-update-icon-cache >/dev/null 2>&1; then
  gtk-update-icon-cache -f -t "$DATA_HOME/icons/hicolor" >/dev/null 2>&1 || true
fi
if command -v update-desktop-database >/dev/null 2>&1; then
  update-desktop-database "$DATA_HOME/applications" >/dev/null 2>&1 || true
fi
if command -v timeout >/dev/null 2>&1 && command -v kbuildsycoca6 >/dev/null 2>&1; then
  timeout 20s kbuildsycoca6 --noincremental >/dev/null 2>&1 || true
fi

cat << MSG
编译并安装完成（C++20 + Qt6 Widgets）：
  主程序：  $LAUNCHER
  辅助程序：$HELPER_PATH
  应用图标：$ICON_DIR/rpm-install-gui.svg
  应用入口：$DATA_HOME/applications/rpm-install-gui.desktop
  右键菜单：$DATA_HOME/kio/servicemenus/rpm-install-gui.desktop

现在可以在文件管理器中双击 .rpm 文件（或右键选择「使用 RPM 软件包安装器安装」）启动图形安装器。
MSG
