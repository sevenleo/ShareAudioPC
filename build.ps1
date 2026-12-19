param([string]$BuildType = 'release')

$ErrorActionPreference = 'Stop'
if ($BuildType -in 'help', '--help', '-h') {
    Write-Host 'Usage: build.bat [release|debug] (default: release)'
    exit 0
}
if ($BuildType -notin 'release', 'debug' -or $args.Count -gt 0) {
    Write-Host '[ERROR] Usage: build.bat [release|debug]'
    exit 1
}

Set-Location -LiteralPath $PSScriptRoot
$preset = 'windows-' + $BuildType.ToLowerInvariant()
$buildDir = Join-Path $PSScriptRoot "build\$preset"
$stage = 'prerequisites'

function Invoke-BuildStep([string]$name, [scriptblock]$command) {
    Write-Host "[BUILD] $name"
    & $command
    if ($LASTEXITCODE -ne 0) { throw "$name failed (exit $LASTEXITCODE)." }
}

try {
    Get-Command cmake, ctest -ErrorAction Stop | Out-Null
    $running = @(Get-Process -Name shareaudio_gui -ErrorAction SilentlyContinue)
    $stage = 'GUI shutdown'
    foreach ($process in $running) {
        if ($process.HasExited) { continue }
        Write-Host "[BUILD] Requesting normal GUI shutdown (PID $($process.Id))"
        try {
            $event = [Threading.EventWaitHandle]::OpenExisting("Local\ShareAudioLite.Stop.$($process.Id)")
            try { $event.Set() | Out-Null } finally { $event.Dispose() }
        } catch [Threading.WaitHandleCannotBeOpenedException] {
            $process.CloseMainWindow() | Out-Null
        }
        if (!$process.WaitForExit(10000)) {
            $process.CloseMainWindow() | Out-Null
            if (!$process.WaitForExit(5000)) { throw 'GUI did not exit normally. Select Exit in its tray menu and retry.' }
        }
    }

    $stage = 'configuration and compilation'
    Invoke-BuildStep 'Configure' { cmake --preset $preset }
    Invoke-BuildStep 'Compile' { cmake --build --preset $preset --parallel 4 }
    $stage = 'tests'
    $testAppData = Join-Path $buildDir 'test-appdata'
    Invoke-BuildStep 'Prepare test state' { cmake -E make_directory $testAppData }
    Invoke-BuildStep 'Tests' { cmake -E env "APPDATA=$testAppData" ctest --test-dir $buildDir --output-on-failure }

    $stage = 'installation'
    Write-Host '[BUILD] Install and smoke check'
    $destination = $null
    cmake --install $buildDir --config $BuildType | ForEach-Object {
        Write-Host $_
        if ($_ -match '^-- ShareAudio package destination: (.+)$') { $destination = $Matches[1] }
    }
    if ($LASTEXITCODE -ne 0) { throw "Installation failed (exit $LASTEXITCODE)." }
    if (!$destination) { throw 'Installer did not report the package destination.' }
    $gui = Join-Path $destination 'shareaudio_gui.exe'
    if (!(Test-Path -LiteralPath $gui -PathType Leaf)) { throw "Missing installed GUI: $gui" }
    Write-Host "PACKAGE_DIR=$destination"
    if ($running.Count -gt 0) {
        $stage = 'GUI restart'
        Write-Host '[BUILD] Restarting the installed GUI'
        $restarted = Start-Process -FilePath $gui -WorkingDirectory $destination -PassThru
        if ($restarted.WaitForExit(1000)) { throw "GUI exited during restart (exit $($restarted.ExitCode))." }
    }
    Write-Host "[SUCCESS] $BuildType build completed."
    exit 0
} catch {
    Write-Host "[ERROR] $stage - $($_.Exception.Message)"
    exit 1
}
