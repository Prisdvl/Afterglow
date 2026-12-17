param(
    [Parameter(Mandatory)] [string] $StageDir,
    [Parameter(Mandatory)] [string] $InnoCompiler,
    [Parameter(Mandatory)] [string] $OutputDir
)

$ErrorActionPreference = 'Stop'
$stage = (Resolve-Path -LiteralPath $StageDir).Path
$compiler = (Resolve-Path -LiteralPath $InnoCompiler).Path
$required = @(
    'Afterglow.exe',
    'Afterglow/Binaries/Win64/Afterglow-Win64-Shipping.exe',
    'Afterglow/Binaries/Win64/vcruntime140.dll',
    'Afterglow/Content/UI/Fonts/DroidSansFallback.ttf'
)
foreach ($file in $required) {
    if (!(Test-Path -LiteralPath (Join-Path $stage $file) -PathType Leaf)) {
        throw "Missing staged file: $file"
    }
}

$versionLine = Select-String -LiteralPath "$PSScriptRoot/../Config/DefaultGame.ini" -Pattern '^ProjectVersion=(.+)$'
$version = $versionLine.Matches[0].Groups[1].Value
$output = (New-Item -ItemType Directory -Force -Path $OutputDir).FullName
$setupName = "Afterglow_Setup_v$version.exe"
$zipName = "Afterglow_Portable_v$version.zip"
$zip = Join-Path $output $zipName
$checksums = Join-Path $output 'SHA256SUMS.txt'
if ((Test-Path -LiteralPath $zip) -or (Test-Path -LiteralPath $checksums) -or
    (Test-Path -LiteralPath (Join-Path $output $setupName))) {
    throw 'Choose an output directory without existing release artifacts.'
}

& $compiler "/DStageDir=$stage" "/O$output" "/FAfterglow_Setup_v$version" "$PSScriptRoot/AfterglowSetup.iss"
if ($LASTEXITCODE -ne 0) { throw "Inno Setup failed ($LASTEXITCODE)." }

Add-Type -AssemblyName System.IO.Compression.FileSystem
$archive = [IO.Compression.ZipFile]::Open($zip, [IO.Compression.ZipArchiveMode]::Create)
try {
    $prefix = "Afterglow_v${version}_Portable"
    Get-ChildItem -LiteralPath $stage -File -Recurse | ForEach-Object {
        $relative = $_.FullName.Substring($stage.Length + 1).Replace('\', '/')
        [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
            $archive, $_.FullName, "$prefix/$relative", [IO.Compression.CompressionLevel]::Fastest
        )
    }
} finally {
    $archive.Dispose()
}

$setupName, $zipName | ForEach-Object {
    $hash = (Get-FileHash -LiteralPath (Join-Path $output $_) -Algorithm SHA256).Hash.ToLowerInvariant()
    "$hash *$_"
} | Set-Content -LiteralPath $checksums -Encoding ascii
