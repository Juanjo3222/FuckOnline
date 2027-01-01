# FuckOnline

> **Discontinued (January 2027).** No more updates or support. What is already published stays available, as is.

Manage the custom online services on a Nintendo Switch running Atmosphère: see what is installed, take it off,
go back to normal, and manage which account each console profile is linked to. English and Spanish.

![Main screen](docs/menu.png)

*(Screenshots are rendered on a PC with example data.)*

Not affiliated with Nintendo, Nextendo, Pando or OpenPak.

## What it does

- **Remove** Nextendo, Pando or OpenPak, or everything at once. Nothing is deleted: files move to
  `switch/fuckonline/backup/`, and **Undo** puts them back. Hosts files are replaced with a list that blocks Nintendo.
- **Install** Pando or OpenPak by downloading their own official installer from their release page.
- **Profiles**: see which service each profile is linked to, unlink one while keeping the profile and its saves,
  and copy or restore the account links. No other app needed.
- Back up settings, console info, restart.

![Profiles](docs/profiles.png)

## Before you use it

- **Make a NAND backup with hekate first.** Unlink, copy and restore work on the console's account save, and
  removing OpenPak edits hekate's boot entries.
- Using a custom online service can get a console banned by Nintendo, and removing its files does not undo
  anything Nintendo already saw.
- The account copy holds your account tokens. **Never share `switch/fuckonline/accounts/`.**
- If OpenPak changed your album applet or home menu, use OpenPak's own "back to Nintendo" option first.

## How tested it is

Tested on **one** console (firmware 23.5.0, Atmosphère 1.12.2): removing Nextendo and OpenPak, profiles,
unlink, copy, restore, and installing Pando. **Not tested:** installing OpenPak, removing Pando.

Pando's launcher is a fork of Nextendo's: without a hosts file naming one of them, both show as installed.

## Install

Copy `FuckOnline.nro` from the releases page to `/switch/` on the SD card.

## Build

devkitPro with `switch-dev switch-freetype switch-curl switch-zlib`:

    DEVKITPRO=/opt/devkitpro make

PC tests (no console needed):

    gcc -Isource tools/test.c source/core.c source/signer.c source/acccopy.c -o fo-test && ./fo-test
    gcc -Isource tools/test_install.c source/install.c -lcurl -lminizip -o fo-test && ./fo-test

## Credits

- [linkalho](https://github.com/impeeza/linkalho) (GPL-3.0): how profile links are stored, read and removed.
- [switchbrew](https://switchbrew.org/wiki/Account_services): account service commands.
- [Atmosphère](https://github.com/Atmosphere-NX/Atmosphere).
- The file lists come from what [Prelude](https://github.com/NextendoNetwork/Prelude-Nro),
  Roots Launcher (Pando) and [OpenPak's patcher](https://github.com/openpak/switch-patcher) install.
  Only file names are used; none of their code or patches ship here.

GPL-3.0. See [LICENSE](LICENSE).

---

## Español

Gestiona los servicios online alternativos de una Switch con Atmosphère: mira qué hay, quítalo, vuelve a la
normalidad y decide a qué cuenta está vinculado cada perfil. Sin afiliación con Nintendo, Nextendo, Pando ni OpenPak.

- **Quitar** Nextendo, Pando u OpenPak, o todo. No borra nada: se mueve a `switch/fuckonline/backup/` y
  **Deshacer** lo devuelve. Los hosts se cambian por una lista que bloquea Nintendo.
- **Instalar** Pando u OpenPak bajando su instalador oficial.
- **Perfiles**: ver de qué servicio es cada vínculo, desvincular sin perder perfil ni partidas, y copiar o
  restaurar los vínculos.

**Antes de usarlo:** haz copia de la NAND con hekate. Usar un online alternativo puede acabar en baneo, y quitar
los archivos no borra lo que Nintendo ya haya visto. **No compartas `switch/fuckonline/accounts/`**: lleva tus tokens.

**Probado en una sola consola** (23.5.0, Atmosphère 1.12.2). Sin probar: instalar OpenPak y borrar Pando.

Instalar: copia `FuckOnline.nro` de la página de releases a `/switch/`.
