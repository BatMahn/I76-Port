# The Fedora package: rpmbuild -bb packaging/i76port.spec --define "_sourcedir $PWD" --define "_version 0.9.1"
# (built in place from the checked-out source; uses Fedora's SDL3)
%global debug_package %{nil}
Name:           i76-port
Version:        %{_version}
Release:        1%{?dist}
Summary:        Native port of Interstate '76 (early work in progress)
License:        GPL-2.0-or-later
URL:            https://github.com/BatMahn/I76-Port
BuildRequires:  gcc make pkgconf-pkg-config SDL3-devel
Requires:       SDL3

%description
A reimplementation of Interstate '76 (1997) rebuilt from the original I76.EXE.
Very early stage: no menus yet. Needs your own copy of the game in ~/I76-game
(see FOLDER_SETUP.md in the documentation).

%prep

%build
cd %{_sourcedir}
make clean
make %{?_smp_mflags} all i76 I76_VERSION=%{version}

%install
cd %{_sourcedir}
make install DESTDIR=%{buildroot} PREFIX=%{_prefix} I76_VERSION=%{version}
mkdir -p %{buildroot}%{_datadir}/applications
cat > %{buildroot}%{_datadir}/applications/i76-port.desktop <<DESKTOP
[Desktop Entry]
Type=Application
Name=Interstate '76 port
Comment=Native port of Interstate '76 (needs your own copy of the game: the launcher asks for its folder)
Exec=i76splash
Terminal=false
Categories=Game;
DESKTOP

%files
%{_bindir}/i76
%{_bindir}/i76splash
%{_bindir}/i76view
%{_bindir}/i76tool
%{_bindir}/i76sim
%{_bindir}/i76shot
%{_datadir}/applications/i76-port.desktop
%{_datadir}/doc/i76-port
