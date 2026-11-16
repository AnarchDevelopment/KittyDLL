<#
    build.ps1 - Build de KittyDLL (Amatayakul Client).

    Uso rapido:
        .\build.ps1                     # Release, target KittyDLL (correr desde Base\)
        .\build.ps1 -Config Debug       # Debug
        .\build.ps1 -Clean              # borra build\ y reconfigura
        .\build.ps1 -Reconfigure        # solo vuelve a correr CMake
        .\build.ps1 -Jobs 8             # limite de procesos de compilacion

    Si el juego esta abierto con el DLL inyectado, el linker falla con LNK1104
    porque el archivo esta bloqueado. El script mueve el DLL viejo a un .old,
    relinkea y despues borra el sobrante.
#>
[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release', 'RelWithDebInfo', 'MinSizeRel')]
    [string]$Config = 'Release',

    [string]$Target = 'KittyDLL',

    [string]$Generator = 'Visual Studio 18 2026',

    [switch]$Clean,

    [switch]$Reconfigure,

    [int]$Jobs = 0
)

$ErrorActionPreference = 'Stop'

$root  = Split-Path -Parent $MyInvocation.MyCommand.Path
$src   = $root
$build = Join-Path $root 'build'
$dll   = Join-Path $build "$Config\KittyDLL.dll"

function Write-Step([string]$text) {
    Write-Host ""
    Write-Host "==> $text" -ForegroundColor Cyan
}

function Test-FileLocked([string]$path) {
    if (-not (Test-Path -LiteralPath $path)) { return $false }
    try {
        $fs = [System.IO.File]::Open($path, 'Open', 'ReadWrite', 'None')
        $fs.Close()
        return $false
    }
    catch {
        return $true
    }
}

if (-not (Test-Path -LiteralPath (Join-Path $src 'CMakeLists.txt'))) {
    throw "No se encontro CMakeLists.txt en '$src'."
}

if ($Clean -and (Test-Path -LiteralPath $build)) {
    Write-Step "Limpiando $build"
    Remove-Item -LiteralPath $build -Recurse -Force
}

$cache = Join-Path $build 'CMakeCache.txt'
if ($Clean -or $Reconfigure -or -not (Test-Path -LiteralPath $cache)) {
    Write-Step "Configurando CMake ($Generator, x64)"
    & cmake -S $src -B $build -G $Generator -A x64 -DCMAKE_TLS_VERIFY=OFF
    if ($LASTEXITCODE -ne 0) { throw "CMake configure fallo (exit $LASTEXITCODE)." }
}

# --- El DLL puede estar cargado por el juego: apartarlo antes de linkear. ---
$backup = $null
if (Test-FileLocked $dll) {
    Write-Step "KittyDLL.dll esta bloqueado (juego abierto); se mueve a .old"
    $backup = "$dll.old"
    try {
        if (Test-Path -LiteralPath $backup) { Remove-Item -LiteralPath $backup -Force }
        Move-Item -LiteralPath $dll -Destination $backup -Force
    }
    catch {
        Write-Warning "No se pudo mover el DLL bloqueado. Cerra el juego y volve a intentar."
        $backup = $null
    }
}

# --- Build ---
if ($Jobs -gt 0) {
    $jobsArgs = @('--parallel', "$Jobs")
} else {
    $jobsArgs = @('--parallel')
}

Write-Step "Compilando target $Target ($Config)"
$timer = [System.Diagnostics.Stopwatch]::StartNew()
& cmake --build $build --config $Config --target $Target @jobsArgs
$code = $LASTEXITCODE
$timer.Stop()
$elapsed = [int]$timer.Elapsed.TotalSeconds

if ($backup -and (Test-Path -LiteralPath $backup)) {
    Remove-Item -LiteralPath $backup -Force -ErrorAction SilentlyContinue
}

if ($code -ne 0) {
    throw "Build fallo (exit $code) despues de ${elapsed}s."
}

if (Test-Path -LiteralPath $dll) {
    $info = Get-Item -LiteralPath $dll
    $mb = [math]::Round($info.Length / 1MB, 2)
    $stamp = $info.LastWriteTime.ToString('yyyy-MM-dd HH:mm:ss')
    Write-Host ""
    Write-Host "OK  ${elapsed}s  ->  $($info.FullName)" -ForegroundColor Green
    Write-Host "    $mb MB  |  $stamp"
}
else {
    Write-Warning "El build termino pero no se encontro $dll"
}
