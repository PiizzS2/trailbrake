# Contributing

Issues and pull requests are welcome in English or Portuguese.

## Tell us about your wheel

This is what the project needs most. Open a [wheel report](../../issues/new/choose), even if everything works: that is how a wheel gets a "Yes" in the README.

## Translations

The texts in the code are in English. Each other language is one file in `app/idiomas`, named after its code: `pt.json`, `es.json`, `de.json`.

1. Copy `pt.json` to your language, put its name in `_language` and translate the text on the right of each line. Leave `%1` and `{}` where they make sense in your sentence.
2. Run `python3 test/translations.py`. It tells you about missing texts.
3. To see it without installing, run `PYTHONPATH=app python3 -c "import app; app.main([])"` and pick your language in the System page. It shows up there by itself.

Messages from the installer and from `repair` are only in English and Portuguese (`--pt`), in the scripts themselves.

## Add a wheel

Wheels are one line each in `VOLANTES`, in `app/nucleo.py`: USB id, name, maximum rotation, which axis is each pedal, and the driver. USB pedals are in `PEDALEIRAS`, in the same file, and in `data/60-trailbrake.hwdb`.

A wheel that needs a start-up command goes in the table at the top of `module/trailbrake-init.c`. You can try the values first, without touching the code, with `options trailbrake_init extra=...` in `/etc/modprobe.d/trailbrake.conf`.

## Where things are

| Folder | What is there |
|---|---|
| `module/` | Our kernel modules: `trailbrake-init` (start-up) and `hid-trailbrake` (TMX and T150) |
| `drivers/` | Drivers from other projects. Fixes belong in those projects first |
| `app/` | The panel: `nucleo.py` (wheels, profiles, games; no Qt), `app.py` (bridge), `qml/` (pages) |
| `data/` | udev rules, service, desktop file |
| `scripts/` | Installer, `repair` and what changes between distributions |
| `test/` | Emulated wheels and pedals, to test the drivers in QEMU without hardware |

Names and comments inside `app/` are in Portuguese, for now. Write yours in whichever of the two languages you prefer.

## Before a pull request

- Changes to `module/`: run `test/run.sh` with a kernel built with KASAN and lock checking. The instructions are at the top of the file. A bug here can freeze someone's computer.
- Changes to the panel: look at the five pages at 1120x720, the smallest size, and run `python3 test/translations.py`.
- No photos, logos or drawings of real products: they belong to the brands.
