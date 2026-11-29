[CmdletBinding()]
param(
    [ValidateSet('Install','Uninstall','Status')]
    [string]$Action = 'Install',
    [string]$GamePath,
    [string]$PackagePath = $PSScriptRoot,
    [switch]$ReplaceExisting
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

function Get-DoomHash([string]$Path) {
    (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()
}
function Assert-DoomStopped {
    $running = Get-Process -Name DOOMx64,DOOMx64vk -ErrorAction SilentlyContinue
    if ($running) {
        throw 'Close DOOM before installing or uninstalling the mod.'
    }
}
function Resolve-DoomDirectory([string]$Requested) {
    # An explicit path takes priority over Steam's default and extra libraries.
    if (-not $Requested) {
        $steamSettings = Get-ItemProperty 'HKCU:\Software\Valve\Steam' -ErrorAction SilentlyContinue
        $steam = if ($steamSettings -and $steamSettings.PSObject.Properties['SteamPath']) { $steamSettings.SteamPath } else { $null }
        if ($steam) {
            $candidate = Join-Path $steam 'steamapps\common\DOOM'
            if (Test-Path -LiteralPath (Join-Path $candidate 'DOOMx64.exe')) {
                $Requested = $candidate
            }
            else {
                $libraries = Join-Path $steam 'steamapps\libraryfolders.vdf'
                if (Test-Path -LiteralPath $libraries) {
                    foreach ($match in [regex]::Matches((Get-Content -Raw -LiteralPath $libraries), '"path"\s+"([^"]+)"')) {
                        $library = $match.Groups[1].Value.Replace('\\','\')
                        $candidate = Join-Path $library 'steamapps\common\DOOM'
                        if (Test-Path -LiteralPath (Join-Path $candidate 'DOOMx64.exe')) {
                            $Requested = $candidate;
                            break
                        }
                    }
                }
            }
        }
    }
    if (-not $Requested) {
        throw 'DOOM was not found. Supply -GamePath with its installation directory.'
    }
    $directory = (Get-Item -LiteralPath $Requested).FullName
    if (-not (Test-Path -LiteralPath (Join-Path $directory 'DOOMx64.exe') -PathType Leaf)) {
        throw 'GamePath must contain DOOMx64.exe.'
    }
    return $directory
}

$doomDirectory = Resolve-DoomDirectory $GamePath
$doomDll = Join-Path $doomDirectory 'dinput8.dll'
$doomIni = Join-Path $doomDirectory 'doom-offline.ini'
$doomLog = Join-Path $doomDirectory 'doom-offline.log'
$doomStatePath = Join-Path $doomDirectory '.doom-offline-install.json'
$doomBackupDirectory = Join-Path $doomDirectory '.doom-offline-backup'
$doomBackupDll = Join-Path $doomBackupDirectory 'original-dinput8.dll'

if ($Action -eq 'Status') {
    # Status is read-only and remains available while the game is running.
    if (Test-Path -LiteralPath $doomStatePath) {
        $state = Get-Content -Raw -LiteralPath $doomStatePath | ConvertFrom-Json
        [pscustomobject]@{
            GamePath=$doomDirectory;
            Installed=$true;
            Version=$state.Version;
            DllMatches=(Test-Path -LiteralPath $doomDll) -and ((Get-DoomHash $doomDll) -eq $state.InstalledHash)
        }
    } else {
        [pscustomobject]@{ GamePath=$doomDirectory; Installed=$false }
    }
    return
}
Assert-DoomStopped

if ($Action -eq 'Uninstall') {
    # Restore only files owned by this installation. Reject a changed DLL or
    # backup instead of overwriting another mod added after installation.
    if (-not (Test-Path -LiteralPath $doomStatePath)) {
        throw 'No installation manifest found; no files changed.'
    }
    $state = Get-Content -Raw -LiteralPath $doomStatePath | ConvertFrom-Json
    if ($state.Schema -ne 1) {
        throw 'Unknown installation manifest schema.'
    }
    $currentHash = if (Test-Path -LiteralPath $doomDll) { Get-DoomHash $doomDll } else { '' }
    if ($currentHash -ne $state.InstalledHash -and -not ($state.Pending -and $currentHash -eq $state.PreviousHash)) {
        throw 'Installed DLL has been removed or changed; refusing to overwrite other modifications.'
    }
    if ($state.HadOriginal) {
        if (-not (Test-Path -LiteralPath $doomBackupDll) -or (Get-DoomHash $doomBackupDll) -ne $state.OriginalHash) {
            throw 'Original DLL backup is missing or changed; no files changed.'
        }
        Copy-Item -LiteralPath $doomBackupDll -Destination $doomDll -Force
        if ((Get-DoomHash $doomDll) -ne $state.OriginalHash) {
            throw 'Original DLL restoration failed verification.'
        }
        Remove-Item -LiteralPath $doomBackupDll
        if (-not (Get-ChildItem -LiteralPath $doomBackupDirectory -Force)) { Remove-Item -LiteralPath $doomBackupDirectory }
    } elseif (Test-Path -LiteralPath $doomDll) { Remove-Item -LiteralPath $doomDll }
    if ($state.CreatedIni -and (Test-Path -LiteralPath $doomIni)) {
        if ((Get-DoomHash $doomIni) -eq $state.IniHash) { Remove-Item -LiteralPath $doomIni }
        else { Write-Host 'Preserved the configuration because it was edited after installation.' }
    }
    if (-not $state.HadLog -and (Test-Path -LiteralPath $doomLog)) {
        Remove-Item -LiteralPath $doomLog
    }
    Remove-Item -LiteralPath $doomStatePath
    Write-Host 'Uninstalled DOOM Offline and restored the previous DLL.'
    return
}

$payloadDirectory = (Get-Item -LiteralPath $PackagePath).FullName
# Verify the package and executable builds before creating backups or state.
$payloadDll = Join-Path $payloadDirectory 'dinput8.dll'
$payloadIni = Join-Path $payloadDirectory 'doom-offline.ini'
$payloadManifest = Join-Path $payloadDirectory 'package-manifest.json'
foreach ($file in @($payloadDll,$payloadIni,$payloadManifest)) {
    if (-not (Test-Path -LiteralPath $file -PathType Leaf)) {
        throw "Package file missing: $file"
    }
}
$package = Get-Content -Raw -LiteralPath $payloadManifest | ConvertFrom-Json
if ($package.Schema -ne 1 -or (Get-DoomHash $payloadDll) -ne $package.DllHash -or (Get-DoomHash $payloadIni) -ne $package.IniHash) {
    throw 'Package checksums do not match; no files changed.'
}
$supported = @('1bddecaa4e86850412f96e3117978bce1ec7bb701ae1b5a33120c21e4421e51e',
               '3d8b4393649f80bdae85c19ae2c985c45ec9ac54f74ab04a18816e30ead63c21')
if ((Get-DoomHash (Join-Path $doomDirectory 'DOOMx64.exe')) -ne $supported[0]) {
    throw 'This OpenGL executable build is not supported; no files changed.'
}
$vulkan = Join-Path $doomDirectory 'DOOMx64vk.exe'
if ((Test-Path -LiteralPath $vulkan) -and (Get-DoomHash $vulkan) -ne $supported[1]) {
    throw 'This Vulkan executable build is not supported; no files changed.'
}
$state = $null
# An update keeps the first original DLL backup and any edited configuration.
if (Test-Path -LiteralPath $doomStatePath) {
    $state = Get-Content -Raw -LiteralPath $doomStatePath | ConvertFrom-Json
    if ($state.Schema -ne 1 -or -not (Test-Path -LiteralPath $doomDll) -or (Get-DoomHash $doomDll) -ne $state.InstalledHash) {
        throw 'The previous installation was changed; no files changed.'
    }
} else {
    if (Test-Path -LiteralPath $doomBackupDirectory) {
        throw 'A backup directory already exists without a manifest; no files changed.'
    }
    $hadOriginal = Test-Path -LiteralPath $doomDll
    $originalHash = if ($hadOriginal) { Get-DoomHash $doomDll } else { '' }
    $legacyHash = '6cca6cbb8d79a513e19b5cb677d7150b755487b0615b17322286c453a0e67330'
    if ($hadOriginal -and $originalHash -ne $legacyHash -and -not $ReplaceExisting) {
        throw 'An unrecognized dinput8.dll is installed. Review it, then use -ReplaceExisting to back it up and replace it.'
    }
    $state = [pscustomobject]@{
        Schema=1;
        Version='';
        InstalledHash='';
        HadOriginal=$hadOriginal;
        OriginalHash=$originalHash;
        CreatedIni=(-not (Test-Path -LiteralPath $doomIni));
        IniHash=$package.IniHash;
        HadLog=(Test-Path -LiteralPath $doomLog);
        Pending=$false;
        PreviousHash=$originalHash
    }
    if ($hadOriginal) {
        New-Item -ItemType Directory -Path $doomBackupDirectory | Out-Null
        Copy-Item -LiteralPath $doomDll -Destination $doomBackupDll
        if ((Get-DoomHash $doomBackupDll) -ne $originalHash) {
            throw 'Original DLL backup verification failed.'
        }
    }
}
# Persist the transaction before replacing the target, so an interrupted copy remains recoverable.
$state.Version = $package.Version
$state.PreviousHash = if (Test-Path -LiteralPath $doomDll) { Get-DoomHash $doomDll } else { '' }
$state.InstalledHash = $package.DllHash
$state.Pending = $true
$state | ConvertTo-Json | Set-Content -LiteralPath $doomStatePath -Encoding UTF8
$stagedDll = Join-Path $doomDirectory 'dinput8.dll.doom-offline-new'
Copy-Item -LiteralPath $payloadDll -Destination $stagedDll -Force
if ((Get-DoomHash $stagedDll) -ne $package.DllHash) { throw 'Staged DLL verification failed.' }
Move-Item -LiteralPath $stagedDll -Destination $doomDll -Force
if ($state.CreatedIni -and -not (Test-Path -LiteralPath $doomIni)) { Copy-Item -LiteralPath $payloadIni -Destination $doomIni }
if ((Get-DoomHash $doomDll) -ne $package.DllHash) { throw 'Installed DLL verification failed.' }
$state.Pending = $false
$state | ConvertTo-Json | Set-Content -LiteralPath $doomStatePath -Encoding UTF8
Write-Host "Installed DOOM Offline $($package.Version) in $doomDirectory"
