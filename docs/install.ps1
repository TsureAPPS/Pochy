# Auto-instalador y actualizador oficial de Pochy para Windows (x86_64, sin administrador).
# Instala en %LOCALAPPDATA%\Pochy, agrega al PATH de usuario y crea acceso directo en Menú Inicio.
# Apunta siempre a la ultima release en https://github.com/TsureAPPS/Pochy/releases/latest
#
# Uso en PowerShell:
#   irm https://tsureapps.github.io/Pochy/install.ps1 | iex
#
# Uso con curl.exe:
#   curl.exe -fsSL https://tsureapps.github.io/Pochy/install.ps1 | powershell -NoProfile -ExecutionPolicy Bypass -Command -
#
# Opciones por variables de entorno (al usar "| iex"):
#   $env:POCHY_FORCE="1"            # Reinstalar aunque ya este en la ultima version
#   $env:POCHY_DESKTOP_SHORTCUT="1" # Crear tambien acceso directo en el Escritorio
#   $env:POCHY_NO_SHORTCUT="1"      # Omitir accesos directos
#   $env:POCHY_UNINSTALL="1"        # Desinstalar Pochy, accesos directos y PATH de usuario

param(
    [switch]$Force,
    [switch]$NoShortcut,
    [switch]$DesktopShortcut,
    [switch]$Uninstall,
    [string]$InstallDir = ""
)

$ErrorActionPreference = "Stop"

try {
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12 -bor [Net.SecurityProtocolType]::Tls13
} catch {
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
}

$RepoSlug = "TsureAPPS/Pochy"
$AssetName = "pochy-windows-x86_64.exe"
$InstalledExeName = "pochy.exe"

if (-not $Force -and ($env:POCHY_FORCE -eq "1" -or $env:POCHY_FORCE -eq "true")) { $Force = $true }
if (-not $NoShortcut -and ($env:POCHY_NO_SHORTCUT -eq "1" -or $env:POCHY_NO_SHORTCUT -eq "true")) { $NoShortcut = $true }
if (-not $DesktopShortcut -and ($env:POCHY_DESKTOP_SHORTCUT -eq "1" -or $env:POCHY_DESKTOP_SHORTCUT -eq "true")) { $DesktopShortcut = $true }
if (-not $Uninstall -and ($env:POCHY_UNINSTALL -eq "1" -or $env:POCHY_UNINSTALL -eq "true")) { $Uninstall = $true }

if ([string]::IsNullOrWhiteSpace($InstallDir)) {
    if (-not [string]::IsNullOrWhiteSpace($env:POCHY_INSTALL_DIR)) {
        $InstallDir = $env:POCHY_INSTALL_DIR
    } else {
        $localBase = if ($env:LOCALAPPDATA) { $env:LOCALAPPDATA } else { Join-Path $HOME "AppData\Local" }
        $InstallDir = Join-Path $localBase "Pochy"
    }
}

$BinDest = Join-Path $InstallDir $InstalledExeName
$VersionFile = Join-Path $InstallDir "version.txt"
$StartMenuDir = [Environment]::GetFolderPath("Programs")
$StartMenuShortcut = Join-Path $StartMenuDir "Pochy.lnk"
$DesktopDir = [Environment]::GetFolderPath("Desktop")
$DesktopShortcutPath = Join-Path $DesktopDir "Pochy.lnk"

function Normalize-Version([string]$Raw) {
    if ([string]::IsNullOrWhiteSpace($Raw)) { return "" }
    $clean = $Raw.Trim()
    if ($clean.StartsWith("v") -or $clean.StartsWith("V")) { $clean = $clean.Substring(1) }
    return ($clean -split "\s+")[0]
}

function Add-UserPath([string]$Dir) {
    $normTarget = $Dir.TrimEnd('\')
    $userPath = [Environment]::GetEnvironmentVariable("Path", "User")
    $entries = @()
    if (-not [string]::IsNullOrWhiteSpace($userPath)) {
        $entries = $userPath -split ';' | Where-Object { -not [string]::IsNullOrWhiteSpace($_) }
    }
    $alreadyInUser = $false
    foreach ($e in $entries) {
        if ($e.Trim().TrimEnd('\').Equals($normTarget, [System.StringComparison]::OrdinalIgnoreCase)) {
            $alreadyInUser = $true
            break
        }
    }
    if (-not $alreadyInUser) {
        $nextPath = if ($entries.Count -gt 0) { ($entries + $normTarget) -join ';' } else { $normTarget }
        [Environment]::SetEnvironmentVariable("Path", $nextPath, "User")
        Write-Host "[OK] Variable PATH de usuario actualizada: $normTarget" -ForegroundColor Green
    }

    $sessionEntries = ($env:Path -split ';') | Where-Object { -not [string]::IsNullOrWhiteSpace($_) }
    $inSession = $false
    foreach ($e in $sessionEntries) {
        if ($e.Trim().TrimEnd('\').Equals($normTarget, [System.StringComparison]::OrdinalIgnoreCase)) {
            $inSession = $true
            break
        }
    }
    if (-not $inSession) {
        $env:Path = "$normTarget;$env:Path"
    }
}

function Remove-UserPath([string]$Dir) {
    $normTarget = $Dir.TrimEnd('\')
    $userPath = [Environment]::GetEnvironmentVariable("Path", "User")
    if ([string]::IsNullOrWhiteSpace($userPath)) { return }
    $entries = $userPath -split ';' | Where-Object {
        -not [string]::IsNullOrWhiteSpace($_) -and
        -not $_.Trim().TrimEnd('\').Equals($normTarget, [System.StringComparison]::OrdinalIgnoreCase)
    }
    [Environment]::SetEnvironmentVariable("Path", ($entries -join ';'), "User")
}

function New-AppShortcut([string]$ShortcutPath, [string]$TargetExe, [string]$WorkingDir) {
    try {
        $shell = New-Object -ComObject WScript.Shell
        $sc = $shell.CreateShortcut($ShortcutPath)
        $sc.TargetPath = $TargetExe
        $sc.WorkingDirectory = $WorkingDir
        $sc.Description = "Pochy - Personajes y GIFs animados en tu escritorio"
        $sc.Save()
        return $true
    } catch {
        return $false
    }
}

if ($Uninstall) {
    foreach ($file in @($BinDest, $VersionFile, $StartMenuShortcut, $DesktopShortcutPath)) {
        if (Test-Path $file) {
            Remove-Item -Force $file -ErrorAction SilentlyContinue
        }
    }
    if ((Test-Path $InstallDir) -and ((Get-ChildItem -Force $InstallDir | Measure-Object).Count -eq 0)) {
        Remove-Item -Force $InstallDir -ErrorAction SilentlyContinue
    }
    Remove-UserPath $InstallDir
    Write-Host "[OK] Pochy desinstalado correctamente." -ForegroundColor Green
    Write-Host "     (Tus perfiles en %APPDATA%\Pochy se conservaron.)" -ForegroundColor Gray
    return
}

Write-Host "-> Consultando la ultima release de $RepoSlug..." -ForegroundColor Cyan
$LatestTag = ""
try {
    $req = [System.Net.HttpWebRequest]::Create("https://github.com/$RepoSlug/releases/latest")
    $req.AllowAutoRedirect = $true
    $req.UserAgent = "pochy-installer"
    $resp = $req.GetResponse()
    $finalUri = $resp.ResponseUri.AbsoluteUri
    $resp.Close()
    if ($finalUri -match "/releases/tag/([^/?#]+)") {
        $LatestTag = $Matches[1]
    }
} catch {
    try {
        $api = Invoke-RestMethod -Uri "https://api.github.com/repos/$RepoSlug/releases/latest" -Headers @{ "User-Agent" = "pochy-installer" }
        if ($api.tag_name) { $LatestTag = [string]$api.tag_name }
    } catch {
        $LatestTag = ""
    }
}

$LatestVer = Normalize-Version $LatestTag
$DownloadUrl = if ($LatestTag) {
    "https://github.com/$RepoSlug/releases/download/$LatestTag/$AssetName"
} else {
    "https://github.com/$RepoSlug/releases/latest/download/$AssetName"
}

$Mode = "install"
$InstalledVer = ""
if (Test-Path $BinDest) {
    $Mode = "update"
    if (Test-Path $VersionFile) {
        $InstalledVer = Normalize-Version (Get-Content $VersionFile -Raw -ErrorAction SilentlyContinue)
    }
}

if ($Mode -eq "update" -and -not $Force -and $InstalledVer -and $LatestVer -and ($InstalledVer -eq $LatestVer)) {
    Write-Host "[OK] Pochy v$InstalledVer ya esta instalado y actualizado en $BinDest." -ForegroundColor Green
    Add-UserPath $InstallDir
    return
}

if (-not (Test-Path $InstallDir)) {
    New-Item -ItemType Directory -Force -Path $InstallDir | Out-Null
}

$TmpFile = Join-Path $InstallDir ".pochy.tmp.$([guid]::NewGuid().ToString('N')).exe"

try {
    if ($Mode -eq "update") {
        $verInfo = if ($InstalledVer) { "v$InstalledVer -> $LatestTag" } else { "-> $LatestTag" }
        Write-Host "-> Actualizando Pochy ($verInfo)..." -ForegroundColor Cyan
    } else {
        $label = if ($LatestTag) { $LatestTag } else { "latest" }
        Write-Host "-> Instalando Pochy $label en $BinDest..." -ForegroundColor Cyan
    }

    if (Get-Command curl.exe -ErrorAction SilentlyContinue) {
        & curl.exe -fL --progress-bar $DownloadUrl -o $TmpFile
        if ($LASTEXITCODE -ne 0) { throw "curl.exe fallo al descargar $DownloadUrl" }
    } else {
        Invoke-WebRequest -Uri $DownloadUrl -OutFile $TmpFile -UseBasicParsing
    }

    if (-not (Test-Path $TmpFile) -or (Get-Item $TmpFile).Length -lt 1024) {
        throw "El archivo descargado esta vacio o incompleto."
    }

    # Verificar cabecera PE ("MZ") del ejecutable de Windows
    $header = [System.IO.File]::ReadAllBytes($TmpFile)[0..1]
    if ($header[0] -ne 0x4D -or $header[1] -ne 0x5A) {
        throw "El archivo descargado no parece un ejecutable valido de Windows (.exe)."
    }

    $BackupFile = "$BinDest.old"
    if (Test-Path $BackupFile) { Remove-Item -Force $BackupFile -ErrorAction SilentlyContinue }
    if (Test-Path $BinDest) {
        Move-Item -Force $BinDest $BackupFile
    }
    Move-Item -Force $TmpFile $BinDest
    if (Test-Path $BackupFile) { Remove-Item -Force $BackupFile -ErrorAction SilentlyContinue }
} finally {
    if (Test-Path $TmpFile) { Remove-Item -Force $TmpFile -ErrorAction SilentlyContinue }
}

if ($LatestTag) {
    Set-Content -Path $VersionFile -Value $LatestTag -NoNewline
}

if ($Mode -eq "update") {
    Write-Host "[OK] Pochy actualizado correctamente ($LatestTag) en $BinDest" -ForegroundColor Green
} else {
    $label = if ($LatestTag) { $LatestTag } else { "latest" }
    Write-Host "[OK] Pochy $label instalado correctamente en $BinDest" -ForegroundColor Green
}

Add-UserPath $InstallDir

if (-not $NoShortcut) {
    if (New-AppShortcut -ShortcutPath $StartMenuShortcut -TargetExe $BinDest -WorkingDir $InstallDir) {
        Write-Host "[OK] Acceso directo creado en Menu Inicio: $StartMenuShortcut" -ForegroundColor Green
    }
    if ($DesktopShortcut) {
        if (New-AppShortcut -ShortcutPath $DesktopShortcutPath -TargetExe $BinDest -WorkingDir $InstallDir) {
            Write-Host "[OK] Acceso directo creado en el Escritorio: $DesktopShortcutPath" -ForegroundColor Green
        }
    }
}

Write-Host "-> Listo. Abre 'Pochy' desde el Menu Inicio o ejecuta: pochy" -ForegroundColor Gray
