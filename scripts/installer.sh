#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
# Trailbrake @VER@ - installs the drivers and the panel for your racing wheel
#   bash trailbrake-@VER@.run            install or update
#   bash trailbrake-@VER@.run --remove   uninstall
#   --pt                                 messages in Portuguese
# Arch and derivatives, Debian/Ubuntu/Mint, Fedora and openSUSE.
set -uo pipefail
SUM=@SUM@
self=$(readlink -f "$0")
LINGUA=en action=
for a in "$@"; do
	case $a in
	--pt) LINGUA=pt ;;
	--remove) action=remove ;;
	*) echo "usage: bash $(basename "$self") [--pt] [--remove]"; exit 1 ;;
	esac
done

# Double-clicked, without a terminal: open one, so that the password can be typed
if [[ ! -t 0 && -z ${TRAILBRAKE_WINDOW:-} && -n ${DISPLAY:-}${WAYLAND_DISPLAY:-} ]]; then
	export TRAILBRAKE_WINDOW=1
	for t in konsole gnome-terminal ptyxis kgx xfce4-terminal mate-terminal alacritty kitty x-terminal-emulator xterm; do
		command -v "$t" >/dev/null || continue
		case $t in
			gnome-terminal | ptyxis | mate-terminal) exec "$t" -- bash "$self" "$@" ;;
			xfce4-terminal) exec "$t" -x bash "$self" "$@" ;;
			kitty) exec "$t" bash "$self" "$@" ;;
			*) exec "$t" -e bash "$self" "$@" ;;
		esac
	done
fi

@DISTRO@
finish() {
	[[ -n ${TRAILBRAKE_WINDOW:-} ]] && read -rp $'\n'"$(msg "Press Enter to close." "Carrega em Enter para fechar.") " _
	exit "$1"
}
die() { printf '\n\e[1;31m%s:\e[0m %s\n' "$(msg ERROR ERRO)" "$(msg "$@")" >&2; finish 1; }
step() { printf '\n\e[1;35m==>\e[0m \e[1m%s\e[0m\n' "$(msg "$@")"; }
repair() { if [[ $LINGUA == pt ]]; then sudo /usr/lib/trailbrake/repair --pt "$@"; else sudo /usr/lib/trailbrake/repair "$@"; fi; }
has() { # package
	case $family in
	arch) [[ $(pacman -Qq "$1" 2>/dev/null) == "$1" ]] ;;
	debian) dpkg-query -W -f='${db:Status-Status}' "$1" 2>/dev/null | grep -qx installed ;;
	*) rpm -q "$1" >/dev/null 2>&1 ;;
	esac
}
uninstall() { # packages
	case $family in
	arch) sudo pacman -R --noconfirm "$@" ;;
	debian) sudo apt-get purge -y "$@" ;;
	fedora) sudo dnf remove -y "$@" ;;
	suse) sudo zypper --non-interactive remove "$@" ;;
	esac
}

[[ $EUID -ne 0 ]] || die "run it without sudo: bash $(basename "$self")" "corre sem sudo: bash $(basename "$self")"
family=$(distro_family)
[[ $family != other ]] || die "I don't know this distribution. It works on Arch, Debian/Ubuntu, Fedora, openSUSE and derivatives." \
	"não conheço esta distribuição. Serve em Arch, Debian/Ubuntu, Fedora, openSUSE e derivadas."

if [[ $action == remove ]]; then
	if [[ $family == arch ]]; then sudo pacman -Rns trailbrake; else uninstall trailbrake; fi || finish 1
	sudo rm -rf /opt/trailbrake
	msg "Removed. Your profiles are still in ~/.config/trailbrake." "Removido. Os teus perfis continuam em ~/.config/trailbrake."
	finish 0
fi

! distro_immutable ||
	die "on this system (SteamOS, Bazzite, Silverblue, NixOS...) drivers cannot be added this way. Nothing was changed." \
		"neste sistema (SteamOS, Bazzite, Silverblue, NixOS...) não se pode acrescentar drivers por aqui. Nada foi alterado."
[[ -d /lib/modules/$(uname -r)/kernel ]] ||
	die "the kernel was updated and you have not rebooted yet. Reboot and open this file again." \
		"o kernel foi atualizado e ainda não reiniciaste. Reinicia e volta a abrir este ficheiro."

# Drivers that would fight with ours over the same wheel. "tmwheel" is this same
# program, before it was called Trailbrake.
old=()
for p in tmwheel tmwheel-dkms t150_driver-dkms t150_driver-dkms-git; do
	has "$p" && old+=("$p")
done
manual=$(command -v dkms >/dev/null && dkms status 2>/dev/null | grep -oE '^t150/[^,: ]+' | sort -u)

msg "Trailbrake @VER@: drivers and panel for your racing wheel" "Trailbrake @VER@: drivers e painel do volante"
echo
msg "This installs Trailbrake and what it needs (dkms, kernel headers, Qt and Python)." \
	"Vou instalar o Trailbrake e o que ele precisa (dkms, cabeçalhos do kernel, Qt e Python)."
if [[ ${#old[@]} -gt 0 || -n $manual ]]; then
	list="${old[*]} $(tr '\n' ' ' <<<"$manual")"
	msg "The old driver will be removed: $list" "Vou remover o driver antigo: $list"
fi
read -rp "$(msg "Continue? [Y/n]" "Continuar? [S/n]") " r
[[ ${r:-y} =~ ^[sSyY] ]] || { msg "Nothing was changed." "Nada foi alterado."; finish 0; }

dir=$(mktemp -d) || die "could not create a temporary folder." "não consegui criar uma pasta temporária."
trap 'rm -rf "${dir:?}"' EXIT
chmod 755 "$dir"
tail -n +"$(($(grep -an '^__PACKAGES__$' "$self" | head -1 | cut -d: -f1) + 1))" "$self" >"$dir/packages.tar"
[[ $(sha256sum "$dir/packages.tar" | cut -d' ' -f1) == "$SUM" ]] ||
	die "the file is incomplete. Download it again." "o ficheiro chegou incompleto. Descarrega-o outra vez."
tar -xf "$dir/packages.tar" -C "$dir" && chmod 644 "$dir"/trailbrake*

extra=()
if [[ ${#old[@]} -gt 0 ]]; then
	step "Removing the old driver" "A remover o driver antigo"
	for f in /var/lib/tmwheel/*; do
		[[ -e $f ]] && extra+=("$(basename "$f")")
	done
	pkill -u "$EUID" -f "python3? /usr/bin/tmwheel" || true
	uninstall "${old[@]}" || die "could not remove ${old[*]}." "não consegui remover ${old[*]}."
	[[ -d /opt/tmwheel ]] && sudo rm -rf /opt/tmwheel
	[[ -d /var/lib/tmwheel ]] && sudo rm -rf /var/lib/tmwheel
fi
for v in $manual; do
	sudo dkms remove "$v" --all || die "could not remove $v." "não consegui remover o $v."
done
# Profiles and calibration made under the old name
conf=${XDG_CONFIG_HOME:-$HOME/.config}
if [[ -d $conf/tmwheel && ! -e $conf/trailbrake ]]; then
	cp -r "$conf/tmwheel" "$conf/trailbrake" &&
		msg "Your profiles and calibration were kept." "Os teus perfis e a calibração foram guardados."
fi
if [[ -f $conf/autostart/tmwheel.desktop ]]; then
	sed 's/tmwheel --tabuleiro/trailbrake --tray/; s/Name=tmwheel/Name=Trailbrake/; s/tmwheel/trailbrake/g' \
		"$conf/autostart/tmwheel.desktop" >"$conf/autostart/trailbrake.desktop" && rm "$conf/autostart/tmwheel.desktop"
fi

step "Installing Trailbrake" "A instalar o Trailbrake"
case $family in
arch) sudo pacman -U --noconfirm "$dir"/trailbrake-*.pkg.tar.zst ;;
debian) sudo apt-get update -qq; sudo apt-get install -y --no-install-recommends --allow-downgrades "$dir"/trailbrake_*.deb ;;
fedora) sudo dnf install -y "$dir"/trailbrake-*.rpm ;;
suse) sudo zypper --non-interactive --no-gpg-checks install --allow-unsigned-rpm "$dir"/trailbrake-*.rpm ;;
esac || { a=$(distro_advice); die "the package could not be installed. $a" "a instalação do pacote falhou. $a"; }

step "Preparing the panel" "A preparar o painel"
repair panel || { a=$(distro_advice); die "the panel is not ready. If the internet is fine: $a" "o painel não ficou pronto. Se a internet está bem: $a"; }

step "Building and loading the driver" "A compilar e ligar o driver"
pkill -u "$EUID" -f "python3? /usr/bin/trailbrake" || true
out=$(repair 2>&1) || die "$(tail -1 <<<"$out")" "$(tail -1 <<<"$out")"
for d in "${extra[@]}"; do
	out=$(repair install "$d" 2>&1) || msg "warning: $(tail -1 <<<"$out")" "aviso: $(tail -1 <<<"$out")"
done

step "Done" "Pronto"
msg "The panel opens now. Later you will find Trailbrake in the applications menu." \
	"O painel abre já. Depois encontras o Trailbrake no menu das aplicações."
setsid -f trailbrake >/dev/null 2>&1 </dev/null
finish 0
__PACKAGES__
