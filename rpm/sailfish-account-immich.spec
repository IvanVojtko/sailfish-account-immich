# SPDX-License-Identifier: BSD-3-Clause

Name: sailfish-account-immich
License: BSD-3-Clause
Version: 0.4.0
Release: 1
Source0: %{name}-%{version}.tar.bz2
Summary: Account plugin for Immich
URL: https://immich.app
BuildRequires: qt5-qmake
BuildRequires: qt5-qttools-linguist
BuildRequires: sailfish-svg2png
BuildRequires: pkgconfig(Qt5Core)
BuildRequires: pkgconfig(Qt5DBus)
BuildRequires: pkgconfig(Qt5Network)
BuildRequires: pkgconfig(Qt5Qml)
BuildRequires: pkgconfig(Qt5Quick)
BuildRequires: pkgconfig(Qt5Sql)
BuildRequires: pkgconfig(accounts-qt5)
BuildRequires: pkgconfig(sailfishaccounts)
BuildRequires: pkgconfig(buteosyncfw5) >= 0.10.0
BuildRequires: pkgconfig(nemotransferengine-qt5) >= 2.0.0
Requires: jolla-settings-accounts
Requires: sailfish-components-webview-qt5
Requires(post): %{_libexecdir}/manage-groups
Requires(postun): %{_libexecdir}/manage-groups

%description
Adds Immich (self-hosted photo and video backup) to Settings > Accounts.
Supports email/password, single sign-on (OAuth) and API key sign in.

%package -n buteo-sync-plugin-immich-images
Summary: Synchronises the Immich library metadata for the Gallery
Requires: %{name} = %{version}-%{release}
Requires: buteo-syncfw-qt5-msyncd

%description -n buteo-sync-plugin-immich-images
Synchronises Immich albums and asset metadata into a local cache used by
the Gallery extension.

%package -n buteo-sync-plugin-immich-upload
Summary: Uploads camera photos and videos to Immich
Requires: %{name} = %{version}-%{release}
Requires: buteo-syncfw-qt5-msyncd

%description -n buteo-sync-plugin-immich-upload
Uploads new photos and videos from the camera folders to Immich.

%package -n jolla-gallery-extension-immich
Summary: Shows Immich photos and videos in the Gallery application
Requires: %{name} = %{version}-%{release}
Requires: buteo-sync-plugin-immich-images = %{version}-%{release}
Requires: sailfish-components-gallery-qt5
Requires: qt5-qtimageformats-plugin-webp

%description -n jolla-gallery-extension-immich
Shows Immich photos and videos in the Gallery application.

%package -n transferengine-plugin-immich
Summary: Immich sharing plugin for Transfer Engine
Requires: %{name} = %{version}-%{release}
Requires: declarative-transferengine-qt5 >= 0.3.13
Requires: nemo-transferengine-qt5 >= 2.0.0

%description -n transferengine-plugin-immich
Adds Immich to the Share menu for uploading photos and videos.

%package features-all
Summary: Meta package to include all Immich account features
Requires: %{name} = %{version}-%{release}
Requires: buteo-sync-plugin-immich-images = %{version}-%{release}
Requires: buteo-sync-plugin-immich-upload = %{version}-%{release}
Requires: jolla-gallery-extension-immich = %{version}-%{release}
Requires: transferengine-plugin-immich = %{version}-%{release}

%description features-all
Installs all Immich account features (Gallery, camera upload, sharing).

%prep
%setup -q -n %{name}-%{version}

%build
%qmake5 "VERSION=%{version}"
%make_build

%install
%qmake5_install
cd icons
make INSTALL_ROOT=%{buildroot} install

%post
/sbin/ldconfig
%{_libexecdir}/manage-groups add account-immich || :

%postun
/sbin/ldconfig
if [ "$1" -eq 0 ]; then
    %{_libexecdir}/manage-groups remove account-immich || :
fi

%post -n buteo-sync-plugin-immich-images
systemctl-user try-restart msyncd.service || :

%post -n buteo-sync-plugin-immich-upload
systemctl-user try-restart msyncd.service || :

%files
%{_datadir}/licenses/%{name}/BSD-3-Clause.txt
%{_libdir}/libimmichcommon.so.*
%exclude %{_libdir}/libimmichcommon.so
%{_libdir}/qt5/qml/Immich/Accounts/
%{_datadir}/accounts/providers/immich.provider
%{_datadir}/accounts/services/immich-images.service
%{_datadir}/accounts/services/immich-upload.service
%{_datadir}/accounts/services/immich-sharing.service
%{_datadir}/accounts/ui/immich.qml
%{_datadir}/translations/sailfish-account-immich_eng_en.qm
%{_datadir}/translations/source/sailfish-account-immich.ts
%{_datadir}/accounts/ui/immich-settings.qml
%{_datadir}/accounts/ui/immich-update.qml
%{_datadir}/accounts/ui/ImmichServerDialog.qml
%{_datadir}/accounts/ui/ImmichSignInPage.qml
%{_datadir}/accounts/ui/ImmichOAuthPage.qml
%{_datadir}/accounts/ui/ImmichSettingsDisplay.qml
%{_datadir}/accounts/ui/ImmichUploadFoldersPage.qml
%{_datadir}/accounts/ui/ImmichCustomHeadersDialog.qml
%{_datadir}/themes/sailfish-default/silica/*/icons/graphic-service-immich.png
%{_datadir}/themes/sailfish-default/silica/*/icons/graphic-m-service-immich.png
%{_datadir}/themes/sailfish-default/silica/*/icons/graphic-s-service-immich.png
%{_datadir}/themes/sailfish-default/silica/*/icons/icon-l-immich.png

%files -n buteo-sync-plugin-immich-images
%{_libdir}/buteo-plugins-qt5/oopp/libimmich-images-client.so
%config %{_sysconfdir}/buteo/profiles/client/immich-images.xml
%config %{_sysconfdir}/buteo/profiles/sync/immich.Images.xml

%files -n buteo-sync-plugin-immich-upload
%{_libdir}/buteo-plugins-qt5/oopp/libimmich-upload-client.so
%config %{_sysconfdir}/buteo/profiles/client/immich-upload.xml
%config %{_sysconfdir}/buteo/profiles/sync/immich.Upload.xml

%files -n jolla-gallery-extension-immich
%{_libdir}/qt5/qml/Immich/Gallery/
%{_datadir}/jolla-gallery/mediasources/ImmichMediaSource.qml
%{_datadir}/translations/gallery-extension-immich_eng_en.qm
%{_datadir}/translations/source/gallery-extension-immich.ts

%files -n transferengine-plugin-immich
%{_libdir}/nemo-transferengine/plugins/sharing/libimmichshareplugin.so
%{_libdir}/nemo-transferengine/plugins/transfer/libimmichtransferplugin.so
%{_datadir}/nemo-transferengine/plugins/sharing/ImmichShareFile.qml

%files features-all
# Empty meta package.
