# Trailbrake

Force feedback drivers and a control panel for racing wheels on Linux, in a single installer.

*[Português](README.pt.md)*

![Home page](docs/home.png)

## What it does

- **Plug in and drive.** Wheels that start up as an Xbox pad (TMX, TX, TS-XW, G920 and others) are switched to their full mode by the driver. No commands to run.
- **Settings** for rotation, strength and centering, plus the strength of each effect when the driver allows it, with a button to test each one.
- **Pedals**, coming through the wheel or on their own USB, load cell included. Press once and that force becomes 100%. Calibration is stored in the kernel's axis limits, so every game gets it.
- **A profile per Steam game**, switched when the game starts.
- **English and Portuguese.** Adding a language is [one file](CONTRIBUTING.md#translations).

| Pedals | Wheel |
|---|---|
| ![Pedals page](docs/pedals.png) | ![Wheel page](docs/wheel.png) |

## Which wheels

Trailbrake has its own driver for the TMX and T150. For the others it uses drivers that already existed, written by [other people](#credits), and installs the right one when you ask for it in the panel.

| Wheels | Driver | Tried on a real wheel with Trailbrake |
|---|---|---|
| Thrustmaster TMX, TMX Pro | `hid-trailbrake` (ours) | **Yes**, TMX Pro |
| Thrustmaster T150 | `hid-trailbrake` (ours) | Not yet |
| Thrustmaster T300, T248, T128, T598, TX, TS-XW, TS-PC | `hid-tmff2` | Not yet |
| Logitech G25, G27, G29, G923 PS, G920 and older | the kernel's own, or `new-lg4ff` | Not yet |
| Logitech G PRO, RS50 | `logitech-trueforce` | Not yet |
| Fanatec CSL, ClubSport, DD, Podium | `hid-fanatecff` | Not yet |
| Simagic Alpha, EVO | `simagic-ff` | Not yet |
| Moza, Cammus, Asetek, PXN, VRS | the kernel's own from 6.15, or `universal-pidff` | Not yet |
| Simucube, OpenFFBoard, FFBeast, AccuForce | the kernel's own | Not yet |

"Not yet" means nobody has told us. If you have one of these, [tell us how it went](../../issues/new/choose): that is the most useful thing you can do for this project.

## Install

Works on Arch (and EndeavourOS, CachyOS, Manjaro), Debian, Ubuntu, Mint, Fedora and openSUSE, with kernel 6.1 or later. It does not work on systems with a read-only `/usr`, such as SteamOS, Bazzite, Silverblue or NixOS.

Download `trailbrake-<version>.run` from [Releases](../../releases) and run it, without `sudo`:

```bash
bash trailbrake-1.5.0.run
```

It installs a regular package for your distribution, plus DKMS so that the drivers are rebuilt on every kernel update. On Arch it replaces `t150_driver`, which would fight over the same wheel.

To uninstall: `bash trailbrake-1.5.0.run --remove`

**Secure Boot:** either turn it off or enroll the DKMS key; otherwise the kernel refuses the drivers.

## When something does not work

1. Open **System** and press **Repair driver**.
2. Still no? Press **Copy diagnostics** and paste the result in a [new issue](../../issues/new/choose).

## Build it yourself

```bash
./package.sh dist
```

This makes the `.run` and the three packages inside it. It needs `makepkg`, `dpkg-deb`, `rpmbuild`, `zstd` and Python 3.

## Credits

Trailbrake exists because of these projects. Their code is in [`drivers/`](drivers), unchanged except for `dkms.conf`, each with its license and the exact version used.

- [hid-tmff2](https://github.com/Kimplul/hid-tmff2), by Kim Kuparinen and contributors
- [hid-fanatecff](https://github.com/gotzl/hid-fanatecff), by gotzl and contributors
- [new-lg4ff](https://github.com/berarma/new-lg4ff), by Bernat Arlandis and contributors
- [logitech-trueforce-linux-driver](https://github.com/mescon/logitech-trueforce-linux-driver), by mescon and contributors
- [simagic-ff](https://github.com/JacKeTUs/simagic-ff), by JacKeTUs and contributors
- [universal-pidff](https://github.com/JacKeTUs/universal-pidff), by Tomasz Pakuła, JacKeTUs and contributors

What we know about how the TMX and T150 talk comes from [t150_driver](https://github.com/scarburato/t150_driver) (Dario Pagani), TMX-driver (Edward Way), tmdrv (Andrew Conrad) and the kernel's iforce driver. USB pedal numbers come from [simracing-hwdb](https://github.com/JacKeTUs/simracing-hwdb). [Oversteer](https://github.com/berarma/oversteer) showed the way for wheel settings on Linux.

## License

GPL-2.0, see [LICENSE](LICENSE). `drivers/hid-tmff2` is GPL-3.0. The font is a renamed subset of Saira, under the [SIL Open Font License](app/fontes/OFL.txt).

Trailbrake is not affiliated with or endorsed by Thrustmaster, Logitech, Fanatec, Moza, Simagic or any other brand. Their names are only used to say which wheels work.
