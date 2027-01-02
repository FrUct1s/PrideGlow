# Puts the compiled Pride Glow mod into Windhawk. Install.cmd starts it. Needs administrator rights.
# If the mod is already there, it is updated and keeps its settings.
# AI (Copilot): Claude writes most of the code, and FrUct1s plans, reviews and tests.
param([string]$Data = (Join-Path $env:ProgramData 'Windhawk'), [string]$Mods = 'HKLM:\SOFTWARE\Windhawk\Engine\Mods', [switch]$Test)
$ErrorActionPreference = 'Stop'

$administrator = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
if (-not $administrator -and -not $Test) {
    Start-Process powershell.exe "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`"" -Verb RunAs
    exit
}

try {
    $service = Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Services\Windhawk' -ErrorAction SilentlyContinue
    if (-not $service -or $service.ImagePath -notmatch '^"?(.+)\\windhawk\.exe') { throw 'Windhawk is not installed. Get it from https://windhawk.net first.' }
    $program = $Matches[1]
    if (-not (Test-Path -LiteralPath "$Data\Engine")) { throw "$Data\Engine is missing. Start Windhawk once, then run this again." }

    $id = 'local@pride-glow'
    $library = (Get-ChildItem "$PSScriptRoot\64" -Filter "$id*.dll" | Select-Object -First 1).Name
    if ($library -notmatch '_([\d.]+)_\d+\.dll$') { throw 'The mod is missing. Unpack the whole zip first.' }
    $version = $Matches[1]

    foreach ($pair in @('32', 'i686-w64-mingw32'), @('64', 'x86_64-w64-mingw32')) {
        $target = "$Data\Engine\Mods\$($pair[0])"
        New-Item $target -ItemType Directory -Force | Out-Null
        # The files that every mod needs. Windhawk copies them from the same place when it compiles its first mod.
        foreach ($file in @('libc++.dll', 'libc++.whl'), @('libunwind.dll', 'libunwind.whl'), @('windhawk-mod-shim.dll', 'windhawk-mod-shim.dll')) {
            if (-not (Test-Path -LiteralPath "$target\$($file[1])")) { Copy-Item -LiteralPath "$program\Compiler\$($pair[1])\bin\$($file[0])" "$target\$($file[1])" }
        }
        # A library with this name is the same build, and may be in use.
        if (-not (Test-Path -LiteralPath "$target\$library")) { Copy-Item -LiteralPath "$PSScriptRoot\$($pair[0])\$library" $target }
    }
    New-Item "$Data\ModsSource" -ItemType Directory -Force | Out-Null
    Copy-Item -LiteralPath "$PSScriptRoot\pride-glow.wh.cpp" "$Data\ModsSource\$id.wh.cpp" -Force

    $key = "$Mods\$id"
    if (-not (Test-Path -LiteralPath "$key\Settings")) { New-Item "$key\Settings" -Force | Out-Null }
    $there = (Get-Item -LiteralPath "$key\Settings").GetValueNames()
    $settings = [ordered]@{ glow = 1; others = 1; buttons = 1; taskbar = 0; moving = 0; 'selection.enabled' = 1; 'selection.fill' = 30; 'selection.border' = 65; 'selection.hover' = 1 }
    foreach ($name in $settings.Keys) { if ($there -notcontains $name) { New-ItemProperty -LiteralPath "$key\Settings" -Name $name -Value $settings[$name] -PropertyType DWord | Out-Null } }
    foreach ($name in 'Disabled', 'LoggingEnabled') { New-ItemProperty -LiteralPath $key -Name $name -Value 0 -PropertyType DWord -Force | Out-Null }
    # The library comes last, so that Windhawk never loads the mod without its settings.
    foreach ($pair in @('Include', 'windhawk.exe|explorer.exe'), @('Exclude', ''), @('Architecture', ''), @('Version', $version), @('LibraryFileName', $library)) {
        New-ItemProperty -LiteralPath $key -Name $pair[0] -Value $pair[1] -PropertyType String -Force | Out-Null
    }
    Write-Host "Pride Glow $version is installed. You find it in Windhawk." -ForegroundColor Green
}
catch {
    Write-Host "Stopped: $($_.Exception.Message)" -ForegroundColor Red
    if ($Test) { exit 1 }
}
if (-not $Test) { Read-Host 'Press Enter to close' | Out-Null }
