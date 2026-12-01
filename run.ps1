param(
    [ValidateRange(1, 65535)]
    [int]$Port = 8765
)

$ErrorActionPreference = 'Stop'
Push-Location -LiteralPath $PSScriptRoot
try {
    $sqliteDll = Join-Path $env:WINDIR 'System32/winsqlite3.dll'
    gcc -std=c17 -O2 -Wall -Wextra -Wpedantic src/server.c src/canteen.c src/orders.c $sqliteDll -o canteen.exe -lws2_32
    if ($LASTEXITCODE -ne 0) {
        throw 'The C backend did not compile.'
    }
    & ./canteen.exe $Port
    if ($LASTEXITCODE -ne 0) {
        throw "The C server exited with code $LASTEXITCODE."
    }
} finally {
    Pop-Location
}
