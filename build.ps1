# SPDX-License-Identifier: GPL-2.0-or-later
param([string]$Zig = 'zig')
$ErrorActionPreference = 'Stop'
$compiler = (Get-Command -Name $Zig -CommandType Application).Source
$scratch = New-Item -ItemType Directory -Path (Join-Path ([IO.Path]::GetTempPath()) ('mic-watch-build-' + [guid]::NewGuid()))
Push-Location -LiteralPath $scratch.FullName
try {
    $meter = Join-Path $PSScriptRoot 'src\meter.c'
    $panel = Join-Path $PSScriptRoot 'src\panel.c'
    & $compiler cc -target x86_64-windows-gnu -std=c11 -O2 -s -shared $meter $panel -luser32 -lgdi32 -o mic-watch.dll
    if ($LASTEXITCODE -ne 0) { throw 'The Windows helper failed to build.' }
    Copy-Item -LiteralPath '.\mic-watch.dll' -Destination (Join-Path $PSScriptRoot 'mic-watch.dll') -Force
} finally {
    Pop-Location
    foreach ($artifact in @('mic-watch.dll','meter.lib','mic-watch.lib')) {
        $file = Join-Path $scratch.FullName $artifact
        if (Test-Path -LiteralPath $file -PathType Leaf) { Remove-Item -LiteralPath $file }
    }
    if (!(Get-ChildItem -LiteralPath $scratch.FullName -Force)) { [IO.Directory]::Delete($scratch.FullName) }
}
