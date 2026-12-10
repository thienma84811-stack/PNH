$ErrorActionPreference = 'Stop'
$repoRoot = $PSScriptRoot
Push-Location -LiteralPath $repoRoot
try {
    & .\build.ps1
    if ($LASTEXITCODE -ne 0) { throw "Build failed with exit code $LASTEXITCODE." }

    & .\build\pnh_tests.exe
    if ($LASTEXITCODE -ne 0) { throw "PNH test suite failed with exit code $LASTEXITCODE." }

    & .\tests\cli_smoke.ps1

    $examples = Get-ChildItem -LiteralPath .\examples -Filter *.pnh -File
    foreach ($example in $examples) {
        Write-Host "[CHECK] $($example.Name)"
        & .\build\pnh.exe check $example.FullName
        if ($LASTEXITCODE -ne 0) { throw "Syntax/type check failed for '$($example.Name)'." }

        Write-Host "[RUN] $($example.Name)"
        & .\build\pnh.exe run $example.FullName
        if ($LASTEXITCODE -ne 0) { throw "Execution failed for '$($example.Name)'." }
    }

    Write-Host "Verification complete: build, native tests, CLI smoke tests, and $($examples.Count) examples passed."
} finally {
    Pop-Location
}
