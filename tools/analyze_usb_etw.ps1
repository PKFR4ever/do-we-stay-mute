# Summarize Ampero One transfers in a private USB ETW trace without exporting packet data.
param(
    [Parameter(Mandatory = $true)]
    [string]$TracePath
)

$ErrorActionPreference = 'Stop'
$trace = Get-Item -LiteralPath $TracePath
if ($trace.Extension -ne '.etl') { throw 'Expected an .etl trace file.' }

$xmlPath = [IO.Path]::ChangeExtension($trace.FullName, '.xml')
& tracerpt $trace.FullName -of XML -o $xmlPath -y | Out-Null
if ($LASTEXITCODE -ne 0) { throw 'tracerpt could not decode the ETL file.' }

[xml]$document = Get-Content -LiteralPath $xmlPath -Raw
$events = @($document.Events.Event)

function Get-EventField($event, [string]$name) {
    $field = $event.EventData.Data | Where-Object { $_.Name -eq $name } | Select-Object -First 1
    if ($null -eq $field) {
        $field = $event.EventData.ComplexData.Data | Where-Object { $_.Name -eq $name } | Select-Object -First 1
    }
    if ($null -eq $field) { return $null }
    return $field.InnerText
}

$deviceEvents = @($events | Where-Object {
    $_.System.Provider.Name -eq 'Microsoft-Windows-USB-USBHUB3' -and
    [int]$_.System.EventID -eq 6 -and
    (Get-EventField $_ 'fid_DeviceInterfacePath') -match 'VID_84EF&PID_001F'
})
$handles = @($deviceEvents | ForEach-Object { Get-EventField $_ 'fid_UsbDevice' } | Sort-Object -Unique)
if ($handles.Count -ne 1) {
    throw "Expected one Ampero One device in USBHUB3 rundown; found $($handles.Count). Trace is not attributable to this device."
}
$deviceHandle = $handles[0]

$pipes = @{}
$endpointEvents = @($events | Where-Object {
    $_.System.Provider.Name -eq 'Microsoft-Windows-USB-UCX' -and
    [int]$_.System.EventID -eq 6 -and
    (Get-EventField $_ 'fid_UsbDevice') -eq $deviceHandle
})
foreach ($event in $endpointEvents) {
    $pipe = Get-EventField $event 'fid_PipeHandle'
    $address = Get-EventField $event 'fid_bEndpointAddress'
    $attributes = Get-EventField $event 'fid_bmAttributes'
    if ($pipe -and $address) {
        $pipes[$pipe] = [pscustomobject]@{ Address = $address; Attributes = $attributes }
    }
}
if ($pipes.Count -eq 0) { throw 'Ampero One was found, but no UCX endpoint mapping was recorded.' }

$transfers = @($events | Where-Object {
    $_.System.Provider.Name -eq 'Microsoft-Windows-USB-UCX' -and
    [int]$_.System.EventID -in 26, 27 -and
    (Get-EventField $_ 'fid_UsbDevice') -eq $deviceHandle
})
$rows = foreach ($event in $transfers) {
    $pipe = Get-EventField $event 'fid_PipeHandle'
    if (-not $pipes.ContainsKey($pipe)) { throw "Unmapped Ampero One pipe in transfer: $pipe" }
    $endpoint = $pipes[$pipe]
    [pscustomobject]@{
        EventID = [int]$event.System.EventID
        Address = $endpoint.Address
        Attributes = $endpoint.Attributes
        Length = [Convert]::ToInt32((Get-EventField $event 'fid_URB_TransferBufferLength'), 16)
        Status = Get-EventField $event 'fid_IRP_NtStatus'
    }
}

Write-Output 'Ampero One USB ETW summary (VID_84EF&PID_001F)'
Write-Output "Decoded events: $($events.Count); Ampero bulk/interrupt dispatches: $(($rows | Where-Object EventID -eq 26 | Measure-Object).Count)."
foreach ($pipe in ($pipes.Values | Sort-Object Address -Unique)) {
    $addressNumber = [Convert]::ToInt32($pipe.Address, 16)
    if ($addressNumber -eq 0) { continue }
    $direction = if (($addressNumber -band 0x80) -ne 0) { 'IN' } else { 'OUT' }
    $kind = if (([Convert]::ToInt32($pipe.Attributes, 16) -band 3) -eq 2) { 'bulk' } else { 'other' }
    $matching = @($rows | Where-Object Address -eq $pipe.Address)
    $starts = @($matching | Where-Object EventID -eq 26)
    $completions = @($matching | Where-Object EventID -eq 27)
    $successful = @($completions | Where-Object Status -eq '0x0')
    $bytes = ($starts | Measure-Object Length -Sum).Sum
    if ($null -eq $bytes) { $bytes = 0 }
    Write-Output ("Endpoint {0} {1} {2}: {3} dispatches, {4} successful/{5} completions, {6} requested bytes." -f $pipe.Address, $direction, $kind, $starts.Count, $successful.Count, $completions.Count, $bytes)
}
Write-Output 'This summary reads transfer metadata only; it does not decode packet bytes.'
Write-Output "Private decoded XML: $xmlPath"
