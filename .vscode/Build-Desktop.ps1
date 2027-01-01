# SPDX-License-Identifier: MIT
param([switch]$Run, [switch]$Modular, [ValidateSet('Debug', 'Release')][string]$Configuration = 'Debug',
      [string]$ToolchainBin = $env:TULIP_DESKTOP_TOOLCHAIN,
      [string]$SdlRoot = $env:TULIP_DESKTOP_SDL, [string]$Python = $env:TULIP_DESKTOP_PYTHON)
$ErrorActionPreference = 'Stop'
& (Join-Path $PSScriptRoot 'Simulate-Tulip.ps1') -BuildOnly:(-not $Run) -SkipBuild:$Run `
    -Modular:$Modular -Configuration $Configuration -ToolchainBin $ToolchainBin -SdlRoot $SdlRoot -Python $Python
