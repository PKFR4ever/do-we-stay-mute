# Capture a bounded Windows USB ETW trace while the Ampero One is connected.
# Trace permissions depend on the Windows session. Raw traces stay under ignored build/.
param(
    [ValidateRange(1, 120)]
    [int]$Seconds = 30
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root 'build'
$probe = Join-Path $build 'Debug\device_probe.exe'
if (-not (Test-Path -LiteralPath $probe)) {
    throw 'Build device_probe.exe first (Debug configuration).'
}

Write-Output 'Checking Ampero MIDI endpoints before capture...'
& $probe --check-open-ampero
if ($LASTEXITCODE -ne 0) {
    throw 'Ampero One is not connected on both MIDI endpoints; no trace started.'
}

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$trace = Join-Path $build "ampero-usb-$stamp.etl"
if (Test-Path -LiteralPath $trace) {
    throw "Trace already exists: $trace"
}
$session = "dwsmAmpero-$PID"

Write-Output 'The trace may include traffic from other USB devices. Keep the ETL private.'
Write-Output 'Press Enter here when ready; a local five-second countdown will begin.'
if ($null -eq [Console]::ReadLine()) {
    throw 'No local start key received; no trace started.'
}
for ($remaining = 5; $remaining -ge 1; --$remaining) {
    Write-Output "Capturing in $remaining..."
    Start-Sleep -Seconds 1
}

$started = $false
try {
    & logman start $session -p Microsoft-Windows-USB-USBXHCI 0x8101 4 -o $trace -ets
    if ($LASTEXITCODE -ne 0) {
        throw 'Could not start USB ETW trace. Try an elevated PowerShell terminal.'
    }
    $started = $true
    & logman update trace $session -p Microsoft-Windows-USB-UCX 0x8101 4 -ets
    if ($LASTEXITCODE -ne 0) { throw 'Could not add UCX provider.' }
    & logman update trace $session -p Microsoft-Windows-USB-USBHUB3 0x8101 4 -ets
    if ($LASTEXITCODE -ne 0) { throw 'Could not add USBHUB3 provider.' }
    Write-Output "CAPTURING NOW for $Seconds second(s): switch existing presets in Ampero Editor; do not save."
    Start-Sleep -Seconds $Seconds
} finally {
    if ($started) {
        & logman stop $session -ets
        if ($LASTEXITCODE -ne 0) {
            Write-Warning "Could not stop ETW session $session; stop it manually with logman."
        }
    }
}

Write-Output 'Checking Ampero MIDI endpoints after capture...'
& $probe --check-open-ampero
if ($LASTEXITCODE -ne 0) {
    throw "Ampero One disappeared during capture. Trace cannot establish its traffic: $trace"
}
$file = Get-Item -LiteralPath $trace
Write-Output "Capture complete: $($file.FullName) ($($file.Length) bytes)."
