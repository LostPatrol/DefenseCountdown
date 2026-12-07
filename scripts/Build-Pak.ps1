# Cook and verify the client-side Salvage Countdown release Pak.
#Requires -Version 7.4
[CmdletBinding()]
param(
    [string]$BuildRoot = 'D:\DRGModBuild\SalvageCountdown',
    [string]$EngineRoot = (Join-Path $env:ProgramFiles 'Epic Games\UE_4.27'),
    [ValidatePattern('^\d+\.\d+\.\d+$')][string]$ReleaseVersion = '1.0.0',
    [switch]$PreviewFixture
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$root = Split-Path -Parent $PSScriptRoot
$source = Join-Path $root 'engine/FSD'
$engine = Join-Path $EngineRoot 'Engine'
$editor = Join-Path $engine 'Binaries/Win64/UE4Editor-Cmd.exe'
$unrealPak = Join-Path $engine 'Binaries/Win64/UnrealPak.exe'
$project = Join-Path $BuildRoot 'FSD.uproject'
$run = Join-Path $BuildRoot ('evidence-' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
$cooked = Join-Path $run 'Cooked'
$dist = Join-Path $root 'dist'
# Cook only these owned assets into the installable Pak.
$assets = @('InitCave', 'WBP_SalvageSeconds')

$null = New-Item -ItemType Directory -Path $BuildRoot,$run,$dist -Force
Copy-Item -LiteralPath (Join-Path $source 'FSD.uproject'),(Join-Path $source 'Source') -Destination $BuildRoot -Recurse -Force

# Keep per-stage tool output and stop when the editor or packer fails.
function Invoke-SalvageBuild {
    param([string]$Tool, [string]$Stage, [string[]]$Arguments)
    $log = Join-Path $run "$Stage.log"
    & $Tool @Arguments *> $log
    if ($LASTEXITCODE -ne 0) {
        Get-Content -LiteralPath $log -Tail 45 | Write-Host
        throw "$Stage failed. See $log"
    }
}

$common = @($project, '-unattended', '-nullrhi', '-nosplash', '-nosound', '-nocrashreports')
Invoke-SalvageBuild (Join-Path $engine 'Build/BatchFiles/Build.bat') 'build' @(
    'FSDEditor', 'Win64', 'Development', "-Project=$project", '-WaitMutex', '-NoHotReloadFromIDE')
$generate = $common + @('-run=SalvageAuthor', "-abslog=$run/generate-editor.log")
if ($PreviewFixture) { $generate += '-PreviewFixture' }
Invoke-SalvageBuild $editor 'generate' $generate
if (!(Select-String -LiteralPath (Join-Path $run 'generate-editor.log') -SimpleMatch 'SALVAGE_COUNTDOWN_GENERATED' -Quiet)) {
    throw "Blueprint authoring did not finish. See $run/generate-editor.log"
}
$cook = $common + @('-run=Cook', '-TargetPlatform=WindowsNoEditor',
    "-CookDir=$BuildRoot/Content/SalvageCountdown", "-OutputDir=$cooked", '-NoDefaultMaps', '-NoGameAlwaysCook',
    '-unversioned', "-abslog=$run/cook-editor.log")
if ($PreviewFixture) { $cook += '-Map=/Game/SalvageCountdownPreview/SC_PreviewMap' }
Invoke-SalvageBuild $editor 'cook' $cook
$registry = Join-Path $run 'AssetRegistry.bin'
Invoke-SalvageBuild $editor 'registry' ($common + @('-run=SalvageAuthor',
    "-RegistryInput=$cooked/FSD/AssetRegistry.bin", "-RegistryOutput=$registry", "-abslog=$run/registry-editor.log"))

# Map the owned assets to the standard FSD content paths. Leave stock-path stubs in the cook.
$files = [ordered]@{ 'AssetRegistry.bin' = $registry }
foreach ($asset in $assets) {
    foreach ($extension in 'uasset','uexp') {
        $entry = "Content/SalvageCountdown/$asset.$extension"
        $files[$entry] = Join-Path $cooked "FSD/$entry"
    }
}
$response = Join-Path $run 'pak-response.txt'
$files.GetEnumerator() | ForEach-Object {
    if (!(Test-Path -LiteralPath $_.Value -PathType Leaf)) { throw "Missing cooked output $($_.Value)" }
    '"{0}" "../../../FSD/{1}"' -f $_.Value, $_.Key
} | Set-Content -LiteralPath $response -Encoding utf8NoBOM

$candidate = Join-Path $run 'SalvageCountdown_P.pak'
Invoke-SalvageBuild $unrealPak 'pack' @($candidate, "-Create=$response", '-abslog=NUL')
Invoke-SalvageBuild $unrealPak 'verify' @($candidate, '-Verify', '-abslog=NUL')
Invoke-SalvageBuild $unrealPak 'list' @($candidate, '-List', '-abslog=NUL')
$verified = Get-Content -LiteralPath (Join-Path $run 'verify.log') -Raw
$listing = Get-Content -LiteralPath (Join-Path $run 'list.log') -Raw
$entries = @([regex]::Matches($listing, '"([^"\r\n]+)" offset: \d+, size: \d+ bytes, sha1: [\da-fA-F]{40}') |
    ForEach-Object { $_.Groups[1].Value })
if ($verified -notmatch "\bhealthy, $($files.Count) files checked\." -or
    $listing -notmatch '(?m)\bMount point \.\./\.\./\.\./FSD/\r?$' -or $entries.Count -ne $files.Count -or
    (Compare-Object @($files.Keys) $entries -CaseSensitive)) {
    throw "Pak archive validation failed. See $run."
}
Copy-Item -LiteralPath $candidate -Destination $dist -Force
$zip = Join-Path $dist "SalvageCountdown-v$ReleaseVersion.zip"
$licenseNotice = Join-Path $run 'LICENSES.txt'
Copy-Item -LiteralPath (Join-Path $root 'LICENSE') -Destination $licenseNotice
Compress-Archive -LiteralPath (Join-Path $dist 'SalvageCountdown_P.pak'),$licenseNotice -DestinationPath $zip -Force
Get-FileHash -LiteralPath $zip, (Join-Path $dist 'SalvageCountdown_P.pak') -Algorithm SHA256
if ($PreviewFixture) {
    # Mount this fixture only in the isolated Shipping test installation.
    $preview = Join-Path $run 'SalvageCountdownPreview_P.pak'
    $previewResponse = Join-Path $run 'preview-response.txt'
    $fixtureFiles = Get-ChildItem -LiteralPath (Join-Path $cooked 'FSD/Content/SalvageCountdownPreview') -File
    $fixtureFiles | ForEach-Object {
        '"{0}" "../../../FSD/Content/SalvageCountdownPreview/{1}"' -f $_.FullName, $_.Name
    } | Set-Content -LiteralPath $previewResponse -Encoding utf8NoBOM
    Invoke-SalvageBuild $unrealPak 'preview-pack' @($preview, "-Create=$previewResponse", '-abslog=NUL')
    Invoke-SalvageBuild $unrealPak 'preview-verify' @($preview, '-Verify', '-abslog=NUL')
    Write-Host "Preview fixture: $preview"
}
Write-Host "Build evidence: $run"
