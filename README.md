# Virtual Bill Printer

A virtual 80mm receipt printer for Windows. It listens on TCP port 9100 like a real network printer and shows each bill on screen, so you can check receipts without using paper.

Written in plain C and Win32. One small `virtual-bill.exe`, nothing to install.

<p align="center"><img src="docs/images/printing.gif" width="360" alt="A bill rising out of the virtual printer while it prints"></p>

## Features

- Works with any ESC/POS driver through a Standard TCP/IP port. Tested with output from the CPP-3100, CPP-3000 and TP805L drivers.
- Text, images, barcodes, QR codes, paper cut and printer status replies.
- Paper rises out of the printer while a bill is printing.
- Several printers at once, each with its own name and port.
- English and Vietnamese UI.

## Getting started

1. Build with `build.bat` (see [Development](#development)) and run `virtual-bill.exe`. The IP address and port are shown at the top.
2. In Windows, open *Printer properties → Ports → Add Port → Standard TCP/IP Port → New Port*.
   - IP: `127.0.0.1` when printing from the same computer, otherwise the address shown in the app.
   - If Windows asks for a device type, choose *Generic Network Card*.
   - Under *Configure Port*, choose **Raw**, enter the port shown in the app (**9100** by default) and turn off *SNMP Status Enabled*.
3. To print from other computers on the LAN, allow the app through the firewall. In PowerShell as administrator:

   ```powershell
   New-NetFirewallRule -DisplayName "Virtual Bill" -Direction Inbound -Protocol TCP -Program "C:\path\to\virtual-bill.exe" -RemoteAddress LocalSubnet -Action Allow -Profile Any
   ```

4. Print. The bill comes out of the printer at the bottom of the window. The light blinks while printing and turns red if the port cannot be opened.

## Several printers

<img src="docs/images/printers.png" width="720" alt="Two printers side by side: the front desk on port 9100 and the kitchen on port 9101">

Use the **⋮** menu to clone a printer, change its name and port, delete it, or open another one. Names and ports must be unique. Every printer runs in its own window.

| Menu | Clone |
|---|---|
| <img src="docs/images/menu.png" alt="Printer menu"> | <img src="docs/images/clone.png" alt="Clone dialog with name and port"> |

`virtual-bill.exe` opens all saved printers, `virtual-bill.exe 2` opens only number 2. Settings are stored in `%LOCALAPPDATA%\VirtualBill\profiles.ini`. After changing a port, change it in the Windows printer port too.

## Reading bills

A finished bill is cut and lifted off the printer. If it is taller than the window, the view scrolls up to its first line.

The newest bill is next to the printer, older ones are above it. Scroll with the wheel, by dragging, or with the arrow keys. Widen the window to zoom in.

A bill ends when the paper is cut or the connection closes. The last 100 bills are kept in memory and are lost when the window closes.

## Not supported yet

58mm paper, saving bills to a file, TCVN3 text, label printers (TSPL), PDF417, and the UPC-E, CODABAR and CODE93 barcodes. Logos stored inside a real printer are shown as a text placeholder.

## Development

Requires MinGW-w64 gcc: `winget install BrechtSanders.WinLibs.POSIX.UCRT`.

| Command | |
|---|---|
| `build.bat` | builds `virtual-bill.exe` |
| `build.bat test` | builds and runs the tests |
| `build\print-test.exe job.prn outdir` | renders a captured print job to `.bmp` |

The code is a single translation unit; includes are relative to `src/`.

| Path in `src/` | |
|---|---|
| `core/` | startup, saved printers, window, drawing |
| `network/` | TCP server and byte stream |
| `printer/` | ESC/POS commands (`escpos.c`), text, images, barcodes, paper |
| `res/` | dialog and manifest |
| `tests/` | tests |
| `third_party/qrcodegen/` | [QR Code generator](https://www.nayuki.io/page/qr-code-generator-library) by Project Nayuki, MIT |

See [CONTRIBUTING.md](CONTRIBUTING.md) to get involved.

## License

[PolyForm Noncommercial 1.0.0](LICENSE.md). You may use, change and share this project for any noncommercial purpose. Commercial use needs permission from the author. The QR code library keeps its own MIT license.
