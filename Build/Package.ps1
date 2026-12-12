# Build the Win64 editor plugin from a clean input tree, independent of the validation project.
[CmdletBinding()]
param(
    [string] $Engine = (Join-Path $env:USERPROFILE 'Epic Games\UE_5.9')
)

$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$uat = (Resolve-Path -LiteralPath (Join-Path $Engine 'Engine\Build\BatchFiles\RunUAT.bat')).Path
$descriptor = Get-Content -LiteralPath "$repo\MinToon.uplugin" -Raw -Encoding UTF8 | ConvertFrom-Json
$dist = Join-Path $repo 'Dist'
$archive = Join-Path $dist "MinToon-$($descriptor.VersionName)-UE5.9-Win64.zip"
$tempRoot = [IO.Path]::GetFullPath([IO.Path]::GetTempPath())
$work = Join-Path $tempRoot ("MinToon-" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $work | Out-Null
try {
    # BuildPlugin copies everything alongside the descriptor, including untracked files.
    $inputDir = Join-Path $work 'Input\MinToon'
    $plugin = Join-Path $work 'MinToon'
    New-Item -ItemType Directory -Path "$inputDir\Content\Python\mintoon" -Force | Out-Null
    Copy-Item -LiteralPath "$repo\MinToon.uplugin","$repo\Source" -Destination $inputDir -Recurse
    Copy-Item -Path "$repo\Content\Python\mintoon\*.py" -Destination "$inputDir\Content\Python\mintoon"

    & $uat BuildPlugin "-Plugin=$inputDir\MinToon.uplugin" "-Package=$plugin" -NoTargetPlatforms -StrictIncludes -Rocket -UTF8Output
    if ($LASTEXITCODE -ne 0) { throw "BuildPlugin failed ($LASTEXITCODE)" }

    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $zip = [IO.Compression.ZipFile]::Open("$work\MinToon.zip", 'Create')
    try {
        $files = @('MinToon.uplugin', 'Binaries\Win64\UnrealEditor-MinToonEditor.dll',
                   'Binaries\Win64\UnrealEditor.modules', 'Content\Python\mintoon\__init__.py', 'Content\Python\mintoon\settings.py')
        foreach ($source in Get-ChildItem -LiteralPath "$plugin\Source" -Recurse -File) {
            if ($source.Extension -in '.cpp', '.h', '.cs') {
                $files += $source.FullName.Substring($plugin.Length + 1)
            }
        }
        foreach ($file in $files) {
            $entry = "MinToon/" + $file.Replace('\','/')
            [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, "$plugin\$file", $entry) | Out-Null
        }
        [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, "$repo\README.md", 'MinToon/README.md') | Out-Null
    } finally {
        $zip.Dispose()
    }
    New-Item -ItemType Directory -Force -Path $dist | Out-Null
    Copy-Item -LiteralPath "$work\MinToon.zip" -Destination $archive -Force
    Get-FileHash -LiteralPath $archive -Algorithm SHA256 | Format-List
} finally {
    $folder = Get-Item -LiteralPath $work -Force
    if ($folder.FullName -ne $work -or $folder.Parent.FullName -ne $tempRoot.TrimEnd('\') -or
        $folder.Name -notmatch '^MinToon-[0-9a-f]{32}$' -or ($folder.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Unexpected temporary directory $work"
    }
    Remove-Item -LiteralPath $folder.FullName -Recurse -Force
}
