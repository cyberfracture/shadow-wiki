[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$SetupExe,
    [Parameter(Mandatory)][string]$StageDir
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$SetupExe = (Get-Item -LiteralPath $SetupExe).FullName
$StageDir = (Get-Item -LiteralPath $StageDir).FullName
$files = @(Get-ChildItem -LiteralPath $StageDir -File -Recurse -Force | ForEach-Object {
    $_.FullName.Substring($StageDir.Length).TrimStart('\')
})
foreach ($required in 'shadow-wiki.exe', 'LICENSE', 'THIRD_PARTY.md', 'LICENSES\Unicode-3.0.txt', 'handbook\.shadow-wiki.json') {
    if ($files -notcontains $required) { throw "Missing $required in $StageDir" }
}
$dirs = @(Get-ChildItem -LiteralPath $StageDir -Directory -Recurse -Force | ForEach-Object {
    $_.FullName.Substring($StageDir.Length).TrimStart('\')
})
$work = Join-Path ([IO.Path]::GetTempPath()) "Shadow Wiki installer test $([guid]::NewGuid())"
$programGroup = Join-Path ([Environment]::GetFolderPath('Programs')) 'Shadow Wiki'
$hadGroup = Test-Path -LiteralPath $programGroup -PathType Container
$links = @(
    (Join-Path ([Environment]::GetFolderPath('DesktopDirectory')) 'Shadow Wiki.lnk'),
    (Join-Path $programGroup 'Shadow Wiki.lnk')
)
$keys = @(
    'Software\Shadow Wiki',
    'Software\Microsoft\Windows\CurrentVersion\Uninstall\Shadow Wiki'
)

function Invoke-Setup([string]$Exe, [string]$Arguments) {
    $process = Start-Process -FilePath $Exe -ArgumentList $Arguments -WorkingDirectory $work -Wait -PassThru
    if ($process.ExitCode -ne 0) { throw "$Exe exited with code $($process.ExitCode)" }
}

function Add-UnrelatedFiles($Directory, $Names) {
    $hashes = @{}
    foreach ($name in $Names) {
        $path = Join-Path $Directory $name
        [IO.Directory]::CreateDirectory((Split-Path $path)) | Out-Null
        [IO.File]::WriteAllText($path, "preserve $name")
        $hashes[$name] = (Get-FileHash -LiteralPath $path).Hash
    }
    return $hashes
}

function Assert-UnrelatedFiles($Directory, $Hashes) {
    foreach ($name in $Hashes.Keys) {
        if ((Get-FileHash -LiteralPath (Join-Path $Directory $name)).Hash -ne $Hashes[$name]) {
            throw "Installer changed unrelated file $name in $Directory"
        }
    }
}

function Invoke-RegistryTool([string[]]$Arguments) {
    & reg.exe @Arguments /reg:32 | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "reg.exe $Arguments failed ($LASTEXITCODE)" }
}

$hkcu = [Microsoft.Win32.RegistryKey]::OpenBaseKey('CurrentUser', 'Registry32')
function Test-RegistryKey($Path) {
    $key = $hkcu.OpenSubKey($Path)
    if ($null -eq $key) { return $false }
    $key.Dispose()
    return $true
}

function Test-Install($Directory, $Unrelated) {
    Invoke-Setup $SetupExe "/S /D=$Directory"
    foreach ($name in ($files + 'Uninstall.exe')) {
        if (!(Test-Path -LiteralPath (Join-Path $Directory $name) -PathType Leaf)) {
            throw "Setup did not install $name in $Directory"
        }
    }
    foreach ($link in $links) {
        if (!(Test-Path -LiteralPath $link -PathType Leaf)) { throw "Setup did not create $link" }
    }
    $registration = $hkcu.OpenSubKey($keys[1])
    if (!$registration) { throw 'Setup did not register the uninstaller' }
    try {
        foreach ($name in 'NoModify', 'NoRepair') {
            if ($registration.GetValue($name) -ne 1 -or $registration.GetValueKind($name) -ne 'DWord') {
                throw "Expected DWORD $name=1 in uninstall registration"
            }
        }
    } finally { $registration.Dispose() }
    Assert-UnrelatedFiles $Directory $Unrelated

    $installedExe = Join-Path $Directory 'shadow-wiki.exe'
    $installedHandbook = Join-Path $Directory 'handbook'
    & $installedExe $installedHandbook --check
    if ($LASTEXITCODE -ne 0) { throw "Installed shadow-wiki --check failed with $LASTEXITCODE" }
}

function Test-Uninstall($Directory, $Unrelated, [switch]$PreserveSetting) {
    if ($PreserveSetting) {
        $settings = $hkcu.OpenSubKey($keys[0], $true)
        try { $settings.SetValue('Unrelated', 'keep me') } finally { $settings.Dispose() }
    }
    $copy = Join-Path $work 'uninstall-test.exe'
    Copy-Item -LiteralPath (Join-Path $Directory 'Uninstall.exe') -Destination $copy -Force
    Invoke-Setup $copy "/S _?=$Directory"
    foreach ($name in ($files + 'Uninstall.exe')) {
        if (Test-Path -LiteralPath (Join-Path $Directory $name)) { throw "Uninstall left $name in $Directory" }
    }
    foreach ($name in $dirs) {
        $path = Join-Path $Directory $name
        if ((Test-Path -LiteralPath $path) -and !(Get-ChildItem -LiteralPath $path -Force)) {
            throw "Uninstall left an empty directory at $path"
        }
    }
    Assert-UnrelatedFiles $Directory $Unrelated
    foreach ($link in $links) {
        if (Test-Path -LiteralPath $link) { throw "Uninstall left shortcut $link" }
    }
    if (Test-RegistryKey $keys[1]) { throw 'Uninstall left its registration' }
    if ($PreserveSetting) {
        $settings = $hkcu.OpenSubKey($keys[0])
        if (!$settings) { throw 'Uninstall removed unrelated settings' }
        try {
            if ($settings.GetValue('Unrelated') -ne 'keep me' -or $null -ne $settings.GetValue('InstallDir')) {
                throw 'Uninstall did not preserve just the unrelated setting'
            }
        } finally { $settings.Dispose() }
        $hkcu.DeleteSubKey($keys[0])
    } elseif (Test-RegistryKey $keys[0]) {
        throw 'Uninstall left the empty application key'
    }
}

$restore = $false
[IO.Directory]::CreateDirectory($work) | Out-Null
try {
    for ($i = 0; $i -lt $keys.Count; $i++) {
        if (Test-RegistryKey $keys[$i]) {
            Invoke-RegistryTool @('export', "HKCU\$($keys[$i])", (Join-Path $work "key$i.reg"), '/y')
        }
    }
    for ($i = 0; $i -lt $links.Count; $i++) {
        if (Test-Path -LiteralPath $links[$i]) { Copy-Item -LiteralPath $links[$i] -Destination "$work/link$i.lnk" }
    }

    $restore = $true
    foreach ($key in $keys) {
        if (Test-RegistryKey $key) { Invoke-RegistryTool @('delete', "HKCU\$key", '/f') }
    }
    foreach ($link in $links) {
        if (Test-Path -LiteralPath $link) { Remove-Item -LiteralPath $link -Force }
    }

    $shared = Join-Path $work 'fresh shared directory'
    $unrelated = Add-UnrelatedFiles $shared @('unrelated.txt', 'unrelated folder\notes.txt', 'handbook\unrelated.txt')
    Test-Install $shared $unrelated
    Test-Uninstall $shared $unrelated -PreserveSetting

    $clean = Join-Path $work 'fresh empty directory'
    [IO.Directory]::CreateDirectory($clean) | Out-Null
    Test-Install $clean @{}
    Test-Uninstall $clean @{}
    if (Test-Path -LiteralPath $clean) { throw "Uninstall left the clean install directory at $clean" }
} finally {
    $failures = @()
    if ($restore) {
        for ($i = 0; $i -lt $keys.Count; $i++) {
            try {
                if (Test-RegistryKey $keys[$i]) { Invoke-RegistryTool @('delete', "HKCU\$($keys[$i])", '/f') }
                $backup = Join-Path $work "key$i.reg"
                if (Test-Path -LiteralPath $backup) { Invoke-RegistryTool @('import', $backup) }
            } catch { $failures += $_ }
        }
        for ($i = 0; $i -lt $links.Count; $i++) {
            try {
                if (Test-Path -LiteralPath $links[$i]) { Remove-Item -LiteralPath $links[$i] -Force }
                if (Test-Path -LiteralPath "$work/link$i.lnk") {
                    [IO.Directory]::CreateDirectory((Split-Path $links[$i])) | Out-Null
                    Copy-Item -LiteralPath "$work/link$i.lnk" -Destination $links[$i]
                }
            } catch { $failures += $_ }
        }
        try {
            if ($hadGroup) { [IO.Directory]::CreateDirectory($programGroup) | Out-Null }
            elseif ([IO.Directory]::Exists($programGroup)) { [IO.Directory]::Delete($programGroup) }
        } catch { $failures += $_ }
    }
    $hkcu.Dispose()
    if ($failures.Count) { throw "Restoration failed. Backups retained in $work. $failures" }
    for ($attempt = 0; $attempt -lt 20 -and (Test-Path -LiteralPath $work); $attempt++) {
        try {
            Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction Stop
        } catch {
            if ($attempt -eq 19) { throw }
            Start-Sleep -Milliseconds 250
        }
    }
}
Write-Host 'Windows installer regression checks passed.'
