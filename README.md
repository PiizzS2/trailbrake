<p align="center"><img src="docs/banner.png" alt="Trailbrake: force feedback drivers and a control panel for racing wheels on Linux"></p>

<p align="center"><b>English</b> · <a href="README.pt.md">Português</a></p>

Force feedback, rotation, pedals and a profile for each game, from one installer and one window. Confirmed on a real Thrustmaster TMX Pro; [other wheels](#which-wheels) are waiting for someone to try them.

<p align="center"><img src="docs/demo.gif" alt="The panel while driving through a corner: the wheel turns and the pedal bars follow" width="900"></p>

The name comes from trail braking: easing off the brake while you turn into the corner. That is the curve in the picture above.

## What it does

**The wheel starts by itself.** Many wheels start up as an Xbox pad (TMX, TX, TS-XW, G920 and others). The driver switches them to their full mode, with no commands to run.

**You set it up by looking at it.** Rotation, strength and centering, plus the strength of each effect when the driver allows it, with a button to test each one.

<p align="center"><img src="docs/wheel.png" alt="Wheel page, with the strength of each force feedback effect and a button to test it" width="820"></p>

**Pedals, load cell included.** They can come through the wheel or have their own USB. Press once, as hard as you brake, and that force becomes 100%. Calibration is stored in the kernel's axis limits, so every game gets it.

<p align="center"><img src="docs/pedals.png" alt="Pedals page, with a T-LCM load cell brake next to the wheel's own throttle and clutch" width="820"></p>

**A profile per Steam game**, switched when the game starts. 900° for drifting, 360° for single-seaters, without touching anything in between.

<p align="center"><img src="docs/games.png" alt="Games page, with a profile for each game" width="820"></p>

**In English, or Portuguese** if you pick it in the System page. Adding a language is [one file](CONTRIBUTING.md#translations).

<sub>The pictures show the real panel with a simulated wheel. The games in them are made up.</sub>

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

The right driver is one click away, in the System page:

<p align="center"><img src="docs/system.png" alt="System page, with the list of drivers for other wheels" width="820"></p>

"Not yet" means nobody has told us. If you have one of these, [tell us how it went](../../issues/new/choose): that is the most useful thing you can do for this project.

## Install

Works on Arch (and EndeavourOS, CachyOS, Manjaro), Debian, Ubuntu, Mint, Fedora and openSUSE, with kernel 6.1 or later. It does not work on systems with a read-only `/usr`, such as SteamOS, Bazzite, Silverblue or NixOS.

So far it has been used on EndeavourOS and tested on Ubuntu 26.04. The Fedora and openSUSE packages have the same files but nobody has tried them yet.

**[Download trailbrake-1.5.1.run](https://github.com/PiizzS2/trailbrake/raw/download/trailbrake-1.5.1.run)** and run it, without `sudo`. Or do both in the terminal:

```bash
curl -LO https://github.com/PiizzS2/trailbrake/raw/download/trailbrake-1.5.1.run
bash trailbrake-1.5.1.run
```

It installs a regular package for your distribution, plus DKMS so that the drivers are rebuilt on every kernel update. On Arch it replaces `t150_driver`, which would fight over the same wheel.

To uninstall: `bash trailbrake-1.5.1.run --remove`

**Secure Boot:** either turn it off or enroll the DKMS key; otherwise the kernel refuses the drivers.

## When something does not work

1. Open **System** and press **Repair driver**.
2. Still no? Press **Copy diagnostics** and paste the result in a [new issue](../../issues/new/choose).

## Build it yourself

```bash
./package.sh dist
```

This makes the `.run` and the three packages inside it. It needs `makepkg`, `dpkg-deb`, `rpmbuild`, `zstd` and Python 3.

## Support

Trailbrake is free. If it saved you some trouble, you can [buy me a coffee on Ko-fi](https://ko-fi.com/piizz).

Your wheel may be running on a driver made by someone else: their projects are right below, and they deserve support too.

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
