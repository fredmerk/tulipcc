# SPDX-License-Identifier: MIT
param([switch]$Run, [string]$ToolchainBin = $env:TULIP_DESKTOP_TOOLCHAIN,
      [string]$SdlRoot = $env:TULIP_DESKTOP_SDL, [string]$Python = $env:TULIP_DESKTOP_PYTHON)
$ErrorActionPreference = 'Stop'
& (Join-Path $PSScriptRoot 'Simulate-Tulip.ps1') -BuildOnly:(-not $Run) -SkipBuild:$Run `
    -ToolchainBin $ToolchainBin -SdlRoot $SdlRoot -Python $Python
