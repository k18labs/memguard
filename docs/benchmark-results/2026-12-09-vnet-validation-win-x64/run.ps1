param(
    [Parameter(Mandatory = $true)]
    [string] $VnetRoot,
    [Parameter(Mandatory = $true)]
    [string] $MemguardDllDirectory,
    [int] $RepeatCount = 100
)

$ErrorActionPreference = 'Stop'
$env:Path = $MemguardDllDirectory + ';' + $env:Path
$benchDir = Join-Path $VnetRoot 'target\allocator-comparison'
$systemExe = Join-Path $benchDir 'vnet-system.exe'
$memguardExe = Join-Path $benchDir 'vnet-memguard.exe'
$config = Join-Path $VnetRoot 'examples\production.toml'

foreach ($requiredFile in @($systemExe, $memguardExe, $config)) {
    if (-not (Test-Path -LiteralPath $requiredFile -PathType Leaf)) {
        throw "Required benchmark input not found: $requiredFile"
    }
}

function Invoke-Validation([string] $backend, [string] $exe) {
    $start = [System.Diagnostics.ProcessStartInfo]::new()
    $start.FileName = $exe
    $start.Arguments = 'validate "' + $config + '"'
    $start.WorkingDirectory = $VnetRoot
    $start.UseShellExecute = $false
    $start.RedirectStandardOutput = $true
    $start.RedirectStandardError = $true

    $clock = [System.Diagnostics.Stopwatch]::StartNew()
    $process = [System.Diagnostics.Process]::Start($start)
    $peakWorkingSetBytes = 0L
    do {
        $process.Refresh()
        $currentWorkingSetBytes = $process.WorkingSet64
        if ($currentWorkingSetBytes -gt $peakWorkingSetBytes) {
            $peakWorkingSetBytes = $currentWorkingSetBytes
        }
    } while (-not $process.WaitForExit(1))
    $stdout = $process.StandardOutput.ReadToEnd()
    $stderr = $process.StandardError.ReadToEnd()
    $clock.Stop()
    $process.Refresh()
    if ($peakWorkingSetBytes -eq 0) {
        $peakWorkingSetBytes = $null
    }

    $record = [pscustomobject] @{
        backend = $backend
        elapsed_ms = [Math]::Round($clock.Elapsed.TotalMilliseconds, 3)
        peak_working_set_bytes = $peakWorkingSetBytes
        exit_code = $process.ExitCode
        stdout = $stdout.Trim()
        stderr = $stderr.Trim()
    }
    $process.Dispose()
    return $record
}

foreach ($spec in @(
        @{ backend = 'system'; exe = $systemExe },
        @{ backend = 'memguard-balanced'; exe = $memguardExe }
    )) {
    $warmup = Invoke-Validation $spec.backend $spec.exe
    if ($warmup.exit_code -ne 0 -or $warmup.stdout -ne 'valid: production' -or $warmup.stderr) {
        throw "Warmup failed for $($spec.backend): $($warmup | ConvertTo-Json -Compress)"
    }
}

$raw = [System.Collections.Generic.List[object]]::new()
for ($pair = 1; $pair -le $RepeatCount; $pair++) {
    if (($pair % 2) -eq 1) {
        $order = @(
            @{ backend = 'system'; exe = $systemExe },
            @{ backend = 'memguard-balanced'; exe = $memguardExe }
        )
    } else {
        $order = @(
            @{ backend = 'memguard-balanced'; exe = $memguardExe },
            @{ backend = 'system'; exe = $systemExe }
        )
    }

    foreach ($spec in $order) {
        $record = Invoke-Validation $spec.backend $spec.exe
        $record | Add-Member -NotePropertyName pair -NotePropertyValue $pair
        if ($record.exit_code -ne 0 -or $record.stdout -ne 'valid: production' -or $record.stderr) {
            throw "Measurement failed for $($spec.backend): $($record | ConvertTo-Json -Compress)"
        }
        $raw.Add($record)
    }
}

$summary = foreach ($backend in @('system', 'memguard-balanced')) {
    $rows = @($raw | Where-Object backend -eq $backend)
    $times = @($rows | ForEach-Object elapsed_ms | Sort-Object)
    $workingSets = @($rows | ForEach-Object peak_working_set_bytes | Where-Object { $null -ne $_ } | Sort-Object)
    $middle = [int][Math]::Floor($rows.Count / 2)
    if (($rows.Count % 2) -eq 0) {
        $medianTime = ($times[$middle - 1] + $times[$middle]) / 2
    } else {
        $medianTime = $times[$middle]
    }
    $workingSetMiddle = [int][Math]::Floor($workingSets.Count / 2)
    if ($workingSets.Count -eq 0) {
        $medianWorkingSet = $null
    } elseif (($workingSets.Count % 2) -eq 0) {
        $medianWorkingSet = ($workingSets[$workingSetMiddle - 1] + $workingSets[$workingSetMiddle]) / 2
    } else {
        $medianWorkingSet = $workingSets[$workingSetMiddle]
    }
    $p95Index = [Math]::Ceiling(0.95 * $rows.Count) - 1
    $workingSetP95Index = [Math]::Ceiling(0.95 * $workingSets.Count) - 1
    [pscustomobject] @{
        backend = $backend
        runs = $rows.Count
        median_elapsed_ms = $medianTime
        p95_elapsed_ms = $times[$p95Index]
        working_set_samples = $workingSets.Count
        median_peak_working_set_bytes = $medianWorkingSet
        p95_peak_working_set_bytes = if ($workingSetP95Index -ge 0) { $workingSets[$workingSetP95Index] } else { $null }
    }
}

$os = Get-CimInstance Win32_OperatingSystem
$cpu = Get-CimInstance Win32_Processor | Select-Object -First 1 -ExpandProperty Name
$lockLine = Select-String -Path (Join-Path $VnetRoot 'Cargo.lock') `
    -Pattern 'git\+https://github.com/k18labs/memguard\?rev=' |
    Select-Object -First 1 -ExpandProperty Line
$memguardRevision = (($lockLine -split '#')[-1]).Trim('"')
$report = [pscustomobject] @{
    schema_version = 1
    created_utc = (Get-Date).ToUniversalTime().ToString('o')
    workload = 'vnet validate examples/production.toml'
    repetitions_per_backend = $RepeatCount
    warmups_per_backend = 1
    vnet_commit = (& git -C $VnetRoot rev-parse HEAD).Trim()
    memguard_commit = $memguardRevision
    rustc = ((& rustc +stable-x86_64-pc-windows-msvc -Vv) -join "`n")
    build_profile = 'release'
    memguard_profile = 'balanced'
    os = $os.Caption + ' build ' + $os.BuildNumber
    cpu = $cpu
    native_library_sha256 = (Get-FileHash (Join-Path $MemguardDllDirectory 'memguard.dll') -Algorithm SHA256).Hash
    binaries = @{
        system_sha256 = (Get-FileHash $systemExe -Algorithm SHA256).Hash
        memguard_sha256 = (Get-FileHash $memguardExe -Algorithm SHA256).Hash
    }
    summary = @($summary)
    raw_runs = $raw.ToArray()
}
$output = Join-Path $PSScriptRoot 'results.json'
$report | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $output -Encoding utf8
$summary | Format-Table -AutoSize
Write-Output "Saved raw results to $output"
