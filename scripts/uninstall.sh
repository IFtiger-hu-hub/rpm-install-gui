#!/usr/bin/env bash
set -euo pipefail

HOME_DIR="${HOME:?需要设置 HOME 环境变量}"
DATA_HOME="${XDG_DATA_HOME:-$HOME_DIR/.local/share}"
CONFIG_HOME="${XDG_CONFIG_HOME:-$HOME_DIR/.config}"

drop_mime_entries() {
  local file="$1"
  [[ -f "$file" ]] || return 0
  sed -i \
    -e '/^application\/x-rpm=rpm-install-gui\.desktop$/d' \
    -e '/^application\/x-redhat-package-manager=rpm-install-gui\.desktop$/d' \
    "$file"
}

drop_mime_entries "$CONFIG_HOME/mimeapps.list"
drop_mime_entries "$CONFIG_HOME/kde-mimeapps.list"

rm -f \
  "$HOME_DIR/.local/bin/rpm-install-gui" \
  "$DATA_HOME/applications/rpm-install-gui.desktop" \
  "$DATA_HOME/kio/servicemenus/rpm-install-gui.desktop" \
  "$DATA_HOME/icons/hicolor/scalable/apps/rpm-install-gui.svg"

rm -rf \
  "$HOME_DIR/.local/libexec/rpm-install-gui" \
  "$DATA_HOME/rpm-install-gui"

if [[ -f "/usr/share/polkit-1/actions/org.rpm-install-gui.policy" ]]; then
  echo "检测到系统 Polkit 策略文件 /usr/share/polkit-1/actions/org.rpm-install-gui.policy，如需移除请执行："
  echo "  sudo rm -f /usr/share/polkit-1/actions/org.rpm-install-gui.policy"
fi

if command -v update-desktop-database >/dev/null 2>&1; then
  update-desktop-database "$DATA_HOME/applications" >/dev/null 2>&1 || true
fi
if command -v timeout >/dev/null 2>&1 && command -v kbuildsycoca6 >/dev/null 2>&1; then
  timeout 20s kbuildsycoca6 --noincremental >/dev/null 2>&1 || true
fi

echo "已卸载 rpm-install-gui 及其双击/右键关联。"
