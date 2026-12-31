# Virtual Bill Printer: ESC/POS and TSPL thermal printer emulator

[![build](https://github.com/Illya1123/virtual-thermal-printer-emulator/actions/workflows/build.yml/badge.svg?branch=main)](https://github.com/Illya1123/virtual-thermal-printer-emulator/actions/workflows/build.yml)

A virtual thermal printer for Windows and Linux. It listens on TCP port 9100 like a real network receipt or label printer and shows every bill on screen, so you can test a POS system, a printer driver or your own ESC/POS code without a printer and without paper.

Written in plain C, with Win32 on Windows and GTK 3 on Linux.

<p align="center"><img src="docs/images/printing.gif" width="360" alt="A bill rising out of the virtual printer while it prints"></p>

## Features

- Works with any ESC/POS driver through a Standard TCP/IP port. Tested with output from the CPP-3100, CPP-3000 and TP805L drivers.
- 80mm and 58mm receipts (ESC/POS), and labels (TSPL).
- Text, images, stored logos, paper cut and printer status replies. Vietnamese text in Unicode, Windows-1258 and TCVN3.
- Barcodes: CODE128, CODE39, CODE93, EAN, UPC-A, UPC-E, ITF, CODABAR, QR and PDF417.
- Bills can be saved as PNG images, by hand or automatically, in a folder you choose.
- Network (TCP port 9100) and virtual USB connection.
- Limit who can print: by address, computer name, or only through the Windows printer driver.
- Paper rises out of the printer while a bill is printing.
- Several printers at once, each with its own name, port and paper.
- A window can stay on top of other apps.
- English and Vietnamese UI, switched in the **⋮** menu without a restart.

## Getting started

### Windows

1. Run `setup-<version>.exe` from the [latest release](https://github.com/Illya1123/virtual-thermal-printer-emulator/releases/latest), or build `virtual-bill.exe` yourself (see [Development](#development)). The setup can also open the Windows Firewall for other computers on the LAN. The IP address and port are shown at the top of the app.
2. Open *Printer properties → Ports → Add Port → Standard TCP/IP Port → New Port*.
   - IP: `127.0.0.1` when printing from the same computer, otherwise the address shown in the app.
   - If Windows asks for a device type, choose *Generic Network Card*.
   - Under *Configure Port*, choose **Raw**, enter the port shown in the app (**9100** by default) and turn off *SNMP Status Enabled*.
3. Print. The bill comes out of the printer at the bottom of the window. The light blinks while printing and turns red if the port cannot be opened.

Without the setup, allow the app through the firewall in PowerShell as administrator:

```powershell
New-NetFirewallRule -DisplayName "Virtual Bill" -Direction Inbound -Protocol TCP -Program "C:\path\to\virtual-bill.exe" -RemoteAddress LocalSubnet -Action Allow -Profile Any
```

### Linux

Download the package for your system from the [latest release](https://github.com/Illya1123/virtual-thermal-printer-emulator/releases/latest).

**Debian 12, Ubuntu 22.10 or newer:** install the `.deb`, then start *Virtual Bill Printer* from the application menu.

```sh
sudo apt install ./virtual-bill_*_amd64.deb
```

**Other distributions** with GTK 3 and glibc 2.36 or newer: unpack the `.tar.gz`.

```sh
tar xf virtual-bill-*-linux-x86_64.tar.gz
./virtual-bill-*/virtual-bill
```

Or build it yourself:

```sh
sudo apt install gcc make pkg-config libgtk-3-dev   # Debian, Ubuntu
make && sudo make install
virtual-bill
```

Point your app at port 9100 of this computer, or add a raw CUPS printer:

```sh
sudo lpadmin -p VirtualBill -E -v socket://127.0.0.1:9100 -m raw
```

## Several printers

<img src="docs/images/printers.png" width="720" alt="Two printers side by side: the front desk on port 9100 and the kitchen on port 9101">

Use the **⋮** menu to clone a printer, change its name, port and paper, delete it, or open another one. Names and ports must be unique. Every printer runs in its own window.

| Menu | Printer settings |
|---|---|
| <img src="docs/images/menu.png" alt="Printer menu"> | <img src="docs/images/clone.png" alt="Settings dialog with name, port, paper, who can print and USB"> |

`virtual-bill` opens all saved printers, `virtual-bill 2` opens only number 2. Settings are stored in `%LOCALAPPDATA%\VirtualBill` on Windows and `~/.config/virtual-bill` on Linux. After changing a port, change it in the Windows printer port too.

**Always on top** keeps a printer above other windows. Each printer remembers it. Wayland does not let apps do this, use the window menu of your desktop there.

## Who can print

By default every computer that reaches the port can print. To limit it, fill in **⋮ → Printer settings → Who can print**. Separate entries with commas; a sender needs to match one of them.

| Entry | Lets in |
|---|---|
| `192.168.1.20` | one computer |
| `192.168.1.0/24` | a range of addresses |
| `127.0.0.1` | every program on this computer |
| `POS-01` | the computer with this name, if your network can resolve it |
| `driver` | the print spooler of this computer (Windows, or CUPS on Linux), so only jobs that go through a printer driver |

Everyone else is disconnected before printing anything, and the app shows the address it blocked. The network does not tell whether another computer used a driver, so list those computers by address. This is a filter for a trusted network, not a login: addresses can be faked.

The USB connection is not affected, only this computer can use it.

## USB

The printer can also be plugged in as a virtual USB printer. Windows then creates a `USB001` style port for it, for drivers and programs that only work with USB printers.

**Windows**

1. Install the USB/IP driver [usbip-win2](https://github.com/vadimgrn/usbip-win2/releases/latest). It is a separate open source project, signed by Microsoft. Its setup restarts the USB hubs, so mouse, keyboard and USB disks stop for a moment: save your work first.
2. Turn on **⋮ → Printer settings → Also connect as a USB printer**. The top of the app shows **+ USB** when it is plugged in.
3. Open *Printer properties → Ports* of your driver and choose the new port *Virtual printer port for USB*.

**Linux:** install `usbip` (Debian: `usbip`, Ubuntu: `linux-tools-generic`) and turn on the same option. It asks for the administrator password, because only root can plug in the device. The printer appears as `/dev/usb/lp0` and in CUPS.

Closing the app unplugs the printer, opening it plugs it back into the same port. USB does not say where a print job ends, so a bill that is not cut counts as finished after 5 seconds without data.

## Paper

<img src="docs/images/paper.png" width="720" alt="A 58mm kitchen bill next to a label printer">

Choose the paper under **⋮ → Printer settings**. It applies from the next print job.

- **80mm** and **58mm receipts** understand ESC/POS.
- **Labels** understand TSPL, 203 dpi, up to 108mm wide. Labels that are sent as an image by a Windows driver use the `BITMAP` command.

For TCVN3 text, select code page 30 (`ESC t 30`), or 31 for the capital letter font. Uploaded logos are kept after a restart, like in a real printer.

## Reading bills

A finished bill is cut and lifted off the printer. If it is taller than the window, the view scrolls up to its first line.

The newest bill is next to the printer, older ones are above it. Scroll with the wheel, by dragging, or with the arrow keys. Drag a corner of the window to zoom; it keeps the shape of a phone and cannot be maximized.

A bill ends when the paper is cut or the connection closes. The last 100 bills are kept in memory and are lost when the window closes.

To keep them, use **⋮ → Save bills as images**, or turn on **Save every bill automatically** for all printers. The PNG files go to `Pictures/Virtual Bill/<printer name>`. **Folder for saved bills** changes the place for all printers; each one gets its own folder in it.

## Not supported yet

ZPL and EPL labels, downloaded fonts, and in TSPL compressed bitmaps, stored files (`PUTBMP`, `DOWNLOAD`) and `DIRECTION`.

## Development

Windows needs MinGW-w64 gcc (`winget install BrechtSanders.WinLibs.POSIX.UCRT`), and [Inno Setup 6](https://jrsoftware.org/isinfo.php) for the installer. Linux needs the packages above.

| Windows | Linux | |
|---|---|---|
| `build.bat` | `make` | builds the app |
| `build.bat test` | `make test` | builds and runs the tests |
| `build.bat setup` | `make dist deb` | builds the release files in `dist/` |
| `build\print-test.exe job.prn outdir 80` | `build/print-test job.prn outdir 80` | renders a captured print job to `.png`; paper `80`, `58` or `1` for labels |

The code is a single translation unit; includes are relative to `src/`.

| Path in `src/` | |
|---|---|
| `core/` | commands, saved printers, drawing, saved bills |
| `platform/` | window, menu and system calls of each OS |
| `language/` | UI text, one file per language |
| `network/` | TCP server, allow list, USB/IP device, byte stream |
| `printer/` | ESC/POS (`escpos.c`), TSPL (`tspl.c`), text, images, logos, barcodes, paper |
| `res/` | dialog and manifest |
| `tests/` | tests |
| `third_party/qrcodegen/` | [QR Code generator](https://www.nayuki.io/page/qr-code-generator-library) by Project Nayuki, MIT |
| `third_party/pdf417/` | symbol table of [pdf417-py](https://github.com/ihabunek/pdf417-py), MIT |

To publish a release, tag a commit on `main`. GitHub Actions takes the version from the tag, tests, builds and creates the release with the files for Windows and Linux:

```sh
git push origin main
git tag v1.2.0 && git push origin v1.2.0
```

`VERSION` only names the files of local builds.

See [CONTRIBUTING.md](CONTRIBUTING.md) to get involved.

## License

[PolyForm Noncommercial 1.0.0](LICENSE.md). You may use, change and share this project for any noncommercial purpose. Commercial use needs permission from the author. The libraries in `third_party/` keep their own MIT licenses.
