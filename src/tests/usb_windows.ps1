# Prints through a real USB printer port. Installs a driver, so only for throwaway machines such as CI.
$ErrorActionPreference = 'Stop'
$setup = "$env:TEMP\usbip.exe"
Invoke-WebRequest 'https://github.com/vadimgrn/usbip-win2/releases/download/v.0.9.8.1/USBip-0.9.8.1-x64.exe' -OutFile $setup
if ((Get-FileHash $setup).Hash -ne '38cad6d4432b52d5bb9409d9ad03b72fdffc4ada4cd3a48fbeca1a2752a8518a') { throw 'unexpected driver file' }
$p = Start-Process $setup '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART' -PassThru
if (!$p.WaitForExit(180000)) { throw 'the driver setup hangs' }
"driver setup: $($p.ExitCode)"

$env:LOCALAPPDATA = "$PWD\build\usb"
New-Item -ItemType Directory -Force "$env:LOCALAPPDATA\VirtualBill" | Out-Null
$ini = "$env:LOCALAPPDATA\VirtualBill\profiles.ini"
[IO.File]::WriteAllText($ini, "[app]`r`nautosave=1`r`n[1]`r`nname=UsbTest`r`nport=9100`r`nusb=1`r`nallow=driver`r`n", [Text.Encoding]::Unicode)
$pictures = Join-Path ([Environment]::GetFolderPath('MyPictures')) 'Virtual Bill\UsbTest'
function WaitFor($what, $seconds, $test) {
    for ($i = 0; $i -lt $seconds * 2; $i++) { $x = & $test; if ($x) { return $x }; Start-Sleep -Milliseconds 500 }
    & "$env:ProgramFiles\USBip\usbip.exe" port
    Get-PnpDevice -PresentOnly | Where-Object InstanceId -match 'USBPRINT|VID_0525|USBIP' | Format-Table -Auto Status, Class, FriendlyName, InstanceId | Out-String -Width 200
    throw "no $what"
}
$app = Start-Process .\virtual-bill.exe -PassThru
$port = WaitFor 'USB port' 40 { Get-PrinterPort | Where-Object Name -match '^USB\d+$' | Select-Object -First 1 }
"port: $($port.Name) $($port.Description)"
Get-PnpDevice -PresentOnly | Where-Object InstanceId -match 'USBPRINT|VID_0525' | ForEach-Object { "$($_.Status) $($_.FriendlyName) $($_.InstanceId)" }

Add-PrinterDriver 'Generic / Text Only'
Add-Printer 'Bill USB' -DriverName 'Generic / Text Only' -PortName $port.Name
'printed over USB' | Out-Printer 'Bill USB'
$file = WaitFor 'bill from USB' 40 { Get-ChildItem $pictures -Filter *.png -ErrorAction SilentlyContinue | Select-Object -First 1 }
"USB bill: $($file.Name) $($file.Length)"

# allow=driver: the spooler may print over TCP, this script may not
$c = New-Object Net.Sockets.TcpClient '127.0.0.1', 9100
$c.ReceiveTimeout = 5000
$s = $c.GetStream()
try { $s.Write([byte[]](16, 4, 1), 0, 3); $n = $s.Read((New-Object byte[] 1), 0, 1) } catch { $n = 0 }
if ($n) { throw 'a program got past allow=driver' }
Add-PrinterPort 'BillTcp' -PrinterHostAddress 127.0.0.1 -PortNumber 9100
Add-Printer 'Bill TCP' -DriverName 'Generic / Text Only' -PortName 'BillTcp'
'printed over TCP' | Out-Printer 'Bill TCP'
$null = WaitFor 'bill from the spooler' 40 { @(Get-ChildItem $pictures -Filter *.png).Count -ge 2 }
'allow=driver OK'

# closing the app unplugs the printer, opening it plugs it back into the same port
Stop-Process $app
$null = WaitFor 'unplugging' 30 { !(Get-PnpDevice -PresentOnly | Where-Object InstanceId -match 'VID_0525') }
$app = Start-Process .\virtual-bill.exe -PassThru
$null = WaitFor 'second plug' 40 { Get-PnpDevice -PresentOnly | Where-Object InstanceId -match '^USBPRINT' }
'again' | Out-Printer 'Bill USB'
$null = WaitFor 'bill after a restart' 40 { @(Get-ChildItem $pictures -Filter *.png).Count -ge 3 }
"ports: $((Get-PrinterPort | Where-Object Name -match '^USB\d+$').Name -join ' ')"
Copy-Item "$pictures\*.png" build\usb
Stop-Process $app
'USB OK'
