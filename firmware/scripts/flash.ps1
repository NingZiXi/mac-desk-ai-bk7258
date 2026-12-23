# Flash firmware/out to the board over the CH340N (UART0).
#   powershell -File firmware/scripts/flash.ps1 [-Fs] [-Port COM5]
#   -Fs  also write the prompt-tone file system (bk_0x6f9000.bin), only needed when prompts change.
# If serial_monitor.py is running it is asked to release the port while flashing.
param([switch]$Fs, [string]$Port)
$ErrorActionPreference = 'Stop'
$fw    = Split-Path -Parent $PSScriptRoot
$out   = Join-Path $fw 'out'
$tool  = Join-Path $fw 'tools\bkfil\BEKEN_BKFIL_V2.1.12.1_20250424\bk_loader.exe'
$pause = Join-Path $out 'serial_pause'
if (-not (Test-Path $tool)) { throw "bk_loader not found: $tool. Download Beken's BKFIL (V2.1.12.1) and unpack it into firmware\tools\bkfil." }
if (-not $Port) {
    $dev = Get-CimInstance Win32_PnPEntity | Where-Object { $_.PNPDeviceID -match 'VID_1A86' -and $_.Name -match '\((COM\d+)\)' } | Select-Object -First 1
    if (-not $dev) { throw 'CH340 serial port not found: is the board plugged in and switched on?' }
    $Port = [regex]::Match($dev.Name, 'COM\d+').Value
}
$num = $Port.Substring(3)
$images = @(@{ addr = '0x0'; file = 'all-app.bin' })
if ($Fs) { $images += @{ addr = '0x6f9000'; file = 'bk_0x6f9000.bin' } }

New-Item -ItemType File -Force $pause | Out-Null
Start-Sleep -Milliseconds 1500
try {
    foreach ($img in $images) {
        $bin = Join-Path $out $img.file
        $log = Join-Path $env:TEMP "bk_loader_$($img.file).txt"
        Write-Host "== $($img.file) -> $($img.addr) on $Port"
        # bk_loader writes progress with carriage returns; capture it to a file and show the summary lines.
        Start-Process -FilePath $tool -ArgumentList 'download','-p',$num,'-b','2000000','-s',$img.addr,'-i',$bin `
            -NoNewWindow -Wait -RedirectStandardOutput $log -RedirectStandardError "$log.err"
        $text = (Get-Content $log, "$log.err" -Raw) -replace "`r", "`n"
        $text -split "`n" | Where-Object { $_ -match 'Chip is|->pass|->fail|error|Finished' } | ForEach-Object { Write-Host $_ }
        if ($text -notmatch 'All Finished Successfully') { throw "bk_loader failed on $($img.file), see $log" }
    }
} finally {
    Remove-Item $pause -ErrorAction SilentlyContinue
}
