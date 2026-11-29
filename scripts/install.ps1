#Requires -RunAsAdministrator
param([switch]$RestartExplorer)
$ErrorActionPreference = 'Stop'

$root = Split-Path $PSScriptRoot -Parent
$dist = Join-Path $root 'dist'
$inst = Join-Path $env:ProgramFiles 'MovieTagger'
$exts = '.mp4', '.mkv', '.avi', '.mov', '.wmv', '.webm', '.m4v', '.flv'
$thumbClsid = '{5B0D7F52-3C1A-4E8B-9A64-2F1E8C7D4A10}'
$thumbCat   = '{e357fccd-a995-4576-b01f-234630154e96}'      # IThumbnailProvider shell-extension category
$verbs = @(@('seen', 'Seen'), @('watching', 'Watching'), @('dropped', 'Dropped'), @('unseen', 'Unseen'))

if (-not (Test-Path "$dist\MovieTagger.exe") -or -not (Test-Path "$dist\MovieTagger.Shell.dll")) {
    throw 'dist\ is incomplete - run scripts\build.ps1 first.'
}
function Find-SdkTool($name) {
    $t = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\*\x64\$name" -ErrorAction SilentlyContinue |
         Sort-Object FullName | Select-Object -Last 1
    if (-not $t) { throw "$name not found - install the Windows 11 SDK." }
    $t.FullName
}
function Set-Default($key, $value) {
    New-Item -Path $key -Force | Out-Null
    Set-ItemProperty -LiteralPath $key -Name '(default)' -Value $value
}
$makeappx = Find-SdkTool 'makeappx.exe'
$signtool = Find-SdkTool 'signtool.exe'

Write-Host '1/5 Stopping previous version'
Get-AppxPackage -Name MovieTagger -ErrorAction SilentlyContinue | Remove-AppxPackage
Get-Process MovieTagger -ErrorAction SilentlyContinue | Stop-Process -Force

Write-Host '2/5 Copying files to' $inst
New-Item -ItemType Directory -Force $inst | Out-Null
robocopy $dist $inst /MIR /XD package /NFL /NDL /NJH /NJS /NP | Out-Null
if ($LASTEXITCODE -ge 8) { throw 'Copy failed (DLL still loaded by Explorer? Sign out and back in, then retry).' }

Write-Host '3/5 Registering thumbnail provider + classic-menu fallback'
$clsKey = "HKLM:\SOFTWARE\Classes\CLSID\$thumbClsid"
Set-Default $clsKey 'MovieTagger Thumbnail Provider'
Set-Default "$clsKey\InprocServer32" "$inst\MovieTagger.Shell.dll"
Set-ItemProperty -LiteralPath "$clsKey\InprocServer32" -Name 'ThreadingModel' -Value 'Apartment'

# Remember the handler that was there before, so we can delegate to it and restore it on uninstall.
$fb = 'HKLM:\SOFTWARE\MovieTagger\Fallback'
New-Item -Path $fb -Force | Out-Null
$vid = (Get-ItemProperty "HKLM:\SOFTWARE\Classes\SystemFileAssociations\video\ShellEx\$thumbCat" -ErrorAction SilentlyContinue).'(default)'
if ($vid) { Set-ItemProperty -LiteralPath $fb -Name '_default' -Value $vid }

foreach ($e in $exts) {
    $k = "HKLM:\SOFTWARE\Classes\$e\ShellEx\$thumbCat"
    $orig = (Get-ItemProperty $k -ErrorAction SilentlyContinue).'(default)'
    if ($orig -and $orig -ne $thumbClsid) { Set-ItemProperty -LiteralPath $fb -Name $e -Value $orig }
    Set-Default $k $thumbClsid

    # Classic ("Show more options") menu fallback
    $base = "HKLM:\SOFTWARE\Classes\SystemFileAssociations\$e\shell\MovieTagger"
    New-Item -Path $base -Force | Out-Null
    Set-ItemProperty -LiteralPath $base -Name 'MUIVerb' -Value 'MovieTagger'
    Set-ItemProperty -LiteralPath $base -Name 'SubCommands' -Value ''
    $i = 1
    foreach ($v in $verbs) {
        $vk = "$base\shell\$i$($v[0])"
        New-Item -Path "$vk\command" -Force | Out-Null
        Set-ItemProperty -LiteralPath $vk -Name 'MUIVerb' -Value $v[1]
        Set-ItemProperty -LiteralPath "$vk\command" -Name '(default)' -Value "`"$inst\MovieTagger.exe`" --set-status `"%1`" $($v[0])"
        $i++
    }
}

Write-Host '4/5 Building + installing sparse MSIX (modern Win11 context menu)'
$work = Join-Path $env:TEMP 'MovieTaggerPkg'
if (Test-Path $work) { Remove-Item $work -Recurse -Force }
New-Item -ItemType Directory -Force "$work\pkg" | Out-Null
Copy-Item "$dist\package\*" "$work\pkg" -Recurse

$cert = Get-ChildItem Cert:\LocalMachine\My | Where-Object Subject -eq 'CN=MovieTagger' | Select-Object -First 1
if (-not $cert) {
    $cert = New-SelfSignedCertificate -Type Custom -Subject 'CN=MovieTagger' -KeyUsage DigitalSignature `
        -FriendlyName 'MovieTagger sparse package' -CertStoreLocation 'Cert:\LocalMachine\My' `
        -TextExtension @('2.5.29.37={text}1.3.6.1.5.5.7.3.3', '2.5.29.19={text}') -NotAfter (Get-Date).AddYears(10)
}
Export-Certificate -Cert $cert -FilePath "$work\MovieTagger.cer" | Out-Null
Import-Certificate -FilePath "$work\MovieTagger.cer" -CertStoreLocation Cert:\LocalMachine\TrustedPeople | Out-Null

& $makeappx pack /d "$work\pkg" /p "$work\MovieTagger.msix" /nv /o | Out-Null
if ($LASTEXITCODE -ne 0) { throw 'makeappx failed' }
& $signtool sign /fd SHA256 /sm /s My /sha1 $cert.Thumbprint "$work\MovieTagger.msix" | Out-Null
if ($LASTEXITCODE -ne 0) { throw 'signtool failed' }
Add-AppxPackage -Path "$work\MovieTagger.msix" -ExternalLocation $inst

Write-Host '5/5 Done.' -ForegroundColor Green
if ($RestartExplorer) { Stop-Process -Name explorer -Force }
else { Write-Host 'Restart Explorer (or sign out/in) for the menu + thumbnails to load. Run with -RestartExplorer to do it automatically.' }
Write-Host 'Start the manager from' "$inst\MovieTagger.exe"
