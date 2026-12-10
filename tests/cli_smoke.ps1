$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot
$executable = Join-Path $repoRoot 'build/pnh.exe'
if (-not (Test-Path -LiteralPath $executable)) {
    throw "PNH executable not found at '$executable'. Run build.ps1 first."
}
Set-Location -LiteralPath $repoRoot

$cases = @(
    @{ Name = 'help succeeds'; Args = @('--help'); Expected = 0 },
    @{ Name = 'version succeeds'; Args = @('--version'); Expected = 0 },
    @{ Name = 'help rejects extra arguments'; Args = @('--help', 'extra'); Expected = 2 },
    @{ Name = 'version rejects extra arguments'; Args = @('--version', 'extra'); Expected = 2 },
    @{ Name = 'repl rejects extra arguments'; Args = @('repl', 'extra'); Expected = 2 },
    @{ Name = 'run requires a file'; Args = @('run'); Expected = 2 },
    @{ Name = 'run rejects unknown flags'; Args = @('run', 'examples/hello.pnh', '--unknown'); Expected = 2 },
    @{ Name = 'run rejects unsupported file extensions'; Args = @('run', 'examples/hello.txt'); Expected = 2 },
    @{ Name = 'interpreter flag rejects bytecode'; Args = @('run', 'missing.pnhc', '--interp'); Expected = 2 },
    @{ Name = 'build requires a source file'; Args = @('build'); Expected = 2 },
    @{ Name = 'build rejects unknown options'; Args = @('build', 'examples/hello.pnh', '--output', 'build/out.pnhc'); Expected = 2 },
    @{ Name = 'build rejects non-source input'; Args = @('build', 'examples/hello.txt'); Expected = 2 },
    @{ Name = 'build rejects non-bytecode output extension'; Args = @('build', 'examples/hello.pnh', '-o', 'build/out.bin'); Expected = 2 },
    @{ Name = 'check requires one file'; Args = @('check'); Expected = 2 },
    @{ Name = 'check rejects extra arguments'; Args = @('check', 'examples/hello.pnh', 'extra'); Expected = 2 },
    @{ Name = 'check rejects unsupported file extensions'; Args = @('check', 'examples/hello.txt'); Expected = 2 },
    @{ Name = 'direct file invocation rejects extra arguments'; Args = @('examples/hello.pnh', 'extra'); Expected = 2 },
    @{ Name = 'valid source passes check'; Args = @('check', 'examples/hello.pnh'); Expected = 0 }
)

$failed = @()
foreach ($case in $cases) {
    $arguments = $case.Args
    $previousErrorAction = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    $output = & $executable @arguments 2>&1
    $actual = $LASTEXITCODE
    $ErrorActionPreference = $previousErrorAction
    if ($actual -ne $case.Expected) {
        $failed += "$($case.Name): expected exit $($case.Expected), got $actual. Output: $($output -join ' ')"
    } else {
        Write-Host "[PASS] $($case.Name)"
    }
}

if ($failed.Count -gt 0) {
    throw ($failed -join [Environment]::NewLine)
}

$blocker = Join-Path $repoRoot ("build/cli_smoke_blocker_" + [Guid]::NewGuid().ToString('N'))
Set-Content -LiteralPath $blocker -Value 'file blocks directory creation' -Encoding utf8
try {
    $arguments = @('build', 'examples/hello.pnh', '-o', "$blocker/output.pnhc")
    $previousErrorAction = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    $output = & $executable @arguments 2>&1
    $actual = $LASTEXITCODE
    $ErrorActionPreference = $previousErrorAction
    if ($actual -eq 1 -and (($output -join ' ') -match 'PNH-E422')) {
        Write-Host '[PASS] build reports output directory errors cleanly'
    } else {
        throw "build output path error: expected PNH-E422 and exit 1, got exit $actual. Output: $($output -join ' ')"
    }
} finally {
    Remove-Item -LiteralPath $blocker -Force -ErrorAction SilentlyContinue
}

Write-Host "Summary: $($cases.Count + 1)/$($cases.Count + 1) passed."
