[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$GameExecutable,
    [Parameter(Mandatory)][string]$PackagePath,
    [Parameter(Mandatory)][string]$InstallerPath,
    [Parameter(Mandatory)][string]$FixtureRoot
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
function Assert-Check([bool]$Condition, [string]$Message) {
    if (-not $Condition) { throw "FAIL: $Message" }
}
function Hash([string]$Path) { (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash }
function Expect-Rejection([scriptblock]$Operation) {
    $rejected = $false
    try { & $Operation } catch { $rejected = $true }
    Assert-Check $rejected 'Expected installer to reject the operation'
}
# Fixtures deliberately remain under the requested root for inspection. No game
# installation is modified and no recursive cleanup is performed by this test.
$root = (New-Item -ItemType Directory -Path $FixtureRoot -Force).FullName
$fixture = Join-Path $root ([guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $fixture | Out-Null
$exe = Join-Path $fixture 'DOOMx64.exe'
Copy-Item -LiteralPath $GameExecutable -Destination $exe
$exeHash = Hash $exe
$dll = Join-Path $fixture 'dinput8.dll'
$ini = Join-Path $fixture 'doom-offline.ini'
$log = Join-Path $fixture 'doom-offline.log'
$manifest = Join-Path $fixture '.doom-offline-install.json'
$backup = Join-Path $fixture '.doom-offline-backup\original-dinput8.dll'
$payloadHash = Hash (Join-Path $PackagePath 'dinput8.dll')

& $InstallerPath -GamePath $fixture -PackagePath $PackagePath
Assert-Check ((Hash $dll) -eq $payloadHash) 'Fresh install payload mismatch'
& $InstallerPath -GamePath $fixture -PackagePath $PackagePath
& $InstallerPath -Action Uninstall -GamePath $fixture
Assert-Check (-not (Test-Path -LiteralPath $dll)) 'Fresh uninstall left DLL'
Assert-Check (-not (Test-Path -LiteralPath $ini)) 'Fresh uninstall left default config'
Assert-Check (-not (Test-Path -LiteralPath $manifest)) 'Fresh uninstall left manifest'

[IO.File]::WriteAllText($dll,'fixture-original-dll')
$originalHash = Hash $dll
Expect-Rejection { & $InstallerPath -GamePath $fixture -PackagePath $PackagePath }
Assert-Check ((Hash $dll) -eq $originalHash) 'Rejected install changed original DLL'
Assert-Check (-not (Test-Path -LiteralPath $manifest)) 'Rejected install wrote manifest'
[IO.File]::WriteAllText($log,'existing-log')
& $InstallerPath -GamePath $fixture -PackagePath $PackagePath -ReplaceExisting
Assert-Check ((Hash $backup) -eq $originalHash) 'Original backup differs'
Add-Content -LiteralPath $ini -Value '; user customization'
$editedHash = Hash $ini
& $InstallerPath -GamePath $fixture -PackagePath $PackagePath
Assert-Check ((Hash $backup) -eq $originalHash) 'Reinstall replaced first backup'
Assert-Check ((Hash $ini) -eq $editedHash) 'Reinstall overwrote edited config'
[IO.File]::WriteAllText($dll,'different-mod')
$differentHash = Hash $dll
Expect-Rejection { & $InstallerPath -Action Uninstall -GamePath $fixture }
Assert-Check ((Hash $dll) -eq $differentHash) 'Rejected uninstall overwrote changed DLL'
Copy-Item -LiteralPath (Join-Path $PackagePath 'dinput8.dll') -Destination $dll -Force
& $InstallerPath -Action Uninstall -GamePath $fixture
Assert-Check ((Hash $dll) -eq $originalHash) 'Uninstall did not restore exact original'
Assert-Check ((Hash $ini) -eq $editedHash) 'Uninstall removed edited config'
Assert-Check ((Get-Content -Raw -LiteralPath $log) -eq 'existing-log') 'Uninstall changed preexisting log'
Assert-Check ((Hash $exe) -eq $exeHash) 'Installer changed executable'
Assert-Check (-not (Test-Path -LiteralPath $manifest)) 'Uninstall left manifest'
Write-Host "PASS: install, repeat install, rejection, backup restoration, edited config and existing log preservation. Fixture: $fixture"
