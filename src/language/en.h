// English. Every text of the app starts here, other languages translate this list.
// Keep %d, %ls and %hs in the same order.

// Window
TEXT_LINE(ClearAll, L"Clear all")
TEXT_LINE(Ready, L"● Ready   %hs : %d")
TEXT_LINE(PortInUse, L"✖ Port %d is in use by another program")
TEXT_LINE(PortFailed, L"✖ Could not open port %d (error %d)")
TEXT_LINE(PortError, L"Port error")
TEXT_LINE(PortNumber, L"Port %d")
TEXT_LINE(Printing, L"Printing…")
TEXT_LINE(BillTitle, L"Bill #%d   %02d:%02d:%02d   from %hs%ls")
TEXT_LINE(BillPrinting, L"   printing…")
TEXT_LINE(NoBills, L"No bills yet\n\nAdd a printer on a Standard TCP/IP Port\nwith the IP above, protocol Raw, port %d")

// Menu
TEXT_LINE(Closed, L" (closed)")
TEXT_LINE(MenuClone, L"Clone this printer…")
TEXT_LINE(MenuSettings, L"Printer settings…")
TEXT_LINE(MenuDelete, L"Delete this printer…")
TEXT_LINE(MenuSave, L"Save bills as images")
TEXT_LINE(MenuAutoSave, L"Save every bill automatically")
TEXT_LINE(MenuOnTop, L"Always on top")

// Printer settings, & marks the Alt key
TEXT_LINE(CloneTitle, L"Clone printer")
TEXT_LINE(SettingsTitle, L"Printer settings")
TEXT_LINE(NameLabel, L"Printer &name")
TEXT_LINE(PortLabel, L"&Port (each printer needs its own)")
TEXT_LINE(PaperLabel, L"P&aper")
TEXT_LINE(Paper80, L"80mm receipts")
TEXT_LINE(Paper58, L"58mm receipts")
TEXT_LINE(PaperLabels, L"Labels (TSPL)")
TEXT_LINE(Save, L"Save")
TEXT_LINE(Cancel, L"Cancel")
TEXT_LINE(NameMissing, L"Enter a printer name.")
TEXT_LINE(NameTaken, L"A printer named \"%ls\" already exists. Choose another name.")
TEXT_LINE(PortRange, L"Port must be between 1 and 65535.")
TEXT_LINE(PortTaken, L"Port %d already belongs to \"%ls\". Choose another port.")
TEXT_LINE(TooManyPrinters, L"The limit of %d printers has been reached.")
TEXT_LINE(SettingsNotSaved, L"Could not write the settings file.")

// Messages
TEXT_LINE(OpenFailed, L"Could not open this printer.")
TEXT_LINE(CloneNotOpened, L"The clone was saved, but its window could not be opened.")
TEXT_LINE(ConfirmDelete, L"Delete \"%ls\" (port %d)?\nThe bills shown in this window will be lost too.")
TEXT_LINE(SaveFailed, L"Could not save the bills.")
TEXT_LINE(AutoSaveFailed, L"Could not save the bills. Automatic saving is off until the next start.")

// Printed on the bill in place of something that cannot be printed
TEXT_LINE(BarcodeInvalid, L"[Barcode: invalid data]")
TEXT_LINE(BarcodeTooWide, L"[Barcode wider than paper]")
TEXT_LINE(QrTooLong, L"[QR: data too long]")
TEXT_LINE(QrTooWide, L"[QR wider than paper]")
TEXT_LINE(Pdf417TooBig, L"[PDF417 does not fit]")
TEXT_LINE(Code2dUnsupported, L"[2D code: not supported]")
TEXT_LINE(LogoMissing, L"[Logo not uploaded to this printer]")
