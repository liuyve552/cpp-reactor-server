param(
    [int]$Port = 8080,
    [string]$Configuration = "Release"
)

$ErrorActionPreference = "Stop"
$Root = Resolve-Path (Join-Path $PSScriptRoot "..")
$Build = Join-Path $Root "build-windows"
$Exe = Join-Path $Build "$Configuration\reactor_server_windows.exe"

cmake -S $Root -B $Build -A x64
cmake --build $Build --config $Configuration

$log = Join-Path $Build "server-windows.log"
$proc = Start-Process -FilePath $Exe -ArgumentList @("--port", $Port, "--threads", 4, "--root", (Join-Path $Root "static")) -NoNewWindow -PassThru -RedirectStandardError $log
try {
    Start-Sleep -Seconds 1
    $index = Invoke-WebRequest -UseBasicParsing "http://127.0.0.1:$Port/"
    if ($index.Content -notmatch "CppReactorServer") { throw "index response check failed" }
    $hello = Invoke-WebRequest -UseBasicParsing "http://127.0.0.1:$Port/hello.txt"
    if ($hello.Content -notmatch "hello from") { throw "hello.txt response check failed" }
    Write-Host "smoke test passed on port $Port"
} finally {
    if (-not $proc.HasExited) { Stop-Process -Id $proc.Id -Force }
}