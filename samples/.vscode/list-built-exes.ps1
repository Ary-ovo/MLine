[CmdletBinding()]
param(
    [string]$Configuration = "Debug"
)

$ErrorActionPreference = "Stop"
$workspace = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path

$ignoredDirs = "\\(\.git|\.vs|\.vscode)($|\\)"
$executables = Get-ChildItem -Path $workspace -Filter *.exe -File -Recurse |
    Where-Object { $_.FullName -notmatch $ignoredDirs } |
    Sort-Object LastWriteTime -Descending |
    Select-Object -First 20

if (!$executables) {
    Write-Host "No .exe files were found under $workspace"
    exit 0
}

Write-Host "Recent executables:"
foreach ($exe in $executables) {
    $relative = Resolve-Path -LiteralPath $exe.FullName -Relative
    Write-Host ("  {0}    {1}" -f $relative, $exe.LastWriteTime)
}
