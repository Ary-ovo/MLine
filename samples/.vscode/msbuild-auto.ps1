[CmdletBinding()]
param(
    [ValidateSet("Build", "Rebuild", "Clean")]
    [string]$Target = "Build",

    [string]$Configuration = "Debug",

    [string]$Platform = "auto",

    [string]$ProjectPath = ""
)

$ErrorActionPreference = "Stop"

function Get-WorkspaceRoot {
    return (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
}

function Get-BuildFile {
    param(
        [string]$Workspace,
        [string]$RequestedPath
    )

    if ($RequestedPath) {
        $candidate = if ([System.IO.Path]::IsPathRooted($RequestedPath)) {
            $RequestedPath
        } else {
            Join-Path $Workspace $RequestedPath
        }

        if (!(Test-Path $candidate)) {
            throw "ProjectPath was set, but the file does not exist: $candidate"
        }

        return Get-Item $candidate
    }

    $ignoredDirs = "\\(\.git|\.vs|\.vscode|bin|obj|Debug|Release|x64|Win32)($|\\)"
    $patterns = @("*.sln", "*.vcxproj", "*.csproj")

    foreach ($pattern in $patterns) {
        $matches = Get-ChildItem -Path $Workspace -Filter $pattern -File -Recurse |
            Where-Object { $_.FullName -notmatch $ignoredDirs } |
            Sort-Object @{ Expression = { $_.DirectoryName.Length } }, Name

        if ($matches) {
            return $matches[0]
        }
    }

    throw "No .sln, .vcxproj, or .csproj file was found under $Workspace"
}

function Get-MSBuild {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"

    if (Test-Path $vswhere) {
        $found = & $vswhere -latest -products * -requires Microsoft.Component.MSBuild -find "MSBuild\**\Bin\MSBuild.exe"
        if ($found) {
            $preferred = $found | Where-Object { $_ -match "\\MSBuild\\Current\\Bin\\MSBuild\.exe$" } | Select-Object -First 1
            if ($preferred) {
                return $preferred
            }

            return ($found | Select-Object -First 1)
        }
    }

    $fromPath = Get-Command msbuild.exe -ErrorAction SilentlyContinue
    if ($fromPath) {
        return $fromPath.Source
    }

    throw "MSBuild was not found. Install Visual Studio 2022 or Build Tools with the C++ desktop workload."
}

function Get-ProjectConfigurations {
    param([System.IO.FileInfo]$BuildFile)

    $text = Get-Content -LiteralPath $BuildFile.FullName -Raw
    $pairs = New-Object System.Collections.Generic.List[string]

    if ($BuildFile.Extension -ieq ".sln") {
        foreach ($match in [regex]::Matches($text, "(?m)^\s*([A-Za-z0-9_ .+#-]+)\|([A-Za-z0-9_ .+#-]+)\s*=")) {
            $pairs.Add(("{0}|{1}" -f $match.Groups[1].Value.Trim(), $match.Groups[2].Value.Trim()))
        }
    } else {
        foreach ($match in [regex]::Matches($text, "<ProjectConfiguration\s+Include=""([^""]+)""")) {
            $pairs.Add($match.Groups[1].Value.Trim())
        }
    }

    return $pairs | Sort-Object -Unique
}

function Resolve-BuildConfiguration {
    param(
        [string[]]$AvailablePairs,
        [string]$RequestedConfiguration,
        [string]$RequestedPlatform
    )

    if (!$AvailablePairs -or $AvailablePairs.Count -eq 0) {
        return @{
            Configuration = $RequestedConfiguration
            Platform = $(if ($RequestedPlatform -eq "auto") { "x64" } else { $RequestedPlatform })
        }
    }

    $selectedConfiguration = $RequestedConfiguration
    $configs = $AvailablePairs | ForEach-Object { ($_ -split "\|", 2)[0] } | Sort-Object -Unique

    if ($configs -notcontains $selectedConfiguration) {
        $selectedConfiguration = ($configs | Where-Object { $_ -ieq "Debug" } | Select-Object -First 1)
        if (!$selectedConfiguration) {
            $selectedConfiguration = $configs[0]
        }
    }

    $platformsForConfig = $AvailablePairs |
        Where-Object { ($_ -split "\|", 2)[0] -eq $selectedConfiguration } |
        ForEach-Object { ($_ -split "\|", 2)[1] } |
        Sort-Object -Unique

    if ($RequestedPlatform -ne "auto" -and $platformsForConfig -contains $RequestedPlatform) {
        $selectedPlatform = $RequestedPlatform
    } else {
        $selectedPlatform = ($platformsForConfig | Where-Object { $_ -ieq "x64" } | Select-Object -First 1)
        if (!$selectedPlatform) {
            $selectedPlatform = ($platformsForConfig | Where-Object { $_ -ieq "Win32" } | Select-Object -First 1)
        }
        if (!$selectedPlatform) {
            $selectedPlatform = $platformsForConfig[0]
        }
    }

    return @{
        Configuration = $selectedConfiguration
        Platform = $selectedPlatform
    }
}

$workspace = Get-WorkspaceRoot
$buildFile = Get-BuildFile -Workspace $workspace -RequestedPath $ProjectPath
$msbuild = Get-MSBuild
$availablePairs = @(Get-ProjectConfigurations -BuildFile $buildFile)
$resolved = Resolve-BuildConfiguration -AvailablePairs $availablePairs -RequestedConfiguration $Configuration -RequestedPlatform $Platform

$msbuildArgs = @(
    $buildFile.FullName,
    "/m",
    "/t:$Target",
    "/p:Configuration=$($resolved.Configuration)",
    "/p:Platform=$($resolved.Platform)"
)

Write-Host "Workspace: $workspace"
Write-Host "Build file: $($buildFile.FullName)"
Write-Host "MSBuild: $msbuild"
Write-Host "Target: $Target"
Write-Host "Configuration: $($resolved.Configuration)"
Write-Host "Platform: $($resolved.Platform)"
Write-Host ""

& $msbuild @msbuildArgs
exit $LASTEXITCODE
