Name:           rpm-install-gui
Version:        0.2.0
Release:        1
Summary:        Graphical RPM package installer for openSUSE
License:        MIT
URL:            https://github.com/IFtiger-hu-hub/rpm-install-gui
Source0:        %{name}-%{version}.tar.gz
BuildArch:      noarch

BuildRequires:  python3 >= 3.11
Requires:       python3 >= 3.11
Requires:       python3-PyQt6
Requires:       rpm
Requires:       zypper
Requires:       /usr/bin/pkexec
Recommends:     xdg-utils

%description
A graphical local RPM package installer for openSUSE (KDE Plasma / XDG).
Inspects package metadata and GPG signatures without root privileges, asks for
explicit confirmation on unsigned packages, and installs via pkexec + zypper.

%prep
%autosetup

%build
# Pure Python + PyQt6 application; bytecode compiled during %%install.

%install
PYTHON_SITELIB="$(/usr/bin/python3 -c 'import sysconfig; print(sysconfig.get_path("purelib"))')"

install -d -m 755 %{buildroot}%{_bindir}
install -d -m 755 %{buildroot}%{_libexecdir}/%{name}
install -d -m 755 %{buildroot}${PYTHON_SITELIB}
install -d -m 755 %{buildroot}%{_datadir}/applications
install -d -m 755 %{buildroot}%{_datadir}/kio/servicemenus
install -d -m 755 %{buildroot}%{_datadir}/polkit-1/actions
install -d -m 755 %{buildroot}%{_datadir}/icons/hicolor/scalable/apps

cp -a src/rpm_install_gui %{buildroot}${PYTHON_SITELIB}/rpm_install_gui
install -m 755 src/rpm_install_gui/core/helper.py %{buildroot}%{_libexecdir}/%{name}/helper.py
/usr/bin/python3 -m compileall -q %{buildroot}${PYTHON_SITELIB}/rpm_install_gui

cat > %{buildroot}%{_bindir}/%{name} << 'EOF'
#!/usr/bin/python3
import sys
from rpm_install_gui.main import main

if __name__ == "__main__":
    raise SystemExit(main())
EOF
chmod 755 %{buildroot}%{_bindir}/%{name}

sed -e 's|__BIN__|%{_bindir}/%{name}|g' \
    desktop/rpm-install-gui.desktop.in \
    > %{buildroot}%{_datadir}/applications/%{name}.desktop
chmod 644 %{buildroot}%{_datadir}/applications/%{name}.desktop

sed -e 's|__BIN__|%{_bindir}/%{name}|g' \
    desktop/rpm-install-gui-servicemenu.desktop.in \
    > %{buildroot}%{_datadir}/kio/servicemenus/%{name}.desktop
chmod 755 %{buildroot}%{_datadir}/kio/servicemenus/%{name}.desktop

sed -e 's|__HELPER__|%{_libexecdir}/%{name}/helper.py|g' \
    desktop/org.rpm-install-gui.policy.in \
    > %{buildroot}%{_datadir}/polkit-1/actions/org.%{name}.policy
chmod 644 %{buildroot}%{_datadir}/polkit-1/actions/org.%{name}.policy

install -m 644 assets/rpm-install-gui.svg \
    %{buildroot}%{_datadir}/icons/hicolor/scalable/apps/%{name}.svg

%post
if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database -q %{_datadir}/applications || :
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    gtk-update-icon-cache -q -t -f %{_datadir}/icons/hicolor || :
fi

%postun
if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database -q %{_datadir}/applications || :
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    gtk-update-icon-cache -q -t -f %{_datadir}/icons/hicolor || :
fi

%files
%license LICENSE
%doc README.md CHANGELOG.md
%{_bindir}/%{name}
%dir %{_libexecdir}/%{name}
%{_libexecdir}/%{name}/helper.py
%{python3_sitelib}/rpm_install_gui
%{_datadir}/applications/%{name}.desktop
%dir %{_datadir}/kio
%dir %{_datadir}/kio/servicemenus
%{_datadir}/kio/servicemenus/%{name}.desktop
%dir %{_datadir}/polkit-1
%dir %{_datadir}/polkit-1/actions
%{_datadir}/polkit-1/actions/org.%{name}.policy
%dir %{_datadir}/icons/hicolor
%dir %{_datadir}/icons/hicolor/scalable
%dir %{_datadir}/icons/hicolor/scalable/apps
%{_datadir}/icons/hicolor/scalable/apps/%{name}.svg

%changelog
* Sat Nov 28 2026 IFtiger-hu-hub <2212363803@qq.com> - 0.2.0-1
- Release 0.2.0: human-readable logs, monotonic progress, searchable tabs, app launcher, and RPM packaging.
