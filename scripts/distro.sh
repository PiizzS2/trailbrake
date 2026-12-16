# shellcheck shell=bash
# What changes from one distribution to another. Used by the installer and by repair.

# msg <English> <Portuguese>: the messages people see. LINGUA is set by the caller.
msg() { if [[ ${LINGUA:-en} == pt ]]; then echo "$2"; else echo "$1"; fi; }

distro_family() {
	local ids
	# By the system's name: some people have pacman on Debian, or apt on Arch
	ids=$(. /etc/os-release 2>/dev/null && echo " ${ID:-} ${ID_LIKE:-} ")
	case $ids in
	*" arch "* | *" archlinux "* | *" cachyos "* | *" endeavouros "* | *" manjaro "*) echo arch ;;
	*" debian "* | *" ubuntu "*) echo debian ;;
	*" fedora "* | *" rhel "* | *" nobara "*) echo fedora ;;
	*suse*) echo suse ;;
	*) echo other ;;
	esac
}

# Systems where /usr cannot be changed (SteamOS, Bazzite, Silverblue...)
distro_immutable() {
	[[ -e /run/ostree-booted ]] && return 0
	command -v steamos-readonly >/dev/null && steamos-readonly status 2>/dev/null | grep -q enabled && return 0
	[[ -e /etc/NIXOS ]]
}

# distro_install <packages...>, as root
distro_install() {
	case $(distro_family) in
	arch) pacman -S --needed --noconfirm "$@" ;;
	debian) DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends "$@" ;;
	fedora) dnf install -y "$@" ;;
	suse) zypper --non-interactive install --no-recommends "$@" ;;
	*) return 1 ;;
	esac
}

# Installs the headers of the running kernel and, where there is one, the package
# that keeps them in step with updates.
distro_headers() {
	local k=$1 base
	case $(distro_family) in
	arch)
		base=$(cat "/usr/lib/modules/$k/pkgbase" 2>/dev/null || echo linux)
		distro_install "$base-headers" ;;
	debian)
		case $k in
		*-generic) distro_install "linux-headers-$k" &&
			{ dpkg-query -W 'linux-headers-generic*' >/dev/null 2>&1 || distro_install linux-headers-generic || true; } ;;
		*-amd64) distro_install "linux-headers-$k" linux-headers-amd64 || distro_install "linux-headers-$k" ;;
		*) distro_install "linux-headers-$k" ;;
		esac ;;
	fedora)
		# kernel-devel-matched always follows the installed kernel
		distro_install "kernel-devel-$k" && { distro_install kernel-devel-matched || true; } ;;
	suse)
		base=${k##*-}
		distro_install "kernel-$base-devel" ;;
	*) return 1 ;;
	esac
}

distro_advice() {
	local c
	case $(distro_family) in
	arch) c="sudo pacman -Syu" ;;
	debian) c="sudo apt update && sudo apt upgrade" ;;
	fedora) c="sudo dnf upgrade" ;;
	suse) c="sudo zypper dup" ;;
	*) msg "Install your kernel's headers and try again." "Instala os cabeçalhos do teu kernel e tenta outra vez."; return ;;
	esac
	msg "Run \"$c\", reboot and try again." "Corre «$c», reinicia e tenta outra vez."
}
