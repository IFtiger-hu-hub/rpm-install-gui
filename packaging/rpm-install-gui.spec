Name:           rpm-install-gui
Version:        0.4.1
Release:        1
Summary:        Graphical RPM package installer for openSUSE
License:        MIT
URL:            https://github.com/IFtiger-hu-hub/rpm-install-gui
Source0:        %{name}-%{version}.tar.gz

BuildRequires:  cmake >= 3.20
BuildRequires:  gcc-c++
BuildRequires:  ninja
BuildRequires:  cmake(Qt6Core)
BuildRequires:  cmake(Qt6Gui)
BuildRequires:  cmake(Qt6Widgets)
BuildRequires:  cmake(Qt6Test)

Requires:       rpm
Requires:       zypper
Requires:       /usr/bin/pkexec
Recommends:     xdg-utils

%description
A native C++20 + Qt6 Widgets graphical local RPM package installer for openSUSE
(KDE Plasma / XDG). Inspects package metadata and GPG signatures without root
privileges, asks for explicit confirmation on unsigned packages, and installs
via pkexec + a zero-Qt C++20 helper + zypper.

%prep
%autosetup

%build
cmake -B build -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=%{_prefix} \
    -DCMAKE_INSTALL_LIBEXECDIR=%{_libexecdir} \
    -DBUILD_TESTING=ON
cmake --build build

%check
QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure

%install
DESTDIR=%{buildroot} cmake --install build

install -d -m 755 %{buildroot}%{_datadir}/applications
install -d -m 755 %{buildroot}%{_datadir}/kio/servicemenus
install -d -m 755 %{buildroot}%{_datadir}/polkit-1/actions

sed -e 's|__BIN__|%{_bindir}/%{name}|g' \
    desktop/rpm-install-gui.desktop.in \
    > %{buildroot}%{_datadir}/applications/%{name}.desktop
chmod 644 %{buildroot}%{_datadir}/applications/%{name}.desktop

sed -e 's|__BIN__|%{_bindir}/%{name}|g' \
    desktop/rpm-install-gui-servicemenu.desktop.in \
    > %{buildroot}%{_datadir}/kio/servicemenus/%{name}.desktop
chmod 755 %{buildroot}%{_datadir}/kio/servicemenus/%{name}.desktop

sed -e 's|__HELPER__|%{_libexecdir}/%{name}/rpm-install-gui-helper|g' \
    desktop/org.rpm-install-gui.policy.in \
    > %{buildroot}%{_datadir}/polkit-1/actions/org.%{name}.policy
chmod 644 %{buildroot}%{_datadir}/polkit-1/actions/org.%{name}.policy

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
%{_libexecdir}/%{name}/rpm-install-gui-helper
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
* Sat Nov 28 2026 IFtiger-hu-hub <2212363803@qq.com> - 0.4.1-1
- Fix zypper prompt <description> parsing, prevent truncation in solver warning box, and wrap long solution labels.
* Sat Nov 28 2026 IFtiger-hu-hub <2212363803@qq.com> - 0.4.0-1
- Add interactive dependency conflict resolution dialog via PTY-bridged zypper XML prompts.
* Sat Nov 28 2026 IFtiger-hu-hub <2212363803@qq.com> - 0.3.0-1
- Rewrite in C++20 + Qt6 Widgets for minimal memory footprint and instant cold start.
* Sat Nov 28 2026 IFtiger-hu-hub <2212363803@qq.com> - 0.2.0-1
- Release 0.2.0: human-readable logs, monotonic progress, searchable tabs, app launcher, and RPM packaging.
