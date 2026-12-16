#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
# Builds the three packages and the single installer. usage: package.sh <output folder>
# Needs makepkg, dpkg-deb, rpmbuild, zstd and Python 3. makepkg refuses to run as root:
# when run as root, it is called as the user in BUILD_USER.
set -euo pipefail
T=$(dirname "$(readlink -f "$0")"); mkdir -p "$1"; S=$(readlink -f "$1"); export SOURCE_DATE_EPOCH=1797292800
V=$(sed -n 's/^VERSAO = "\(.*\)"/\1/p' "$T/app/nucleo.py")
for f in module/dkms.conf module/hid-trailbrake.c module/trailbrake-init.c; do grep -q "\"$V\"" "$T/$f" || { echo "wrong version in $f"; exit 1; }; done
W=$(mktemp -d); trap 'rm -rf "${W:?}"' EXIT; chmod 755 "$W"; R=$W/root
i() { install -D -m"$1" "${@:3}" "$R/$2"; }
for f in hid-trailbrake.c trailbrake-init.c Kbuild Makefile dkms.conf; do i 644 "usr/src/trailbrake-$V/$f" "$T/module/$f"; done
i 644 usr/lib/udev/rules.d/70-trailbrake.rules "$T/data/70-trailbrake.rules"
i 644 usr/lib/udev/hwdb.d/60-trailbrake.hwdb "$T/data/60-trailbrake.hwdb"
i 644 usr/lib/modules-load.d/trailbrake.conf "$T/data/trailbrake-load.conf"
i 644 etc/modprobe.d/trailbrake.conf "$T/data/trailbrake.conf"
i 644 usr/lib/systemd/user/trailbrake-apply.service "$T/data/trailbrake-apply.service"
i 755 usr/bin/trailbrake "$T/app/trailbrake"
i 755 usr/bin/trailbrake-diag "$T/tools/trailbrake-diag"
i 755 usr/lib/trailbrake/repair "$T/scripts/repair"
i 755 usr/lib/trailbrake/permissions "$T/scripts/permissions"
i 644 usr/lib/trailbrake/distro.sh "$T/scripts/distro.sh"
i 644 usr/lib/trailbrake/app.py "$T/app/app.py"
i 644 usr/lib/trailbrake/nucleo.py "$T/app/nucleo.py"
cp -r "$T"/app/{qml,arte,fontes,idiomas} "$R/usr/lib/trailbrake/"
mkdir -p "$R/usr/share/trailbrake"; cp -r "$T/drivers" "$R/usr/share/trailbrake/"
i 644 usr/share/applications/trailbrake.desktop "$T/data/trailbrake.desktop"
i 644 usr/share/icons/hicolor/scalable/apps/trailbrake.svg "$T/app/arte/trailbrake.svg"
i 644 usr/share/licenses/trailbrake/LICENSE "$T/LICENSE"
i 644 usr/share/licenses/trailbrake/OFL.txt "$T/app/fontes/OFL.txt"
find "$R" -type d -exec chmod 755 {} +; find "$R" -type f ! -perm -100 -exec chmod 644 {} +
DESC="Drivers and control panel for racing wheels"
LONG="Automatic start-up, force feedback, per-game profiles and pedal calibration."
URL=https://github.com/PiizzS2/trailbrake
mkdir "$W/packages"

# Arch
mkdir "$W/arch"; tar -C "$R" --sort=name --owner=0 --group=0 --mtime="@$SOURCE_DATE_EPOCH" -czf "$W/arch/root.tar.gz" .
cp "$T/data/trailbrake.install" "$W/arch/"
cat >"$W/arch/PKGBUILD" <<P
pkgname=trailbrake
pkgver=$V
pkgrel=1
pkgdesc="$DESC"
url="$URL"
arch=('any')
license=('GPL-2.0-only' 'GPL-3.0-only' 'OFL-1.1')
depends=('dkms' 'python' 'python-evdev' 'pyside6' 'qt6-declarative' 'qt6-svg' 'polkit' 'xdg-utils')
optdepends=('steam: per-game profiles')
conflicts=('t150_driver-dkms' 't150_driver-dkms-git')
backup=('etc/modprobe.d/trailbrake.conf')
install=trailbrake.install
options=('!strip' '!debug')
source=('root.tar.gz')
noextract=('root.tar.gz')
sha256sums=('$(sha256sum "$W/arch/root.tar.gz" | cut -d' ' -f1)')
package() { tar -xzf root.tar.gz -C "\$pkgdir"; }
P
if [[ $EUID -eq 0 ]]; then
	: "${BUILD_USER:?set BUILD_USER to a normal user}"; chown -R "$BUILD_USER" "$W/arch"
	mk() { su "$BUILD_USER" -c 'PKGEXT=.pkg.tar.zst makepkg -fd'; }
else
	mk() { PKGEXT=.pkg.tar.zst makepkg -fd; }
fi
(cd "$W/arch"; mk >"$W/mk.log" 2>&1) || { cat "$W/mk.log"; exit 1; }
cp "$W"/arch/*.pkg.tar.zst "$W/packages/"

# Debian
D=$W/deb; cp -r "$R" "$D"; mkdir "$D/DEBIAN" "$D/usr/share/doc" "$D/usr/share/doc/trailbrake"
mv "$D/usr/share/licenses/trailbrake/LICENSE" "$D/usr/share/doc/trailbrake/copyright"; mv "$D/usr/share/licenses/trailbrake/OFL.txt" "$D/usr/share/doc/trailbrake/"; rm -r "$D/usr/share/licenses"
echo /etc/modprobe.d/trailbrake.conf >"$D/DEBIAN/conffiles"
cat >"$D/DEBIAN/control" <<P
Package: trailbrake
Version: $V-1
Architecture: all
Maintainer: Piizz <PiizzS2@users.noreply.github.com>
Homepage: $URL
Section: games
Priority: optional
Installed-Size: $(du -sk "$R" | cut -f1)
Depends: python3 (>= 3.9), python3-evdev, dkms, kmod, udev, pkexec | policykit-1, xdg-utils
Description: $DESC
 $LONG
P
cat >"$D/DEBIAN/postinst" <<P
#!/bin/sh
[ "\$1" = configure ] && { dkms status -m trailbrake -v $V 2>/dev/null | grep -q . || dkms add -m trailbrake -v $V; } >/dev/null 2>&1
udevadm control --reload 2>/dev/null
exit 0
P
cat >"$D/DEBIAN/prerm" <<P
#!/bin/sh
[ "\$1" = remove ] && /usr/lib/trailbrake/repair clean
dkms remove -m trailbrake -v $V --all >/dev/null 2>&1
rm -rf /usr/lib/trailbrake/__pycache__
exit 0
P
printf '#!/bin/sh\nif [ "$1" = remove ] || [ "$1" = purge ]; then rm -rf /opt/trailbrake /var/lib/trailbrake; fi\nexit 0\n' >"$D/DEBIAN/postrm"
chmod 755 "$D"/DEBIAN/{postinst,prerm,postrm}
dpkg-deb --root-owner-group -Zxz -b "$D" "$W/packages/" >/dev/null

# Fedora and openSUSE
cat >"$W/trailbrake.spec" <<P
Name: trailbrake
Version: $V
Release: 1
Summary: $DESC
URL: $URL
License: GPL-2.0-only AND GPL-3.0-only AND OFL-1.1
BuildArch: noarch
AutoReqProv: no
Requires: python3, dkms, polkit, kmod
%global __os_install_post %{nil}
%global __brp_mangle_shebangs %{nil}
%global _binary_payload w19.zstdio
%description
$LONG
%install
cp -a $R/. %{buildroot}/
%files
%config(noreplace) /etc/modprobe.d/trailbrake.conf
/usr/bin/trailbrake
/usr/bin/trailbrake-diag
/usr/lib/trailbrake
/usr/lib/udev/rules.d/70-trailbrake.rules
/usr/lib/udev/hwdb.d/60-trailbrake.hwdb
/usr/lib/modules-load.d/trailbrake.conf
/usr/lib/systemd/user/trailbrake-apply.service
/usr/share/trailbrake
/usr/share/applications/trailbrake.desktop
/usr/share/icons/hicolor/scalable/apps/trailbrake.svg
/usr/share/licenses/trailbrake
/usr/src/trailbrake-$V
%post
dkms status -m trailbrake -v $V 2>/dev/null | grep -q . || dkms add -m trailbrake -v $V >/dev/null 2>&1
udevadm control --reload 2>/dev/null
exit 0
%preun
[ "\$1" = 0 ] && /usr/lib/trailbrake/repair clean
dkms remove -m trailbrake -v $V --all >/dev/null 2>&1
exit 0
%postun
[ "\$1" = 0 ] && rm -rf /opt/trailbrake /var/lib/trailbrake
exit 0
P
rpmbuild -bb --target noarch --define "_topdir $W/rpm" --define "_rpmdir $W/rpm/RPMS" "$W/trailbrake.spec" >"$W/rpm.log" 2>&1 || { tail -20 "$W/rpm.log"; exit 1; }
cp "$W"/rpm/RPMS/noarch/*.rpm "$W/packages/"

tar -C "$W/packages" --sort=name --owner=0 --group=0 --mtime="@$SOURCE_DATE_EPOCH" -cf "$W/packages.tar" $(ls "$W/packages")
O=$S/trailbrake-$V.run
python3 - "$T" "$V" "$(sha256sum "$W/packages.tar" | cut -d' ' -f1)" >"$O" <<'P'
import sys
t, v, soma = sys.argv[1:]
c = open(t + "/scripts/installer.sh").read()
d = open(t + "/scripts/distro.sh").read().split("\n", 1)[1]
sys.stdout.write(c.replace("@DISTRO@\n", d + "\n").replace("@VER@", v).replace("@SUM@", soma))
P
cat "$W/packages.tar" >>"$O"; chmod +x "$O"; ls -l "$W/packages" "$O"; cp "$W"/packages/* "$S/"
