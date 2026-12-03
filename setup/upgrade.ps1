param([string]$InstallDir, [string]$Package, [string]$Digest, [string]$FromVersion, [string]$ToVersion, [int]$LauncherPid)
$ErrorActionPreference = 'Stop'
$work = Split-Path -LiteralPath $Package
$ready = Join-Path $work 'ready'
$stage = Join-Path $InstallDir ('.terra-upgrade-' + [guid]::NewGuid())
$payload = Join-Path $stage 'app'
$backup = Join-Path $stage 'backup'
$launcher = Join-Path $InstallDir 'Terra Diver Enhanced Edition.exe'
$applied = New-Object 'System.Collections.Generic.List[string]'
$owned = $false
$keepBackup = $false
$mutex = New-Object System.Threading.Mutex($false, 'Local\TerraDiverEnhancedUpgrade')
try {
    try { $owned = $mutex.WaitOne(0) } catch [System.Threading.AbandonedMutexException] { $owned = $true }
    if (!$owned) { throw 'Another launcher is installing an update.' }
    if ((Get-Content -LiteralPath (Join-Path $InstallDir 'VERSION') -Raw).Trim() -ne $FromVersion) {
        throw 'Your installation changed. Reopen the launcher.'
    }
    if ((Get-FileHash -LiteralPath $Package -Algorithm SHA256).Hash -ne $Digest) {
        throw 'The update failed its integrity check.'
    }
    [void][IO.Directory]::CreateDirectory($payload)
    # NSIS requires /D to be last and unquoted, including for locations with spaces.
    $installer = Start-Process -FilePath $Package -ArgumentList "/S /STAGE /D=$payload" -Wait -PassThru
    if ($installer.ExitCode -ne 0 -or (Get-Content -LiteralPath (Join-Path $payload 'VERSION') -Raw).Trim() -ne $ToVersion) {
        throw 'Could not stage the update. Check free space and try again.'
    }
    foreach ($file in @('Terra Diver Enhanced Edition.exe', 'SDL3.dll', 'Game\TerraDiver.exe', 'Game\TerraDiverSTV.exe', 'Uninstall.exe')) {
        if (!(Test-Path -LiteralPath (Join-Path $payload $file) -PathType Leaf)) { throw 'The update package is incomplete.' }
    }
    $parent = Get-Process -Id $LauncherPid
    $null = $parent.Handle
    [IO.File]::WriteAllText($ready, '')
    $parent.WaitForExit()
    foreach ($file in Get-ChildItem -LiteralPath $payload -Recurse -File) {
        $relative = $file.FullName.Substring($payload.Length + 1)
        $target = Join-Path $InstallDir $relative
        $previous = Join-Path $backup $relative
        [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($target))
        if ([IO.File]::Exists($target)) {
            [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($previous))
            [IO.File]::Replace($file.FullName, $target, $previous)
        } else { [IO.File]::Move($file.FullName, $target) }
        $applied.Add($relative)
    }
    Start-Process -FilePath $launcher -WorkingDirectory $InstallDir
    $key = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\TerraDiverPlaytest'
    if ((Get-ItemProperty -LiteralPath $key -ErrorAction SilentlyContinue).InstallLocation -eq $InstallDir) {
        Set-ItemProperty -LiteralPath $key -Name DisplayVersion -Value $ToVersion -ErrorAction SilentlyContinue
    }
} catch {
    $reason = $_.Exception.Message
    if (!(Test-Path -LiteralPath $ready)) {
        [IO.File]::WriteAllText((Join-Path $work 'error.txt'), $reason)
    } else {
        $applied.Reverse()
        try {
            foreach ($relative in $applied) {
                $target = Join-Path $InstallDir $relative
                $previous = Join-Path $backup $relative
                if ([IO.File]::Exists($previous)) {
                    # Windows PowerShell converts $null to an empty string for a .NET string parameter.
                    [IO.File]::Replace($previous, $target, [System.Management.Automation.Language.NullString]::Value)
                }
                else { [IO.File]::Delete($target) }
            }
            Start-Process -FilePath $launcher -WorkingDirectory $InstallDir
        } catch { $keepBackup = $true; $reason += " Recovery files are in $stage." }
        Add-Type -AssemblyName System.Windows.Forms
        [void][Windows.Forms.MessageBox]::Show("Upgrade failed. $reason", 'Terra Diver Enhanced Edition')
    }
    exit 1
} finally {
    if (!$keepBackup -and (Test-Path -LiteralPath $stage)) { Remove-Item -LiteralPath $stage -Recurse -Force }
    if ($owned) { $mutex.ReleaseMutex() }
    $mutex.Dispose()
    if (Test-Path -LiteralPath $ready) {
        foreach ($path in @($Package, $ready, $PSCommandPath)) { [IO.File]::Delete($path) }
        [IO.Directory]::Delete($work)
    }
}
