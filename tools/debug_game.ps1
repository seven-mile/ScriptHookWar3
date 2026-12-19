[CmdletBinding(SupportsShouldProcess)]
param(
    [Parameter(Mandatory)]
    [ValidateSet('120', '124', '127')]
    [string]$Version,

    [string]$Map,

    [switch]$NoChildren
)

$ErrorActionPreference = 'Stop'

$games = @{
    '120' = 'D:\Local\General\Warcraft III Classic'
    '124' = 'D:\Local\General\Warcraft III Frozen Throne'
    '127' = 'D:\Local\General\Warcraft III 1.27'
}

function Quote-ProcessArgument([string]$Value) {
    '"' + ($Value -replace '(\\*)"', '$1$1\"' -replace '(\\+)$', '$1$1') + '"'
}

$root = Split-Path -Parent $PSScriptRoot
$gameDirectory = $games[$Version]
$executable = Join-Path $gameDirectory 'War3.exe'
$gameDll = Join-Path $gameDirectory 'Game.dll'
$cdb = "${env:ProgramFiles(x86)}\Windows Kits\10\Debuggers\x86\cdb.exe"

if (-not (Test-Path -LiteralPath $cdb -PathType Leaf)) {
    throw "x86 CDB was not found at $cdb"
}
if (-not (Test-Path -LiteralPath $executable -PathType Leaf) -or
    -not (Test-Path -LiteralPath $gameDll -PathType Leaf)) {
    throw "The selected game directory does not contain War3.exe and Game.dll: $gameDirectory"
}

if (Get-Process -Name 'War3', 'cdb' -ErrorAction SilentlyContinue) {
    throw 'War3.exe or cdb.exe is already running. Close it before starting another experiment.'
}

$loadedCopies = Get-ChildItem -LiteralPath $gameDirectory -Filter 'ScriptHookWar3.*' |
    Where-Object { $_.Extension -in '.asi', '.mix' }
if (@($loadedCopies).Count -ne 1 -or $loadedCopies[0].Extension -ne '.asi') {
    $names = @($loadedCopies).Name -join ', '
    throw "Expected exactly one active ScriptHookWar3.asi in $gameDirectory; found: $names"
}

$timestamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$artifactDirectory = Join-Path $root "artifacts\$Version-$timestamp"
New-Item -ItemType Directory -Path $artifactDirectory | Out-Null
$log = Join-Path $artifactDirectory 'cdb.log'
$dump = Join-Path $artifactDirectory 'av.dmp'
$manifest = Join-Path $artifactDirectory 'launch.json'

[pscustomobject]@{
    timestamp = (Get-Date).ToString('o')
    gameDirectory = $gameDirectory
    executableVersion = (Get-Item -LiteralPath $executable).VersionInfo.FileVersion
    gameDllVersion = (Get-Item -LiteralPath $gameDll).VersionInfo.FileVersion
    gameDllSha256 = (Get-FileHash -LiteralPath $gameDll -Algorithm SHA256).Hash
    plugin = $loadedCopies[0].FullName
    pluginSha256 = (Get-FileHash -LiteralPath $loadedCopies[0].FullName -Algorithm SHA256).Hash
    map = $Map
    cdb = $cdb
    note = 'Plugin load and debugger attachment do not prove that a map or SDK callback was tested.'
} | ConvertTo-Json | Set-Content -LiteralPath $manifest -Encoding utf8

# The CDB command is deliberately built here so the dump stays with this run's manifest.
$avCommand = ".logopen /t $log; sxe ld:ScriptHookWar3.asi; sxe -c `".dump /ma $dump; .ecxr; kv; r; lm; .logclose; qd`" av; g"
$arguments = @('-logo', $log)
if (-not $NoChildren) {
    $arguments += '-o'
}
$arguments += @('-c', $avCommand, $executable, '-window')
if ($Map) {
    $arguments += @('-loadfile', (Resolve-Path -LiteralPath $Map).Path)
}

Write-Host "Artifacts: $artifactDirectory"
Write-Host 'Use Ctrl+Break / .breakin to inspect CDB; use qd to detach when finished.'
Write-Host 'Second-chance access violations are captured. Do not suppress an unexplained AV and continue.'

if ($PSCmdlet.ShouldProcess($executable, 'Launch under x86 CDB')) {
    $previousLocation = Get-Location
    try {
        Set-Location -LiteralPath $gameDirectory
        $quotedArguments = $arguments | ForEach-Object { Quote-ProcessArgument $_ }
        $process = [System.Diagnostics.Process]::Start($cdb, ($quotedArguments -join ' '))
        $process.WaitForExit()
        exit $process.ExitCode
    }
    finally {
        Set-Location $previousLocation
    }
}
