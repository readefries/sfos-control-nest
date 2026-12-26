Name:       harbour-nestcontrol
Summary:    Control a Nest thermostat
Version:    0.1.0
Release:    1%{?dev_suffix}
License:    AGPLv3+
Source0:    %{name}-%{version}.tar.bz2

BuildRequires:  pkgconfig(Qt5Core)
BuildRequires:  pkgconfig(Qt5Network)
BuildRequires:  pkgconfig(Qt5Test)
BuildRequires:  pkgconfig(sailfishapp) >= 1.0.2
BuildRequires:  pkgconfig(Qt5Quick)
BuildRequires:  pkgconfig(Qt5Qml)
BuildRequires:  desktop-file-utils
Requires:       sailfishsilica-qt5 >= 0.10.9

%description
Control a Google Nest thermostat from Sailfish OS: see the room
temperature and humidity, change the setpoint, and switch heating and
eco on and off, from the app or its cover, and edit its schedules.
Needs your own nest-schedules service, which talks to Google.

%prep
%autosetup -n %{name}-%{version}

%build
%qmake5 VERSION=%{version}
%make_build

%check
make check
desktop-file-validate %{buildroot}%{_datadir}/applications/%{name}.desktop || :

%install
%qmake5_install

%files
%license %{_datadir}/licenses/%{name}/LICENSE
%{_bindir}/%{name}
%{_datadir}/%{name}
%{_datadir}/applications/%{name}.desktop
%{_datadir}/icons/hicolor/*/apps/%{name}.png
