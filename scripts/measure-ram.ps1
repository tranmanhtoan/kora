param(
    [Parameter(Mandatory = $true)][string]$Probe,
    [string]$RuntimeDir
)

$ErrorActionPreference = 'Stop'
if ($RuntimeDir) { $env:PATH = "$RuntimeDir;$env:PATH" }
$env:QT_QPA_PLATFORM = 'windows'

$info = New-Object System.Diagnostics.ProcessStartInfo
$info.FileName = (Resolve-Path $Probe).Path
$info.UseShellExecute = $false
$info.RedirectStandardOutput = $true
$info.StandardOutputEncoding = [System.Text.Encoding]::UTF8
$process = [System.Diagnostics.Process]::Start($info)

$samples = @{ idle = @(); scroll = @() }
$phase = ''
$line = $process.StandardOutput.ReadLineAsync()
try {
    while ($true) {
        if ($line.IsCompleted) {
            $text = $line.Result
            if ($null -eq $text) { break }
            if ($text -like 'PHASE *') { $phase = $text.Substring(6) } else { Write-Output $text }
            $line = $process.StandardOutput.ReadLineAsync()
            continue
        }
        if ($samples.ContainsKey($phase)) {
            $counter = Get-CimInstance Win32_PerfRawData_PerfProc_Process -Filter "IDProcess=$($process.Id)"
            if ($counter) { $samples[$phase] += $counter.WorkingSetPrivate / 1MB }
        }
        Start-Sleep -Milliseconds 250
    }
} finally {
    if (-not $process.HasExited) { $process.Kill() }
    $process.WaitForExit()
}
if ($process.ExitCode -ne 0) { throw "probe exited with code $($process.ExitCode)" }

foreach ($name in 'idle', 'scroll') {
    if ($samples[$name].Count -eq 0) { throw "no samples for $name" }
    $sorted = @($samples[$name] | Sort-Object)
    '{0}: private working set median {1:N0} MB, min {2:N0} MB, max {3:N0} MB ({4} samples)' -f $name,
        $sorted[[int][math]::Floor($sorted.Count / 2)], $sorted[0], $sorted[-1], $sorted.Count
}

$os = Get-CimInstance Win32_OperatingSystem
$cpu = Get-CimInstance Win32_Processor | Select-Object -First 1
$gpus = (Get-CimInstance Win32_VideoController | ForEach-Object { "$($_.Name) (driver $($_.DriverVersion))" }) -join '; '
"OS: $($os.Caption) $($os.Version)"
"CPU: $($cpu.Name.Trim()), $($cpu.NumberOfLogicalProcessors) threads"
'RAM: {0:N1} GB' -f ($os.TotalVisibleMemorySize / 1MB)
"GPU: $gpus"
