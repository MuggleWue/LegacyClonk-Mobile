# The app is built by tools/sailfishos/build.sh, which puts everything into
# %%{payload} and defines %%{app_version}. This file only makes a package of it.

Name:       harbour-legacyclonk
Summary:    Action game about mining, settling and fast-paced melees
Version:    %{app_version}
Release:    1
Group:      Amusements/Games
# (The engine and the game content)
License:    ISC and CC-BY-NC-4.0
URL:        https://github.com/MuggleWue/LegacyClonk-Mobile

# For another processor than the one of this computer
%global debug_package %{nil}
%global __os_install_post %{nil}
%global _build_id_links none

%define _binary_payload w6.gzdio

%description
Clonk is a game in which you control small, witty and nimble humans.
It is mainly about mining, settling and fast-paced melees, alone or
with friends.

%install
cp -a %{payload}/. %{buildroot}/

%files
%defattr(-,root,root,-)
%attr(0755,root,root) %{_bindir}/%{name}
%{_datadir}/%{name}
%{_datadir}/applications/%{name}.desktop
%{_datadir}/icons/hicolor/*/apps/%{name}.png
