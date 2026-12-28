%global debug_package %{nil}
%global _binary_payload w9.xzdio
%undefine _include_minidebuginfo
%undefine _include_gdb_index
%global _find_debuginfo_dwz_opts %{nil}

Name:           nola
Version:        1.9.0
Release:        1%{?dist}
Summary:        Native Qt6 (C++/QML) messaging client for Zalo on Linux
License:        MIT AND BSD-3-Clause AND BSD-2-Clause AND Apache-2.0 AND OFL-1.1 AND LGPL-2.1-or-later AND LGPL-3.0-only AND Unicode-3.0
Source0:        %{name}-%{version}.tar.gz

%global __provides_exclude_from ^%{_libdir}/%{name}/(qt6)/.*$
%global __requires_exclude_from ^%{_libdir}/%{name}/(qt6)/.*$
%global __requires_exclude ^libQt6.*$|^libicu.*$

BuildRequires:  cmake >= 3.22
BuildRequires:  gcc-c++
BuildRequires:  ninja-build
BuildRequires:  pkgconf-pkg-config
BuildRequires:  openh264-devel
BuildRequires:  zlib-devel
BuildRequires:  openssl-devel
BuildRequires:  xz-devel
BuildRequires:  libzstd-devel
BuildRequires:  libsodium-devel
BuildRequires:  desktop-file-utils

Requires:       mesa-libGL
Requires:       mesa-libEGL
Requires:       fontconfig
Requires:       freetype
Requires:       dbus-libs
Requires:       libxkbcommon
Requires:       libxkbcommon-x11
Requires:       libwayland-client
Requires:       libwayland-cursor
Requires:       libwayland-egl
Requires:       openssl-libs
Requires:       libcurl.so.4()(64bit)
Requires:       xz-libs
Requires:       zlib
Requires:       libzstd
Requires:       libsodium
Requires:       libbrotli
Requires:       libdrm
Requires:       libicu
Requires:       pulseaudio-libs
Requires:       libXext
Requires:       libXrandr
Requires:       krb5-libs
Recommends:     openh264

%description
Nola is an unofficial open-source, high-performance native messaging client
for Zalo on Linux built with Qt6 (C++ and QML). It supports Wayland
and Xorg seamlessly, integrates with GTK and Qt desktop environments, and
includes native cryptographic verification for E2EE message synchronization.

%prep
%setup -q

%build
%ifarch aarch64
export CFLAGS="$(echo %{build_cflags} | sed 's/-g[a-z0-9=-]*//g')"
export CXXFLAGS="$(echo %{build_cxxflags} | sed 's/-g[a-z0-9=-]*//g') -g0 -DNDEBUG"
%endif
%cmake -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DZALOS_QML_AOT=ON
%ifarch aarch64
%cmake_build -- -j5
%else
%cmake_build
%endif

%install
%cmake_install
bash packaging/common/bundle-qt6.sh /opt/qt6 %{buildroot}%{_libdir}/%{name}/qt6 %{buildroot}%{_bindir} %{buildroot}%{_libexecdir}/%{name} --build-icu-shim

%check
desktop-file-validate %{buildroot}%{_datadir}/applications/%{name}.desktop

%files
%{_bindir}/%{name}
%{_libexecdir}/%{name}/nola-call
%{_libexecdir}/%{name}/nola-call-audio
%{_libdir}/%{name}/qt6
%license %{_datadir}/licenses/%{name}/zcall-cpp.LICENSE
%license %{_datadir}/licenses/%{name}/LICENSE
%license %{_datadir}/licenses/%{name}/THIRD_PARTY_NOTICES.md
%license %{_datadir}/licenses/%{name}/licenses/*
%{_datadir}/applications/%{name}.desktop
%{_datadir}/icons/hicolor/scalable/apps/%{name}.svg
%{_datadir}/metainfo/io.github.chocodev11.nola.metainfo.xml
%{_datadir}/%{name}/fonts/TwemojiMozilla.ttf
%{_datadir}/%{name}/fonts/BeVietnamPro-*.ttf
%license %{_datadir}/%{name}/fonts/BeVietnamPro-OFL.txt
%license %{_datadir}/%{name}/fonts/TwemojiMozilla-CC-BY-4.0.txt

%changelog
* Sun Dec 27 2026 Nola Contributors <noreply@nola.invalid> - 1.9.0-1
- Copy text and tables from pictures, several accounts, quick PDF view, quiet hours, undo send.

* Sat Dec 26 2026 Nola Contributors <noreply@nola.invalid> - 1.8.0-1
- First public release.

* Thu Dec 24 2026 Nola Contributors <noreply@nola.invalid> - 1.7.1-1
- First build of the fork, based on Zalos 1.7.1.
