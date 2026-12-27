[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidatePattern('^v?[0-9A-Za-z][0-9A-Za-z.-]*$')][string]$Version,
    [ValidateSet('amd64', 'arm64')][string]$Arch = 'amd64',
    [string]$OutputDir = 'dist',
    [string]$Makensis,
    [switch]$TestInstaller
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$Version = $Version.TrimStart('v')
$root = Split-Path $PSScriptRoot
$OutputDir = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDir)

function Invoke-Checked([string]$Tool, [string[]]$Arguments) {
    & $Tool @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Tool exited with code $LASTEXITCODE" }
}

function Write-UninstallManifest($Payload, $Manifest) {
    foreach ($name in 'python.exe', 'python3.exe', 'py.exe') {
        $commands = @(Get-Command $name -CommandType Application -All -ErrorAction SilentlyContinue)
        foreach ($command in $commands) {
            if (!$command -or !$command.Source) { continue }
            $prefix = @()
            if ($name -eq 'py.exe') { $prefix = @('-3') }
            try {
                & $command.Source @prefix -c 'import sys; sys.exit(sys.version_info < (3, 9))' 2>$null
                if ($LASTEXITCODE -ne 0) { continue }
            } catch {
                continue
            }
            Invoke-Checked $command.Source ($prefix + @("$PSScriptRoot/nsis-manifest.py", $Payload, $Manifest))
            return
        }
    }
    throw 'Generating the NSIS manifest requires Python 3.9 or later.'
}

$work = Join-Path ([IO.Path]::GetTempPath()) "shadow-wiki-pkg-$([guid]::NewGuid())"
$build = Join-Path $work 'build'
$stage = Join-Path $work 'stage'
$payload = Join-Path $stage 'app'
$handbook = Join-Path $payload 'handbook'
$manifest = Join-Path $work 'uninstall.nsh'
$basename = "shadow-wiki_${Version}_windows_${Arch}"
$setup = Join-Path $work "${basename}_setup.exe"
$portable = Join-Path $work "${basename}_portable.zip"
$originalRunnerTemp = $env:RUNNER_TEMP

try {
    [IO.Directory]::CreateDirectory($work) | Out-Null
    if (!$Makensis) {
        if (!$env:RUNNER_TEMP) { $env:RUNNER_TEMP = $work }
        $Makensis = & "$PSScriptRoot/install-nsis.ps1"
    }
    $configure = @(
        '-S', $root,
        '-B', $build,
        '-G', 'Ninja',
        '-DCMAKE_BUILD_TYPE=Release',
        '-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded',
        "-DCMAKE_INSTALL_PREFIX=$stage",
        "-DSHADOWWIKI_VERSION=$Version",
        '-DSHADOWWIKI_TESTS=ON'
    )
    if ($env:SHADOWWIKI_NUSKI_ROOT) { $configure += "-DSHADOWWIKI_NUSKI_ROOT=$env:SHADOWWIKI_NUSKI_ROOT" }

    Invoke-Checked cmake $configure
    Invoke-Checked cmake @('--build', $build, '--parallel')
    Invoke-Checked ctest @('--test-dir', $build, '--output-on-failure')
    Invoke-Checked cmake @('--install', $build)

    [IO.Directory]::CreateDirectory($payload) | Out-Null
    Copy-Item -LiteralPath "$stage/bin/shadow-wiki.exe" -Destination $payload
    Copy-Item -Path "$root/README.md", "$root/LICENSE", "$root/THIRD_PARTY.md" -Destination $payload
    Copy-Item -Path "$root/LICENSES" -Destination (Join-Path $payload 'LICENSES') -Recurse

    [IO.Directory]::CreateDirectory($handbook) | Out-Null
    Copy-Item -Path "$stage/share/shadow-wiki/*" -Destination $handbook -Recurse

    $requiredFiles = @(
        'shadow-wiki.exe',
        'README.md',
        'LICENSE',
        'THIRD_PARTY.md',
        'LICENSES/Unicode-3.0.txt',
        'LICENSES/md4c.txt',
        'LICENSES/nlohmann-json.txt',
        'LICENSES/LicenseRef-ShadowWiki-Commercial.txt',
        'handbook/.shadow-wiki.json',
        'handbook/README.md',
        'handbook/examples/field-notes/README.md'
    )
    foreach ($required in $requiredFiles) {
        if (!(Test-Path -LiteralPath "$payload/$required" -PathType Leaf) -or
            (Get-Item -LiteralPath "$payload/$required").Length -eq 0) {
            throw "Missing or empty staged file $required"
        }
    }

    $exe = Join-Path $payload 'shadow-wiki.exe'
    $dumpbin = Get-Command dumpbin.exe -ErrorAction SilentlyContinue
    if ($dumpbin) {
        $deps = (& $dumpbin.Source /dependents $exe | Out-String)
        if ($deps -match '(?i)(vcruntime|msvcp)\d*\.dll') {
            throw "Unexpected dynamic VC++ runtime dependency in shadow-wiki.exe:`n$deps"
        }
    }

    $verOut = (& $exe --version | Out-String).Trim()
    if ($LASTEXITCODE -ne 0 -or $verOut -notlike "*Shadow Wiki $Version*") {
        throw "Unexpected --version output ($LASTEXITCODE): $verOut"
    }
    Invoke-Checked $exe @($handbook, '--check')
    Invoke-Checked $exe @((Join-Path $handbook 'examples\field-notes'), '--check')
    Invoke-Checked $exe @('--project', $handbook, '--search', 'Shadow Wiki')

    Write-UninstallManifest $payload $manifest
    Invoke-Checked $Makensis @(
        "/DAPP_SOURCE=$payload",
        "/DUNINSTALL_MANIFEST=$manifest",
        "/DAPP_ICON=$root\packaging\icons\shadow-wiki.ico",
        "/DVERSION=$Version",
        "/DOUTPUT_FILE=$setup",
        "$root\packaging\windows\installer.nsi"
    )

    Add-Type -AssemblyName System.IO.Compression.FileSystem
    [IO.Compression.ZipFile]::CreateFromDirectory($payload, $portable)
    $archive = [IO.Compression.ZipFile]::OpenRead($portable)
    try {
        $entries = @($archive.Entries | ForEach-Object { $_.FullName -replace '\\', '/' })
        foreach ($required in $requiredFiles) {
            if ($entries -notcontains $required) { throw "Missing portable ZIP entry $required" }
        }
    } finally { $archive.Dispose() }

    if ($TestInstaller) {
        & "$PSScriptRoot/test-windows-installer.ps1" -SetupExe $setup -StageDir $payload
    }

    [IO.Directory]::CreateDirectory($OutputDir) | Out-Null
    Move-Item -LiteralPath $setup, $portable -Destination $OutputDir -Force
    Write-Host "Created $OutputDir\${basename}_setup.exe and ${basename}_portable.zip"
} finally {
    if ($null -eq $originalRunnerTemp) { Remove-Item Env:RUNNER_TEMP -ErrorAction SilentlyContinue }
    else { $env:RUNNER_TEMP = $originalRunnerTemp }
    if (Test-Path -LiteralPath $work) { Remove-Item -LiteralPath $work -Recurse -Force }
}
