$ErrorActionPreference = 'Stop'

$buildSolution = Join-Path $PSScriptRoot 'Intermediate\Sln\SolarEngine.sln'
$rootSolution = Join-Path $PSScriptRoot 'SolarEngine.sln'
$content = [System.IO.File]::ReadAllText($buildSolution)

# Solution folders are logical entries; only relocate relative project paths.
$content = [regex]::Replace($content,
    '(?m)^(?<prefix>Project\("\{(?<type>[^}]+)\}"\) = "[^"]*", ")(?<path>[^"]+)(?<suffix>", "\{[^}]+\}")',
    [System.Text.RegularExpressions.MatchEvaluator] {
        param($match)

        $projectPath = $match.Groups['path'].Value
        if ($match.Groups['type'].Value -eq '2150E333-8FDC-42A3-9474-1A3956D46DE8' -or
            [System.IO.Path]::IsPathRooted($projectPath)) {
            return $match.Value
        }

        return $match.Groups['prefix'].Value + 'Intermediate\Sln\' + $projectPath + $match.Groups['suffix'].Value
    })

# Preserve the timestamp when nothing changed so Visual Studio does not reload unnecessarily.
if ((Test-Path -LiteralPath $rootSolution) -and
    [string]::Equals([System.IO.File]::ReadAllText($rootSolution), $content, [System.StringComparison]::Ordinal)) {
    exit 0
}

[System.IO.File]::WriteAllText($rootSolution, $content, [System.Text.UTF8Encoding]::new($false))
Write-Output "Synchronized: $rootSolution"
