[CmdletBinding()]
param(
    [string]$OutputDir = "03. Testing/visual-references",
    [string]$Seed = "0x9e3779b9",
    [switch]$UpdateReferences
)

$ErrorActionPreference = "Stop"
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot ".."))
$python = if ($env:PYTHON) { $env:PYTHON }
          elseif (Get-Command python -ErrorAction SilentlyContinue) { "python" }
          else { "python3" }
$programName = if ($IsWindows -or $env:OS -eq "Windows_NT") { "program.exe" } else { "program" }
$exe = [IO.Path]::GetFullPath((Join-Path $root (Join-Path ".pio/build/native" $programName)))
$referenceDir = if ([IO.Path]::IsPathRooted($OutputDir)) {
    [IO.Path]::GetFullPath($OutputDir)
}
else {
    [IO.Path]::GetFullPath((Join-Path $root $OutputDir))
}
$expectedNames = @(
    "01_title_eggs.png",
    "02_stage_day.png",
    "03_stage_night.png",
    "04_minigame.png",
    "05_evolution_lv100.png",
    "06_stats_dex.png",
    "07_pet_hug.png",
    "08_aod_dim.png"
)
$scratchRoot = Join-Path ([IO.Path]::GetTempPath()) (
    "m5-stopwatch-qa-" + [guid]::NewGuid().ToString("N")
)
$runA = Join-Path $scratchRoot "run-a"
$runB = Join-Path $scratchRoot "run-b"

function Get-Sha256 {
    param([string]$Path)

    $stream = [System.IO.File]::OpenRead($Path)
    try {
        $sha256 = [System.Security.Cryptography.SHA256]::Create()
        try {
            return [System.BitConverter]::ToString($sha256.ComputeHash($stream))
        }
        finally {
            $sha256.Dispose()
        }
    }
    finally {
        $stream.Dispose()
    }
}

try {
    Push-Location $root
    try {
        & pio run -e native
        if ($LASTEXITCODE -ne 0) { throw "Native simulator build failed." }
    }
    finally {
        Pop-Location
    }

    if (-not (Test-Path -LiteralPath $exe)) {
        throw "Native simulator executable not found: $exe"
    }

    & $exe --qa-save-tests
    if ($LASTEXITCODE -ne 0) { throw "Native save/QA tests failed." }

    $storageDir = Join-Path $scratchRoot "storage"
    New-Item -ItemType Directory -Force -Path $storageDir | Out-Null
    Push-Location $storageDir
    try {
        & $exe --qa-storage-tests
        if ($LASTEXITCODE -ne 0) { throw "Native save-storage tests failed." }
    }
    finally {
        Pop-Location
    }

    New-Item -ItemType Directory -Force -Path $runA, $runB | Out-Null
    Push-Location $root
    try {
        & $exe --qa-shots $runA --qa-seed $Seed
        if ($LASTEXITCODE -ne 0) { throw "First screenshot replay failed." }
        & $exe --qa-shots $runB --qa-seed $Seed
        if ($LASTEXITCODE -ne 0) { throw "Second screenshot replay failed." }
    }
    finally {
        Pop-Location
    }

    $mismatches = 0
    foreach ($dir in @($runA, $runB)) {
        $actualNames = @(Get-ChildItem -LiteralPath $dir -Filter "*.png" -File |
            ForEach-Object { $_.Name })
        if ($actualNames.Count -ne $expectedNames.Count) {
            Write-Output "FAIL: Expected $($expectedNames.Count) screenshots in $dir, found $($actualNames.Count)."
            $mismatches++
        }
        foreach ($name in $expectedNames) {
            if ($actualNames -notcontains $name) {
                Write-Output "FAIL: Missing expected screenshot $name in $dir."
                $mismatches++
            }
        }
    }

    foreach ($name in $expectedNames) {
        $fileA = Join-Path $runA $name
        $fileB = Join-Path $runB $name
        if ((Test-Path -LiteralPath $fileA) -and
            (Test-Path -LiteralPath $fileB)) {
            $hashA = Get-Sha256 -Path $fileA
            $hashB = Get-Sha256 -Path $fileB
            if ($hashA -ne $hashB) {
                Write-Output "FAIL: Replayed screenshot differs: $name"
                $mismatches++
            }
        }
    }

    if ($mismatches -eq 0 -and $UpdateReferences) {
        New-Item -ItemType Directory -Force -Path $referenceDir | Out-Null
        foreach ($name in $expectedNames) {
            Copy-Item -LiteralPath (Join-Path $runA $name) `
                -Destination (Join-Path $referenceDir $name) -Force
        }
        Write-Output "Updated screenshot references in $referenceDir."
    }
    elseif (-not $UpdateReferences) {
        foreach ($name in $expectedNames) {
            $actual = Join-Path $runA $name
            $reference = Join-Path $referenceDir $name
            if (-not (Test-Path -LiteralPath $reference)) {
                Write-Output "FAIL: Missing screenshot reference: $reference"
                $mismatches++
            }
            elseif (Test-Path -LiteralPath $actual) {
                $actualHash = Get-Sha256 -Path $actual
                $referenceHash = Get-Sha256 -Path $reference
                if ($actualHash -ne $referenceHash) {
                    Write-Output "FAIL: Screenshot differs from reference: $name"
                    $mismatches++
                }
            }
        }
    }

    if ($mismatches -ne 0) {
        Write-Output "Native visual QA failed with $mismatches issue(s)."
        exit 1
    }

    Push-Location $root
    try {
        & $python tools/build_icons.py --check
        if ($LASTEXITCODE -ne 0) { throw "Icon asset check failed." }
        # Background, portrait and voice headers must match assets/raw
        # (needs Pillow and ffmpeg on PATH, like the generator itself).
        & $python tools/build_assets.py --check
        if ($LASTEXITCODE -ne 0) { throw "Media asset check failed." }
    }
    finally {
        Pop-Location
    }

    Write-Output "Native save tests, asset check, and 8-shot replay/reference checks passed (seed $Seed)."
}
finally {
    if (Test-Path -LiteralPath $scratchRoot) {
        Remove-Item -LiteralPath $scratchRoot -Recurse -Force
    }
}
