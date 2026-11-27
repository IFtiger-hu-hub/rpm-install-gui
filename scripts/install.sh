#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
HOME_DIR="${HOME:?需要设置 HOME 环境变量}"
DATA_HOME="${XDG_DATA_HOME:-$HOME_DIR/.local/share}"
CONFIG_HOME="${XDG_CONFIG_HOME:-$HOME_DIR/.config}"
BIN_DIR="$HOME_DIR/.local/bin"
APP_HOME="$DATA_HOME/rpm-install-gui"
LAUNCHER="$BIN_DIR/rpm-install-gui"
ICON_DIR="$DATA_HOME/icons/hicolor/scalable/apps"
PYTHON_BIN="/usr/bin/python3"

WITH_POLKIT=0
for arg in "$@"; do
  case "$arg" in
    --with-polkit)
      WITH_POLKIT=1
      ;;
    -h|--help)
      cat << 'USAGE'
用法: ./scripts/install.sh [--with-polkit]

选项:
  --with-polkit   可选，通过 sudo 安装 Polkit 策略文件到 /usr/share/polkit-1/actions/
                  以定制系统密码弹窗的中文提示文案。默认仅用户态安装，无需 root。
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

if [[ ! -x "$PYTHON_BIN" ]]; then
  PYTHON_BIN="$(command -v python3)"
fi

if ! "$PYTHON_BIN" -c "import PyQt6" >/dev/null 2>&1; then
  echo "错误：当前 Python 环境缺少 PyQt6，请先安装 python3-PyQt6。" >&2
  exit 1
fi

mkdir -p \
  "$BIN_DIR" \
  "$APP_HOME" \
  "$ICON_DIR" \
  "$DATA_HOME/applications" \
  "$DATA_HOME/kio/servicemenus" \
  "$CONFIG_HOME"

rm -rf "$APP_HOME/src"
cp -a "$ROOT/src" "$APP_HOME/src"
HELPER_PATH="$APP_HOME/src/rpm_install_gui/core/helper.py"
chmod 755 "$HELPER_PATH"

install -m 644 "$ROOT/assets/rpm-install-gui.svg" "$ICON_DIR/rpm-install-gui.svg"

cat > "$LAUNCHER" << EOF
#!/usr/bin/env bash
set -euo pipefail
export PYTHONPATH="${APP_HOME}/src\${PYTHONPATH:+:\$PYTHONPATH}"
exec "${PYTHON_BIN}" -m rpm_install_gui.main "\$@"
EOF
chmod 755 "$LAUNCHER"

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
安装完成：
  启动命令：$LAUNCHER
  应用图标：$ICON_DIR/rpm-install-gui.svg
  应用入口：$DATA_HOME/applications/rpm-install-gui.desktop
  右键菜单：$DATA_HOME/kio/servicemenus/rpm-install-gui.desktop

现在可以在文件管理器中双击 .rpm 文件（或右键选择「使用 RPM 软件包安装器安装」）启动图形安装器。
MSG
