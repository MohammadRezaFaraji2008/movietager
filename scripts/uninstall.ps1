#Requires -RunAsAdministrator
$ErrorActionPreference = 'Continue'
$inst = Join-Path $env:ProgramFiles 'MovieTagger'
$exts = '.mp4', '.mkv', '.avi', '.mov', '.wmv', '.webm', '.m4v', '.flv'
$thumbClsid = '{5B0D7F52-3C1A-4E8B-9A64-2F1E8C7D4A10}'
$thumbCat   = '{e357fccd-a995-4576-b01f-234630154e96}'

Get-Process MovieTagger -ErrorAction SilentlyContinue | Stop-Process -Force
Get-AppxPackage -Name MovieTagger -ErrorAction SilentlyContinue | Remove-AppxPackage

$props = Get-ItemProperty 'HKLM:\SOFTWARE\MovieTagger\Fallback' -ErrorAction SilentlyContinue
foreach ($e in $exts) {
    Remove-Item "HKLM:\SOFTWARE\Classes\SystemFileAssociations\$e\shell\MovieTagger" -Recurse -Force -ErrorAction SilentlyContinue
    $k = "HKLM:\SOFTWARE\Classes\$e\ShellEx\$thumbCat"
    $orig = if ($props) { $props.$e } else { $null }
    if ($orig) { Set-ItemProperty -LiteralPath $k -Name '(default)' -Value $orig }   # restore original handler
    else       { Remove-Item $k -Force -ErrorAction SilentlyContinue }
}
Remove-Item "HKLM:\SOFTWARE\Classes\CLSID\$thumbClsid" -Recurse -Force -ErrorAction SilentlyContinue
Remove-Item 'HKLM:\SOFTWARE\MovieTagger' -Recurse -Force -ErrorAction SilentlyContinue

foreach ($store in 'My', 'TrustedPeople') {
    Get-ChildItem "Cert:\LocalMachine\$store" | Where-Object Subject -eq 'CN=MovieTagger' | Remove-Item -ErrorAction SilentlyContinue
}

Write-Host 'Restarting Explorer so it releases the DLL...'
Stop-Process -Name explorer -Force
Start-Sleep 2
Remove-Item $inst -Recurse -Force -ErrorAction SilentlyContinue
if (Test-Path $inst) { Write-Host "Could not delete $inst (DLL in use). Sign out/in and delete it manually." -ForegroundColor Yellow }
Write-Host "Your data in $env:LOCALAPPDATA\MovieTagger was kept." -ForegroundColor Green
