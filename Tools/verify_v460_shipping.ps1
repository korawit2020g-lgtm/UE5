<#
.SYNOPSIS
    UEZEST v4.6.0 (Phase D — Expanded /data/skin + ItemCpsMap + Wings/Vehicles,
    Missing Map Props via HISM, Dual-RHI Low..Epic Polish, 74/74 MapSweep,
    PSO Refresh & Launcher Delta-Patch) Win64 Shipping Verification Suite.

.DESCRIPTION
    Executes automated black-box verification against Packaged Win64 Shipping
    (Packaged_Shipping\Windows\UEZEST\Binaries\Win64\UEZEST-Win64-Shipping.exe):
      1. Static, Sync, IoStore/Pak & Launcher Delta-Patch Gates:
         - Tools\sync_client_data.py --check (4.6.0.83.1051, 23/23 TSVs)
         - ItemCpsMap.tsv (HEAD >= 500, WING == 111, VEHICLE == 167) &
           MapPropsRegistry.tsv (>= 13,500 rows across 35 maps), zero malformed/ctrl lines
         - UEZEST-Launcher.ps1 -NoGui -CheckOnly (v4.6.0, default DX11 + DX12 toggle)
         - Offline local HTTP delta-patch test (Python http.server serving subset manifest;
           1 deleted + 1 corrupted file -> Missing=1, Mismatch=1 -> -ApplyPatch -> 0 pending, SHA-256 verified)
         - UEZEST-Windows.pak (UEZEST_PCD3D_SM5.stable.upipelinecache >= 72,396 B, 23/23 RanData/*.tsv)
           & UEZEST-Windows.utoc (RanMaps/Props, RanChars/Gear, Weapons/Skins, Accessories, Armor, ArmorFemale)
      2. Offline Dual-RHI (-dx11 and -dx12) Full Polish Suite:
         - 74/74 Map Sweep (-RanTestStyle3 -RanTestMapSweep -RanTestMapSweepAll):
           MapsTested=74, FallbackCount=0, IndoorGrassViolations=0, IndoorPoleViolations=0,
           MissingLevelEff=0, MissingProps=0
         - CPS Coverage (-dx11 -RanTestCpsCoverage -RanTestArmor -RanTestCloseUp):
           TotalRows >= 10900, HeadMapped >= 495, WingMapped >= 111, VehicleMapped >= 167, Failed=0
         - Map Props (-dx11 & -dx12 -RanTestMapProps on w_school_01, w_school_02, w_city_01):
           Instances > 0, MissingAssets=0
         - Clean HUD baseline (DX11_CleanHUD_School01_Day: zero debug clutter, zero [PhaseC]/[PhaseD] spam)
         - Dual-RHI Low..Epic (0..3) Quality Comparison on L_RanSchool01 & L_RanMarket
           (Get-PngPlazaLuma >= 35.0 on Market across all presets) + DX11 1080p High PerfBench (>= 60 FPS)
      3. Live 2-Account Functional QA (-dx11 -RanTestStep10, jv111 host + jv222 guest, >= 68s cooldown):
         - SNETLOBBY_CHARJOIN (UIPhase=2), map props (Instances > 0, MissingAssets=0), .egp effects,
           expanded SFX, Rank/MMR, combat/skill/NPC/UI/trade/locker/pmarket/party/club checks,
           and zero fatal/ensure errors.

    Saves screenshots, logs, report.json, and report.md under Saved\Verify_v460\ (or -OutputDir).

.NOTES
    Does NOT modify product source files, Config/*.ini, UEZEST-Launcher.ps1, or D:\Juver2010\*.
    NEVER deletes primary test characters (CharIdx=0/1).
    Backs up and restores %LOCALAPPDATA%\UEZEST\Saved\Config\Windows\GameUserSettings.ini.
#>

[CmdletBinding()]
param(
    [string]$ProjectRoot = "",
    [string]$ExePath = "",
    [string]$OutputDir = "",
    [int]$TimeoutSeconds = 120,
    [string[]]$FilterScenarios = @(),
    [switch]$SkipIniBackup,
    [switch]$StopOnFailure,
    [switch]$SkipLive,
    [switch]$SkipLiveServer,
    [switch]$Live,
    [switch]$SkipDx12,
    [int]$HostCharIdx = 0,
    [int]$GuestCharIdx = 0
)

$ErrorActionPreference = "Stop"

if ([string]::IsNullOrWhiteSpace($ProjectRoot)) {
    $ProjectRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot ".."))
} else {
    $ProjectRoot = [System.IO.Path]::GetFullPath($ProjectRoot)
}

if ([string]::IsNullOrWhiteSpace($ExePath)) {
    $ExePath = Join-Path $ProjectRoot "Packaged_Shipping\Windows\UEZEST\Binaries\Win64\UEZEST-Win64-Shipping.exe"
} else {
    $ExePath = [System.IO.Path]::GetFullPath($ExePath)
}

if ([string]::IsNullOrWhiteSpace($OutputDir)) {
    $OutputDir = Join-Path $ProjectRoot "Saved\Verify_v460"
} else {
    $OutputDir = [System.IO.Path]::GetFullPath($OutputDir)
}

$EffectiveSkipLive = ($SkipLive -or $SkipLiveServer) -and (-not $Live)

$ShotsDir = Join-Path $OutputDir "Screenshots"
$ScenarioLogsDir = Join-Path $OutputDir "Logs"
$TempDir = Join-Path $OutputDir "Temp"
$LocalSavedDir = Join-Path $env:LOCALAPPDATA "UEZEST\Saved"
$LocalLogsDir = Join-Path $LocalSavedDir "Logs"
$PackagedSavedLogsDir = Join-Path $ProjectRoot "Packaged_Shipping\Windows\UEZEST\Saved\Logs"
$IniPath = Join-Path $LocalSavedDir "Config\Windows\GameUserSettings.ini"
$Ue5Python = "C:\Users\admin\Epic Games\UE_5.8\Engine\Binaries\ThirdParty\Python3\Win64\python.exe"
$UnrealPakExe = "C:\Users\admin\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealPak.exe"

$Script:LastAccountLoginUtc = @{}

# ---------------------------------------------------------------------------
# Helpers: Process Hygiene, Account Cooldown, INI, Logs, Screenshots, Audits
# ---------------------------------------------------------------------------

function Stop-LingeringUezest {
    foreach ($Name in @("UEZEST-Win64-Shipping", "UEZEST")) {
        Get-Process -Name $Name -ErrorAction SilentlyContinue | ForEach-Object {
            try { Stop-Process -Id $_.Id -Force -ErrorAction SilentlyContinue } catch {}
        }
    }
    Start-Sleep -Milliseconds 350
}

function Ensure-Directory([string]$DirPath) {
    if (-not (Test-Path -LiteralPath $DirPath)) {
        New-Item -ItemType Directory -Path $DirPath -Force | Out-Null
    }
}

function Wait-AccountCooldown([string]$AccountId, [int]$MinSpacingSec = 68) {
    if ([string]::IsNullOrWhiteSpace($AccountId)) { return }
    $Key = $AccountId.ToLowerInvariant()
    if ($Script:LastAccountLoginUtc.ContainsKey($Key)) {
        $Elapsed = ([datetime]::UtcNow - $Script:LastAccountLoginUtc[$Key]).TotalSeconds
        $Remaining = [math]::Ceiling($MinSpacingSec - $Elapsed)
        if ($Remaining -gt 0) {
            Write-Host "[Cooldown] Waiting ${Remaining}s before reusing live account '$AccountId' (AgentServer Code=23 guard)..." -ForegroundColor Yellow
            Start-Sleep -Seconds $Remaining
        }
    }
    $Script:LastAccountLoginUtc[$Key] = [datetime]::UtcNow
}

function Get-FileSha256Lower([string]$FilePath) {
    $Sha = [System.Security.Cryptography.SHA256]::Create()
    $Fs = [System.IO.File]::Open($FilePath, [System.IO.FileMode]::Open, [System.IO.FileAccess]::Read, [System.IO.FileShare]::Read)
    try {
        $HashBytes = $Sha.ComputeHash($Fs)
        $Sb = New-Object System.Text.StringBuilder(64)
        foreach ($B in $HashBytes) {
            [void]$Sb.AppendFormat("{0:x2}", $B)
        }
        return $Sb.ToString()
    } finally {
        $Fs.Dispose()
        $Sha.Dispose()
    }
}

function Get-FreeTcpPort {
    $Listener = New-Object System.Net.Sockets.TcpListener([System.Net.IPAddress]::Loopback, 0)
    $Listener.Start()
    try {
        return ([System.Net.IPEndPoint]$Listener.LocalEndpoint).Port
    } finally {
        $Listener.Stop()
    }
}

function Set-IniV460Profile {
    param(
        [string]$TargetIniPath,
        [string]$GraphicsRHI = "DX11",
        [int]$QualityPreset = 2,
        [int]$ResX = 1920,
        [int]$ResY = 1080,
        [bool]$VSync = $false,
        [int]$LightingMood = 0,
        [bool]$WeatherRain = $false,
        [bool]$CloudShadows = $true,
        [bool]$CharRimAndDof = $true,
        [bool]$CombatShake = $true,
        [int]$UiTheme = 0,
        [bool]$GrassFoliage = $true,
        [bool]$WetRoadPbr = $true,
        [bool]$MagicCircleVfx = $true,
        [bool]$VolumetricSun = $true,
        [double]$BGMVolume = 0.70,
        [double]$SFXVolume = 0.85,
        [bool]$MuteAudio = $true
    )

    Ensure-Directory (Split-Path -Parent $TargetIniPath)
    $ResScale = switch ($QualityPreset) { 0 { 75 } 1 { 85 } 2 { 100 } 3 { 100 } default { 100 } }
    $NightBool = ($LightingMood -eq 2)
    $RhiToken = if ($GraphicsRHI -and $GraphicsRHI.Trim().ToUpperInvariant() -eq "DX12") { "DX12" } else { "DX11" }
    $BgmStr = $BGMVolume.ToString("0.00", [System.Globalization.CultureInfo]::InvariantCulture)
    $SfxStr = $SFXVolume.ToString("0.00", [System.Globalization.CultureInfo]::InvariantCulture)

    $Lines = @(
        ";METADATA=(Diff=true, UseCommands=true)",
        "[ScalabilityGroups]",
        "sg.ResolutionQuality=$ResScale",
        "sg.ViewDistanceQuality=$QualityPreset",
        "sg.AntiAliasingQuality=$QualityPreset",
        "sg.ShadowQuality=$QualityPreset",
        "sg.GlobalIlluminationQuality=$QualityPreset",
        "sg.ReflectionQuality=$QualityPreset",
        "sg.PostProcessQuality=$QualityPreset",
        "sg.TextureQuality=$QualityPreset",
        "sg.EffectsQuality=$QualityPreset",
        "sg.FoliageQuality=$QualityPreset",
        "sg.ShadingQuality=$QualityPreset",
        "sg.LandscapeQuality=$QualityPreset",
        "",
        "[/Script/Engine.GameUserSettings]",
        "bUseVSync=$(if ($VSync) { 'True' } else { 'False' })",
        "bUseDynamicResolution=False",
        "ResolutionSizeX=$ResX",
        "ResolutionSizeY=$ResY",
        "LastUserConfirmedResolutionSizeX=$ResX",
        "LastUserConfirmedResolutionSizeY=$ResY",
        "FullscreenMode=2",
        "LastConfirmedFullscreenMode=2",
        "PreferredFullscreenMode=2",
        "FrameRateLimit=0.000000",
        "Version=5",
        "",
        "[/Script/RanNetBridge.RanLauncherSettings]",
        "GraphicsRHI=$RhiToken",
        "bNightMode=$(if ($NightBool) { 'True' } else { 'False' })",
        "bMuteAudio=$(if ($MuteAudio) { 'True' } else { 'False' })",
        "bGrassFoliageEnabled=$(if ($GrassFoliage) { 'True' } else { 'False' })",
        "bWetRoadPbrEnabled=$(if ($WetRoadPbr) { 'True' } else { 'False' })",
        "bMagicCircleVfxEnabled=$(if ($MagicCircleVfx) { 'True' } else { 'False' })",
        "bVolumetricSunEnabled=$(if ($VolumetricSun) { 'True' } else { 'False' })",
        "LightingMood=$LightingMood",
        "bWeatherRainEnabled=$(if ($WeatherRain) { 'True' } else { 'False' })",
        "bCharRimAndDofEnabled=$(if ($CharRimAndDof) { 'True' } else { 'False' })",
        "bCombatShakeEnabled=$(if ($CombatShake) { 'True' } else { 'False' })",
        "UiThemeMode=$UiTheme",
        "bCloudShadowsEnabled=$(if ($CloudShadows) { 'True' } else { 'False' })",
        "",
        "[/Script/RanNetBridge.RanAudioSettings]",
        "BGMVolume=$BgmStr",
        "SFXVolume=$SfxStr",
        "bMuteAudio=$(if ($MuteAudio) { 'True' } else { 'False' })"
    )
    [System.IO.File]::WriteAllLines($TargetIniPath, $Lines, (New-Object System.Text.UTF8Encoding($false)))
}

function Clear-AuditAndRuntimeLogs {
    $ExplicitLogs = @(
        "RanPhaseCAudit.txt", "RanPhaseDAudit.txt", "RanMapSweep.txt",
        "RanStyle3Audit.txt", "RanStep7Audit.txt", "RanStep9Audit.txt",
        "RanPerfBench.txt", "RanM3VfxAudit.txt", "RanStep5Audit.txt",
        "RanStep10Audit_host.txt", "RanStep10Audit_guest.txt"
    )
    foreach ($Dir in @($LocalLogsDir, $PackagedSavedLogsDir)) {
        if (-not (Test-Path -LiteralPath $Dir)) { continue }
        foreach ($Name in $ExplicitLogs) {
            $P = Join-Path $Dir $Name
            if (Test-Path -LiteralPath $P) {
                Remove-Item -LiteralPath $P -Force -ErrorAction SilentlyContinue
            }
        }
        Get-ChildItem -LiteralPath $Dir -File -ErrorAction SilentlyContinue | ForEach-Object {
            if ($_.Extension -in @(".txt", ".log")) {
                Remove-Item -LiteralPath $_.FullName -Force -ErrorAction SilentlyContinue
            }
        }
    }
}

function Read-AllAuditAndRuntimeLines {
    $Lines = New-Object System.Collections.Generic.List[string]
    $SeenPaths = New-Object 'System.Collections.Generic.HashSet[string]' ([System.StringComparer]::OrdinalIgnoreCase)
    foreach ($Dir in @($LocalLogsDir, $PackagedSavedLogsDir)) {
        if (-not (Test-Path -LiteralPath $Dir)) { continue }
        Get-ChildItem -LiteralPath $Dir -File -ErrorAction SilentlyContinue | Sort-Object Name | ForEach-Object {
            if ($_.Extension -notin @(".txt", ".log")) { return }
            if (-not $SeenPaths.Add($_.FullName)) { return }
            $Name = $_.Name
            $Raw = @(Get-Content -LiteralPath $_.FullName -Encoding UTF8 -ErrorAction SilentlyContinue | Where-Object { $null -ne $_ })
            foreach ($R in $Raw) {
                $Lines.Add("[$Name] $R")
            }
        }
    }
    return $Lines.ToArray()
}

function Parse-KvFromLine([string]$Line, [string]$Tag) {
    $Idx = $Line.IndexOf($Tag)
    if ($Idx -lt 0) { return $null }
    $Payload = $Line.Substring($Idx + $Tag.Length).Trim()
    $Map = @{ _Raw = $Line }
    $Matches = [regex]::Matches($Payload, '([A-Za-z0-9_]+)=([^\s]+)')
    foreach ($M in $Matches) {
        $Map[$M.Groups[1].Value] = $M.Groups[2].Value
    }
    return $Map
}

function Get-AuditScalar([hashtable]$Map, [string[]]$Keys, [double]$Default = [double]::NaN) {
    if (-not $Map) { return $Default }
    foreach ($K in $Keys) {
        if ($Map.ContainsKey($K)) {
            $Raw = [string]$Map[$K]
            if ($Raw -match '^([+-]?\d+(?:\.\d+)?)\/') { return [double]$Matches[1] }
            if ($Raw -match '^([+-]?\d+(?:\.\d+)?)') { return [double]$Matches[1] }
        }
    }
    return $Default
}

function Test-ValidPng([string]$PngPath) {
    if (-not (Test-Path -LiteralPath $PngPath)) {
        return @{ Valid = $false; Reason = "File not found"; Bytes = 0 }
    }
    $Info = Get-Item -LiteralPath $PngPath
    if ($Info.Length -lt 10240) {
        return @{ Valid = $false; Reason = "PNG too small ($($Info.Length) B)"; Bytes = $Info.Length }
    }
    $Header = New-Object byte[] 8
    $Fs = [System.IO.File]::OpenRead($PngPath)
    try {
        if ($Fs.Read($Header, 0, 8) -lt 8) {
            return @{ Valid = $false; Reason = "Short read"; Bytes = $Info.Length }
        }
    } finally { $Fs.Dispose() }
    $Expected = [byte[]](0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A)
    for ($i = 0; $i -lt 8; $i++) {
        if ($Header[$i] -ne $Expected[$i]) {
            return @{ Valid = $false; Reason = "Invalid PNG magic"; Bytes = $Info.Length }
        }
    }
    return @{ Valid = $true; Reason = "OK"; Bytes = $Info.Length }
}

function Get-PngPlazaLuma([string]$PngPath) {
    if (-not (Test-Path -LiteralPath $PngPath)) {
        return [pscustomobject]@{ Valid = $false; PlazaFloorLuma = 0.0; AvgMidLuma = 0.0 }
    }
    Add-Type -AssemblyName System.Drawing
    $Bmp = [System.Drawing.Bitmap]::FromFile($PngPath)
    try {
        $PlazaSum = 0.0; $PlazaCnt = 0
        for ($y = [int]($Bmp.Height * 0.30); $y -lt [int]($Bmp.Height * 0.60); $y += 12) {
            foreach ($rx in @(0.18, 0.25, 0.75, 0.82)) {
                $x = [int]($Bmp.Width * $rx)
                $c = $Bmp.GetPixel($x, $y)
                $PlazaSum += (0.2126 * $c.R + 0.7152 * $c.G + 0.0722 * $c.B)
                $PlazaCnt++
            }
        }
        $MidSum = 0.0; $MidCnt = 0
        for ($y = [int]($Bmp.Height * 0.25); $y -lt [int]($Bmp.Height * 0.70); $y += 16) {
            for ($x = [int]($Bmp.Width * 0.25); $x -lt [int]($Bmp.Width * 0.75); $x += 16) {
                $c = $Bmp.GetPixel($x, $y)
                $MidSum += (0.2126 * $c.R + 0.7152 * $c.G + 0.0722 * $c.B)
                $MidCnt++
            }
        }
        return [pscustomobject]@{
            Valid = $true
            PlazaFloorLuma = [math]::Round(($PlazaSum / [math]::Max(1, $PlazaCnt)), 2)
            AvgMidLuma = [math]::Round(($MidSum / [math]::Max(1, $MidCnt)), 2)
        }
    } finally {
        $Bmp.Dispose()
    }
}

function Test-NoCrashOrFatalErrors([string[]]$Lines) {
    $Errs = New-Object System.Collections.Generic.List[string]
    foreach ($L in $Lines) {
        if ($L -match 'Fatal error:|Assertion failed:|Ensure condition failed:|=== Critical error: ===') {
            $Errs.Add("Runtime fatal/ensure detected: $L")
        }
    }
    return $Errs.ToArray()
}

function Test-ZeroDebugClutter([string[]]$Lines, [bool]$AllowPhaseCAuditFile = $false, [bool]$AllowPhaseDAuditFile = $false) {
    $Errs = New-Object System.Collections.Generic.List[string]
    $ForbiddenPatterns = @(
        @{ Name = "GaeaID=";          Regex = 'GaeaID=' },
        @{ Name = "PC:0 Mob:0";       Regex = 'PC:\d+\s+Mob:\d+' },
        @{ Name = "Opcode (3503)";    Regex = '\(3503\)' },
        @{ Name = "Opcode (3580)";    Regex = '\(3580\)' },
        @{ Name = "Opcode (3304)";    Regex = '\(3304\)' },
        @{ Name = "Opcode (3308)";    Regex = '\(3308\)' },
        @{ Name = "Opcode (3497)";    Regex = '\(3497\)' },
        @{ Name = "Opcode (3586)";    Regex = '\(3586\)' },
        @{ Name = "Opcode (3766)";    Regex = '\(3766\)' },
        @{ Name = "Opcode 4421";      Regex = '\b4421\b' },
        @{ Name = "GUID=";            Regex = 'GUID=' },
        @{ Name = "FB=";              Regex = '\bFB=' },
        @{ Name = "AuditReport";      Regex = 'AuditReport' },
        @{ Name = "Stale Hint [U]";   Regex = 'ตีบวก\s*\[U\]' },
        @{ Name = "Stale Hint [H]";   Regex = 'บอท\s*\[H\]' },
        @{ Name = "Stale Hint [N]";   Regex = 'Mood\s*\[N\]' },
        @{ Name = "Stale Hint [L]";   Regex = 'Locker\s*\[L\]' },
        @{ Name = "Stale Hint [J]";   Regex = 'Pet\s*\[J\]' },
        @{ Name = "Stale Hint [F]";   Regex = 'Friend\s*\[F\]' }
    )

    foreach ($L in $Lines) {
        if ($L -match '^\[RanStyle3Audit\.txt\]\s+\[Style3Audit\]\s+Screenshot(Requested|Captured)\b') {
            continue
        }
        if ($L -match '\[Style3Audit\]') {
            $Errs.Add("Unexpected [Style3Audit] clutter without -RanTestStyle3Audit: $L")
            continue
        }
        if ($L -match '^\[RanStep7Audit\.txt\]\s+\[Step7ParityAudit\]') {
            continue
        }
        if ($AllowPhaseCAuditFile -and ($L -match '^\[RanPhaseCAudit\.txt\]\s+\[PhaseC\]')) {
            continue
        }
        if ((-not $AllowPhaseCAuditFile) -and ($L -match '\[PhaseC\]')) {
            $Errs.Add("Unexpected [PhaseC] telemetry without Phase C audit flag: $L")
            continue
        }
        if ($AllowPhaseDAuditFile -and ($L -match '^\[(RanPhaseDAudit\.txt|RanMapSweep\.txt)\]\s+(\[PhaseD\]|\[RanMapSweep\])')) {
            continue
        }
        if ((-not $AllowPhaseDAuditFile) -and ($L -match '\[PhaseD\]')) {
            $Errs.Add("Unexpected [PhaseD] telemetry without Phase D audit flag: $L")
            continue
        }
        foreach ($Pat in $ForbiddenPatterns) {
            if ($L -match $Pat.Regex) {
                $Errs.Add("Debug clutter '$($Pat.Name)' found in clean HUD/log: $L")
            }
        }
    }
    return $Errs.ToArray()
}

function Sample-GpuAndMem([int]$ProcessId) {
    $WsMb = $null; $PrivMb = $null; $DedVramMb = $null
    try {
        $ProcObj = Get-Process -Id $ProcessId -ErrorAction SilentlyContinue
        if ($ProcObj) {
            $WsMb = [math]::Round($ProcObj.WorkingSet64 / 1MB, 1)
            $PrivMb = [math]::Round($ProcObj.PrivateMemorySize64 / 1MB, 1)
        }
        $Ctr = Get-Counter "\GPU Process Memory(*pid_${ProcessId}*)\Dedicated Usage" -ErrorAction SilentlyContinue
        if ($Ctr -and $Ctr.CounterSamples) {
            $MaxV = ($Ctr.CounterSamples | Measure-Object CookedValue -Maximum).Maximum
            if ($MaxV -gt 0) {
                $DedVramMb = [math]::Round($MaxV / 1MB, 1)
            }
        }
    } catch {}
    return [pscustomobject]@{ WS = $WsMb; Priv = $PrivMb; DedVRAM = $DedVramMb }
}

function Invoke-V460Scenario {
    param([hashtable]$Scenario)

    $Id = $Scenario.Id
    $ExpectShot = if ($Scenario.ContainsKey("ExpectShot")) { [bool]$Scenario.ExpectShot } else { $true }
    $Accounts = if ($Scenario.ContainsKey("Accounts")) { @($Scenario.Accounts) } else { @() }
    $PollForLogFile = if ($Scenario.ContainsKey("PollLogFile")) { [string]$Scenario.PollLogFile } else { "" }
    $PollForPattern = if ($Scenario.ContainsKey("PollPattern")) { [string]$Scenario.PollPattern } else { "" }
    $SamplePerf = if ($Scenario.ContainsKey("SamplePerf")) { [bool]$Scenario.SamplePerf } else { $false }
    $TimeoutSec = if ($Scenario.ContainsKey("Timeout")) { [int]$Scenario.Timeout } else { $TimeoutSeconds }
    $IsDx12 = ($Scenario.Group -like "DX12*")

    if ($EffectiveSkipLive -and $Accounts.Count -gt 0) {
        Write-Host "[SKIP] $Id (-SkipLive enabled)" -ForegroundColor Yellow
        return [pscustomobject]@{
            Id = $Id; Group = $Scenario.Group; Title = $Scenario.Title; Skipped = $true
            Passed = $true; ExitCode = 0; TimedOut = $false; DurationSec = 0
            ScreenshotPath = ""; ScreenshotBytes = 0; LogPath = ""; SummaryLine = "SKIPPED (-SkipLive)"
            Failures = @(); AuditMap = @{}; Step9Map = @{}; PerfMap = @{}; PhaseCMap = @{}; PhaseDMap = @{}; SweepMap = @{}; MemStats = $null
        }
    }
    if ($SkipDx12 -and $IsDx12) {
        Write-Host "[SKIP] $Id (-SkipDx12 enabled)" -ForegroundColor Yellow
        return [pscustomobject]@{
            Id = $Id; Group = $Scenario.Group; Title = $Scenario.Title; Skipped = $true
            Passed = $true; ExitCode = 0; TimedOut = $false; DurationSec = 0
            ScreenshotPath = ""; ScreenshotBytes = 0; LogPath = ""; SummaryLine = "SKIPPED (-SkipDx12)"
            Failures = @(); AuditMap = @{}; Step9Map = @{}; PerfMap = @{}; PhaseCMap = @{}; PhaseDMap = @{}; SweepMap = @{}; MemStats = $null
        }
    }

    foreach ($Acc in $Accounts) {
        Wait-AccountCooldown -AccountId $Acc -MinSpacingSec 68
    }

    if ($Scenario.ContainsKey("PreRun") -and $Scenario.PreRun) {
        & $Scenario.PreRun
    }

    Stop-LingeringUezest
    Clear-AuditAndRuntimeLogs

    $ArgList = New-Object System.Collections.Generic.List[string]
    foreach ($A in $Scenario.CliArgs) { $ArgList.Add($A) }

    $ShotPath = Join-Path $ShotsDir "$Id.png"
    if (Test-Path -LiteralPath $ShotPath) { Remove-Item -LiteralPath $ShotPath -Force -ErrorAction SilentlyContinue }
    if ($ExpectShot) {
        $ArgList.Add("-RanTestShot=$ShotPath")
        $ArgList.Add("-RanTestShotDir=$ShotsDir")
    }

    $ArgString = ($ArgList | ForEach-Object { if ($_ -match '\s') { '"' + $_ + '"' } else { $_ } }) -join ' '
    Write-Host ""
    Write-Host "=== [$Id] $($Scenario.Title) ===" -ForegroundColor Cyan
    Write-Host "Args: $ArgString"

    $Sw = [System.Diagnostics.Stopwatch]::StartNew()
    $Psi = New-Object System.Diagnostics.ProcessStartInfo
    $Psi.FileName = $ExePath
    $Psi.Arguments = $ArgString
    $Psi.WorkingDirectory = Split-Path -Parent $ExePath
    $Psi.UseShellExecute = $false

    $Proc = [System.Diagnostics.Process]::Start($Psi)
    $TimedOut = $false
    $ExitCode = -1
    $MemSamples = New-Object System.Collections.Generic.List[object]

    try {
        if (-not [string]::IsNullOrWhiteSpace($PollForLogFile)) {
            $MatchedPoll = $false
            while (-not $Proc.HasExited -and $Sw.Elapsed.TotalSeconds -lt $TimeoutSec) {
                Start-Sleep -Milliseconds 700
                foreach ($Dir in @($LocalLogsDir, $PackagedSavedLogsDir)) {
                    $PollPath = Join-Path $Dir $PollForLogFile
                    if (Test-Path -LiteralPath $PollPath) {
                        $RawPoll = Get-Content -LiteralPath $PollPath -Encoding UTF8 -ErrorAction SilentlyContinue
                        if ($RawPoll -match $PollForPattern) {
                            $MatchedPoll = $true
                            break
                        }
                    }
                }
                if ($MatchedPoll) {
                    Start-Sleep -Milliseconds 400
                    break
                }
            }
            if (-not $MatchedPoll -and -not $Proc.HasExited) {
                $TimedOut = $true
            }
            if (-not $Proc.HasExited) {
                try { $Proc.Kill() } catch {}
                $Proc.WaitForExit(5000) | Out-Null
            }
            $ExitCode = if ($MatchedPoll) { 0 } else { $Proc.ExitCode }
        } else {
            while (-not $Proc.HasExited -and $Sw.Elapsed.TotalSeconds -lt $TimeoutSec) {
                Start-Sleep -Milliseconds 650
                if ($SamplePerf -and $Sw.Elapsed.TotalSeconds -ge 2.2) {
                    $null = $MemSamples.Add((Sample-GpuAndMem $Proc.Id))
                }
            }
            if (-not $Proc.HasExited) {
                $TimedOut = $true
                Write-Warning "[$Id] Timed out after ${TimeoutSec}s; killing process."
                try { $Proc.Kill() } catch {}
                $Proc.WaitForExit(5000) | Out-Null
            }
            $ExitCode = $Proc.ExitCode
        }
    } finally {
        $Proc.Dispose()
        Stop-LingeringUezest
    }
    $Sw.Stop()

    foreach ($Acc in $Accounts) {
        $Script:LastAccountLoginUtc[$Acc.ToLowerInvariant()] = [datetime]::UtcNow
    }

    $AuditLines = @(Read-AllAuditAndRuntimeLines)
    $LogOutPath = Join-Path $ScenarioLogsDir "$Id.log"
    [System.IO.File]::WriteAllLines($LogOutPath, [string[]]$AuditLines, (New-Object System.Text.UTF8Encoding($false)))

    $Style3Map = @{}
    foreach ($L in $AuditLines) {
        if ($L -match '\[Style3Audit\]\s+MapStem=') {
            $Style3Map = Parse-KvFromLine $L '[Style3Audit]'
        }
    }
    $Step9Map = @{}
    foreach ($L in $AuditLines) {
        if ($L -match '\[Step9GraphicsAudit\]\s+Preset=') {
            $Step9Map = Parse-KvFromLine $L '[Step9GraphicsAudit]'
        }
    }
    $PerfMap = @{}
    foreach ($L in $AuditLines) {
        if ($L -match '\[PerfBench\]') {
            $PerfMap = Parse-KvFromLine $L '[PerfBench]'
        }
    }
    $PhaseCMap = @{}
    foreach ($L in $AuditLines) {
        if ($L -match '\[PhaseC\]\[([A-Za-z0-9_]+)\]') {
            $Tag = "[PhaseC][" + $Matches[1] + "]"
            $PhaseCMap = Parse-KvFromLine $L $Tag
        }
    }
    $PhaseDMap = @{}
    foreach ($L in $AuditLines) {
        if ($L -match '\[PhaseD\]\[([A-Za-z0-9_]+)\]') {
            $Tag = "[PhaseD][" + $Matches[1] + "]"
            $PhaseDMap = Parse-KvFromLine $L $Tag
        }
    }
    $SweepMap = @{}
    foreach ($L in $AuditLines) {
        if ($L -match '\[RanMapSweep\]\s+COMPLETE\b') {
            $SweepMap = Parse-KvFromLine $L '[RanMapSweep] COMPLETE'
        }
    }

    $Failures = New-Object System.Collections.Generic.List[string]
    if ($TimedOut) { $Failures.Add("Timed out after ${TimeoutSec}s") }
    if ($ExitCode -ne 0) { $Failures.Add("Non-zero exit code: $ExitCode") }

    foreach ($FE in (Test-NoCrashOrFatalErrors $AuditLines)) {
        $Failures.Add($FE)
    }

    $ShotBytes = 0
    if ($ExpectShot) {
        $Png = Test-ValidPng $ShotPath
        $ShotBytes = $Png.Bytes
        if (-not $Png.Valid) {
            $Failures.Add("Invalid screenshot ($ShotPath): $($Png.Reason)")
        }
    }

    if ($Scenario.ContainsKey("Validate") -and $Scenario.Validate) {
        $CustomErrs = & $Scenario.Validate $AuditLines $Style3Map $Step9Map $PerfMap $ShotPath $PhaseCMap $PhaseDMap $SweepMap
        foreach ($E in @($CustomErrs)) {
            if (-not [string]::IsNullOrWhiteSpace($E)) { $Failures.Add($E) }
        }
    }

    $MaxWs = $null; $MaxPriv = $null; $MaxDedVram = $null
    if ($MemSamples.Count -gt 0) {
        $WsList = @($MemSamples | ForEach-Object { $_.WS } | Where-Object { $null -ne $_ })
        $PrivList = @($MemSamples | ForEach-Object { $_.Priv } | Where-Object { $null -ne $_ })
        $VrList = @($MemSamples | ForEach-Object { $_.DedVRAM } | Where-Object { $null -ne $_ })
        if ($WsList.Count -gt 0) { $MaxWs = ($WsList | Measure-Object -Maximum).Maximum }
        if ($PrivList.Count -gt 0) { $MaxPriv = ($PrivList | Measure-Object -Maximum).Maximum }
        if ($VrList.Count -gt 0) { $MaxDedVram = ($VrList | Measure-Object -Maximum).Maximum }
    }

    $Passed = ($Failures.Count -eq 0)
    $Label = if ($Passed) { "PASS" } else { "FAIL" }
    $Color = if ($Passed) { "Green" } else { "Red" }
    Write-Host "[$Label] $Id | Exit=$ExitCode | Time=$([math]::Round($Sw.Elapsed.TotalSeconds,2))s | PNG=${ShotBytes}B" -ForegroundColor $Color
    if ($SweepMap.ContainsKey("_Raw"))  { Write-Host "  $($SweepMap['_Raw'])" }
    if ($PhaseDMap.ContainsKey("_Raw")) { Write-Host "  $($PhaseDMap['_Raw'])" }
    if ($PhaseCMap.ContainsKey("_Raw")) { Write-Host "  $($PhaseCMap['_Raw'])" }
    if ($Step9Map.ContainsKey("_Raw"))  { Write-Host "  $($Step9Map['_Raw'])" }
    if ($Style3Map.ContainsKey("_Raw")) { Write-Host "  $($Style3Map['_Raw'])" }
    if ($PerfMap.ContainsKey("_Raw"))   { Write-Host "  $($PerfMap['_Raw'])" }
    if (-not $Passed) {
        foreach ($F in $Failures) { Write-Host "  FAILURE: $F" -ForegroundColor Red }
    }

    $SummaryLine = if ($PerfMap.ContainsKey("_Raw")) {
        $PerfMap["_Raw"]
    } elseif ($SweepMap.ContainsKey("_Raw")) {
        $SweepMap["_Raw"]
    } elseif ($PhaseDMap.ContainsKey("_Raw")) {
        $PhaseDMap["_Raw"]
    } elseif ($PhaseCMap.ContainsKey("_Raw")) {
        $PhaseCMap["_Raw"]
    } elseif ($Step9Map.ContainsKey("_Raw")) {
        $Step9Map["_Raw"]
    } elseif ($Style3Map.ContainsKey("_Raw")) {
        $Style3Map["_Raw"]
    } else {
        ($AuditLines | Select-Object -First 1)
    }

    return [pscustomobject]@{
        Id = $Id
        Group = $Scenario.Group
        Title = $Scenario.Title
        Skipped = $false
        Passed = $Passed
        ExitCode = $ExitCode
        TimedOut = $TimedOut
        DurationSec = [math]::Round($Sw.Elapsed.TotalSeconds, 2)
        ScreenshotPath = if ($ExpectShot) { $ShotPath } else { "" }
        ScreenshotBytes = $ShotBytes
        LogPath = $LogOutPath
        SummaryLine = $SummaryLine
        Failures = $Failures.ToArray()
        AuditMap = $Style3Map
        Step9Map = $Step9Map
        PerfMap = $PerfMap
        PhaseCMap = $PhaseCMap
        PhaseDMap = $PhaseDMap
        SweepMap = $SweepMap
        MemStats = [pscustomobject]@{ WorkingSetMB = $MaxWs; PrivateMemMB = $MaxPriv; DedicatedVRAM_MB = $MaxDedVram }
    }
}

# ---------------------------------------------------------------------------
# Gate 1: Static, Sync, Launcher Delta-Patch & Packaged Pak/IoStore Checks
# ---------------------------------------------------------------------------

if (-not (Test-Path -LiteralPath $ExePath)) {
    throw "Packaged Win64 Shipping executable not found: $ExePath"
}

Ensure-Directory $OutputDir
Ensure-Directory $ShotsDir
Ensure-Directory $ScenarioLogsDir
Ensure-Directory $TempDir

$PreflightChecks = New-Object System.Collections.Generic.List[object]

# 1.1 sync_client_data.py --check (4.6.0.83.1051, 23/23 TSVs)
Write-Host "=== [Gate 1.1] Client Data Sync Check (4.6.0.83.1051, 23/23 TSVs) ===" -ForegroundColor Cyan
$SyncOut = & $Ue5Python (Join-Path $ProjectRoot "Tools\sync_client_data.py") --check 2>&1
$SyncExit = $LASTEXITCODE
$SyncJoined = ($SyncOut -join " | ")
Write-Host ($SyncOut -join "`n")
$SyncHasVer = ($SyncJoined -match '4\.6\.0\.83\.1051') -or (($SyncJoined -match 'PatchVer=83') -and ($SyncJoined -match 'GameVer=1051'))
$SyncHas23 = ($SyncJoined -match '23/23') -or ($SyncJoined -match '23\s+TSV')
$SyncPass = ($SyncExit -eq 0) -and $SyncHasVer -and $SyncHas23
$PreflightChecks.Add([pscustomobject]@{
    Name = "ClientDataSync_Check_v460"
    Passed = $SyncPass
    Detail = "Exit=$SyncExit | VerOK=$SyncHasVer | Tsv23OK=$SyncHas23 | $SyncJoined"
})

# 1.1b Phase D TSV Integrity: ItemCpsMap.tsv (HEAD/WING/VEHICLE) & MapPropsRegistry.tsv (35 maps, >=13500 rows) + Phase C guards
Write-Host ""
Write-Host "=== [Gate 1.1b] Phase D TSV Integrity (ItemCpsMap & MapPropsRegistry + Phase C Regression Guards) ===" -ForegroundColor Cyan
$TsvErrs = New-Object System.Collections.Generic.List[string]

$ItemCpsPath = Join-Path $ProjectRoot "Content\RanData\ItemCpsMap.tsv"
$CpsDataRows = 0; $CpsBadCols = 0; $CpsCtrlChars = 0
$HeadTotal = 0; $HeadMapped = 0; $WingTotal = 0; $WingMapped = 0; $VehTotal = 0; $VehMapped = 0
if (-not (Test-Path -LiteralPath $ItemCpsPath)) {
    $TsvErrs.Add("Missing ItemCpsMap.tsv")
} else {
    $CpsLines = @([System.IO.File]::ReadAllLines($ItemCpsPath, [System.Text.Encoding]::UTF8) | Where-Object { $_ -ne "" })
    $CpsDataRows = [math]::Max(0, $CpsLines.Count - 1)
    for ($i = 1; $i -lt $CpsLines.Count; $i++) {
        $Line = $CpsLines[$i]
        if ($Line -match '[\x00-\x08\x0A-\x1F]') { $CpsCtrlChars++ }
        $Cols = $Line -split "`t", -1
        if ($Cols.Length -lt 4) { $CpsBadCols++; continue }
        $Asset = $Cols[2].Trim()
        $Cat = $Cols[3].Trim().ToUpperInvariant()
        if ($Cat -eq "HEAD") {
            $HeadTotal++
            if (-not [string]::IsNullOrWhiteSpace($Asset)) { $HeadMapped++ }
        } elseif ($Cat -eq "WING") {
            $WingTotal++
            if (-not [string]::IsNullOrWhiteSpace($Asset)) { $WingMapped++ }
        } elseif ($Cat -eq "VEHICLE") {
            $VehTotal++
            if (-not [string]::IsNullOrWhiteSpace($Asset)) { $VehMapped++ }
        }
    }
    if ($CpsDataRows -lt 10900) { $TsvErrs.Add("ItemCpsMap.tsv rows=$CpsDataRows (< 10900)") }
    if ($HeadMapped -lt 500) { $TsvErrs.Add("ItemCpsMap.tsv HEAD mapped=$HeadMapped/$HeadTotal (< 500)") }
    if ($WingTotal -ne 111 -or $WingMapped -ne 111) { $TsvErrs.Add("ItemCpsMap.tsv WING mapped=$WingMapped/$WingTotal (expected 111/111)") }
    if ($VehTotal -ne 167 -or $VehMapped -ne 167) { $TsvErrs.Add("ItemCpsMap.tsv VEHICLE mapped=$VehMapped/$VehTotal (expected 167/167)") }
    if ($CpsBadCols -gt 0) { $TsvErrs.Add("ItemCpsMap.tsv has $CpsBadCols malformed rows (< 4 tab cols)") }
    if ($CpsCtrlChars -gt 0) { $TsvErrs.Add("ItemCpsMap.tsv has $CpsCtrlChars rows with control chars < 0x20") }
}

$MapPropsPath = Join-Path $ProjectRoot "Content\RanData\MapPropsRegistry.tsv"
$PropsRows = 0; $PropsMaps = 0; $PropsBadCols = 0; $PropsCtrlChars = 0
if (-not (Test-Path -LiteralPath $MapPropsPath)) {
    $TsvErrs.Add("Missing MapPropsRegistry.tsv")
} else {
    $PropLines = @([System.IO.File]::ReadAllLines($MapPropsPath, [System.Text.Encoding]::UTF8) | Where-Object { $_ -ne "" })
    $PropsRows = [math]::Max(0, $PropLines.Count - 1)
    $MapSet = New-Object 'System.Collections.Generic.HashSet[string]' ([System.StringComparer]::OrdinalIgnoreCase)
    for ($i = 1; $i -lt $PropLines.Count; $i++) {
        $Line = $PropLines[$i]
        if ($Line -match '[\x00-\x08\x0A-\x1F]') { $PropsCtrlChars++ }
        $Cols = $Line -split "`t", -1
        if ($Cols.Length -ne 12) { $PropsBadCols++; continue }
        $null = $MapSet.Add($Cols[0].Trim())
    }
    $PropsMaps = $MapSet.Count
    if ($PropsRows -lt 13500) { $TsvErrs.Add("MapPropsRegistry.tsv rows=$PropsRows (< 13500)") }
    if ($PropsMaps -lt 35) { $TsvErrs.Add("MapPropsRegistry.tsv unique maps=$PropsMaps (< 35)") }
    if ($PropsBadCols -gt 0) { $TsvErrs.Add("MapPropsRegistry.tsv has $PropsBadCols malformed rows (expected 12 tab cols)") }
    if ($PropsCtrlChars -gt 0) { $TsvErrs.Add("MapPropsRegistry.tsv has $PropsCtrlChars rows with control chars < 0x20") }
}

# Regression check on Phase C MapEffectsRegistry & EffectEgpRegistry
$MapEffTsvPath = Join-Path $ProjectRoot "Content\RanData\MapEffectsRegistry.tsv"
$EgpTsvPath = Join-Path $ProjectRoot "Content\RanData\EffectEgpRegistry.tsv"
$MapEffDataRows = 0; $HasCdmIndoor = $false; $HasPvpMap = $false
if (-not (Test-Path -LiteralPath $MapEffTsvPath)) {
    $TsvErrs.Add("Missing MapEffectsRegistry.tsv")
} else {
    $MapLines = @([System.IO.File]::ReadAllLines($MapEffTsvPath, [System.Text.Encoding]::UTF8) | Where-Object { -not [string]::IsNullOrWhiteSpace($_) })
    $MapEffDataRows = [math]::Max(0, $MapLines.Count - 1)
    if ($MapEffDataRows -lt 680) { $TsvErrs.Add("MapEffectsRegistry.tsv rows=$MapEffDataRows (< 680)") }
    foreach ($ML in $MapLines) {
        if ($ML -match '^cdm_indoor\t') { $HasCdmIndoor = $true }
        if ($ML -match '^pvpMap\t') { $HasPvpMap = $true }
    }
    if (-not $HasCdmIndoor -or -not $HasPvpMap) { $TsvErrs.Add("MapEffectsRegistry.tsv missing cdm_indoor/pvpMap") }
}
$EgpBadCols = 0; $EgpCtrlChars = 0
if (-not (Test-Path -LiteralPath $EgpTsvPath)) {
    $TsvErrs.Add("Missing EffectEgpRegistry.tsv")
} else {
    $EgpLines = @([System.IO.File]::ReadAllLines($EgpTsvPath, [System.Text.Encoding]::UTF8) | Where-Object { $_ -ne "" })
    foreach ($EL in $EgpLines) {
        if ($EL -match '[\x00-\x08\x0A-\x1F]') { $EgpCtrlChars++ }
        if (($EL -split "`t", -1).Length -ne 19) { $EgpBadCols++ }
    }
    if ($EgpBadCols -gt 0 -or $EgpCtrlChars -gt 0) { $TsvErrs.Add("EffectEgpRegistry.tsv BadCols=$EgpBadCols CtrlChars=$EgpCtrlChars") }
}

$TsvPass = ($TsvErrs.Count -eq 0)
$TsvDetail = "ItemCpsRows=$CpsDataRows HEAD=$HeadMapped/$HeadTotal WING=$WingMapped/$WingTotal VEHICLE=$VehMapped/$VehTotal BadCols=$CpsBadCols Ctrl=$CpsCtrlChars | MapPropsRows=$PropsRows Maps=$PropsMaps BadCols=$PropsBadCols Ctrl=$PropsCtrlChars | MapEffRows=$MapEffDataRows EgpBad=$EgpBadCols"
if (-not $TsvPass) { $TsvDetail += " | Errors: $($TsvErrs -join '; ')" }
Write-Host "TsvGuards: Pass=$TsvPass | $TsvDetail"
$PreflightChecks.Add([pscustomobject]@{
    Name = "PhaseD_TsvIntegrity_CpsAndProps"
    Passed = $TsvPass
    Detail = $TsvDetail
})

# 1.2 UEZEST-Launcher.ps1 -NoGui -CheckOnly + RHI default DX11 + DX12 toggle persistence + v4.6.0 UserAgent
Write-Host ""
Write-Host "=== [Gate 1.2] UEZEST-Launcher.ps1 (-NoGui -CheckOnly & DX11/DX12 Temp INI Toggle) ===" -ForegroundColor Cyan
$LauncherPath = Join-Path $ProjectRoot "UEZEST-Launcher.ps1"
$TempLauncherIni = Join-Path $TempDir "LauncherRhiTest_GameUserSettings.ini"
if (Test-Path -LiteralPath $TempLauncherIni) { Remove-Item -LiteralPath $TempLauncherIni -Force -ErrorAction SilentlyContinue }

$LocalManifestPath = Join-Path $ProjectRoot "Release\patch_manifest.json"
$UseLocalManifest = $false
if (Test-Path -LiteralPath $LocalManifestPath) {
    try {
        $ManObj = (Get-Content -LiteralPath $LocalManifestPath -Raw -Encoding UTF8) | ConvertFrom-Json
        if ($ManObj -and [string]$ManObj.version -eq "4.6.0") {
            $UseLocalManifest = $true
        }
    } catch {}
}

$CheckArgsDefault = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $LauncherPath, "-NoGui", "-CheckOnly", "-ConfigPath", $TempLauncherIni)
if ($UseLocalManifest) {
    $CheckArgsDefault += @("-PatchManifestUrl", $LocalManifestPath)
}
$LauncherCheckOut = & powershell @CheckArgsDefault 2>&1
$LauncherCheckExit = $LASTEXITCODE
$LauncherCheckText = ($LauncherCheckOut -join " | ")
Write-Host ($LauncherCheckOut -join "`n")

$DefaultRhiOk = ($LauncherCheckText -match 'GraphicsRHI=DX11')
$LauncherVerOk = ($LauncherCheckText -match 'UEZEST Launcher v4\.6\.0')
$LauncherRaw = Get-Content -LiteralPath $LauncherPath -Raw -Encoding UTF8
$UserAgentOk = ($LauncherRaw -match 'UEZEST-Launcher/4\.6\.0')
$CheckExitOk = if ($UseLocalManifest) { $LauncherCheckExit -eq 0 } else { ($LauncherCheckExit -eq 0 -or $LauncherCheckExit -eq 2) }

$ToggleOut = & powershell -NoProfile -ExecutionPolicy Bypass -File $LauncherPath -NoGui -SkipLaunch -GraphicsRHI DX12 -ConfigPath $TempLauncherIni 2>&1
$ToggleExit = $LASTEXITCODE
$ToggleText = ($ToggleOut -join " | ")
$IniAfterDx12 = if (Test-Path -LiteralPath $TempLauncherIni) { Get-Content -LiteralPath $TempLauncherIni -Raw -Encoding UTF8 } else { "" }
$Dx12PersistedInIni = ($IniAfterDx12 -match 'GraphicsRHI=DX12')

$CheckArgsReload = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $LauncherPath, "-NoGui", "-CheckOnly", "-ConfigPath", $TempLauncherIni)
if ($UseLocalManifest) {
    $CheckArgsReload += @("-PatchManifestUrl", $LocalManifestPath)
}
$ReloadOut = & powershell @CheckArgsReload 2>&1
$ReloadText = ($ReloadOut -join " | ")
$Dx12ReloadedOk = ($ReloadText -match 'GraphicsRHI=DX12')

$null = & powershell -NoProfile -ExecutionPolicy Bypass -File $LauncherPath -NoGui -SkipLaunch -GraphicsRHI DX11 -ConfigPath $TempLauncherIni 2>&1

$LauncherPass = $CheckExitOk -and $DefaultRhiOk -and $LauncherVerOk -and $UserAgentOk -and ($ToggleExit -eq 0) -and $Dx12PersistedInIni -and $Dx12ReloadedOk
Write-Host "LauncherGate: Pass=$LauncherPass | CheckExit=$LauncherCheckExit (LocalManifest=$UseLocalManifest) | DefaultDX11=$DefaultRhiOk | Ver460=$LauncherVerOk | UA460=$UserAgentOk | DX12Saved=$Dx12PersistedInIni | DX12Reloaded=$Dx12ReloadedOk"
$PreflightChecks.Add([pscustomobject]@{
    Name = "Launcher_v460_CheckOnly_RHI_Persistence"
    Passed = $LauncherPass
    Detail = "CheckExit=$LauncherCheckExit LocalManifest=$UseLocalManifest DefaultDX11=$DefaultRhiOk Ver460=$LauncherVerOk UA460=$UserAgentOk DX12Saved=$Dx12PersistedInIni DX12Reloaded=$Dx12ReloadedOk | Toggle=$ToggleText"
})

# 1.2b Offline Local HTTP Delta-Patch Verification (Missing=1 + Mismatch=1 -> ApplyPatch -> 0 pending + SHA-256 verified)
Write-Host ""
Write-Host "=== [Gate 1.2b] Offline Local HTTP Delta-Patch Test (Missing=1, Mismatch=1 -> 0 Pending) ===" -ForegroundColor Cyan
$DeltaServerDir = Join-Path $TempDir "DeltaHttpServer"
$DeltaClientDir = Join-Path $TempDir "DeltaHttpClient"
$DeltaIniPath = Join-Path $TempDir "DeltaHttp_GameUserSettings.ini"
foreach ($D in @($DeltaServerDir, $DeltaClientDir)) {
    if (Test-Path -LiteralPath $D) { Remove-Item -LiteralPath $D -Recurse -Force -ErrorAction SilentlyContinue }
    Ensure-Directory $D
}
if (Test-Path -LiteralPath $DeltaIniPath) { Remove-Item -LiteralPath $DeltaIniPath -Force -ErrorAction SilentlyContinue }

$DeltaErrs = New-Object System.Collections.Generic.List[string]
$DeltaDetail = ""
$PackagedRoot = Join-Path $ProjectRoot "Packaged_Shipping"
$CandidateRelFiles = @(
    "version.json",
    "Windows\UEZEST\Content\RanData\RankRegistry.tsv",
    "Windows\UEZEST\Content\RanData\MapPropsRegistry.tsv",
    "Windows\UEZEST\Content\RanData\ItemCpsMap.tsv"
)

$CopiedRelFiles = New-Object System.Collections.Generic.List[string]
foreach ($Rel in $CandidateRelFiles) {
    $Src = Join-Path $PackagedRoot $Rel
    if (-not (Test-Path -LiteralPath $Src)) {
        $FallbackRel = $Rel -replace '^Windows\\UEZEST\\', ''
        $SrcFallback = Join-Path $ProjectRoot $FallbackRel
        if (Test-Path -LiteralPath $SrcFallback) { $Src = $SrcFallback }
    }
    if (Test-Path -LiteralPath $Src) {
        foreach ($RootD in @($DeltaServerDir, $DeltaClientDir)) {
            $Dst = Join-Path $RootD $Rel
            Ensure-Directory (Split-Path -Parent $Dst)
            Copy-Item -LiteralPath $Src -Destination $Dst -Force
        }
        $CopiedRelFiles.Add($Rel)
    } else {
        $DeltaErrs.Add("Delta test source file missing: $Rel")
    }
}

if ($CopiedRelFiles.Count -ge 3) {
    $FreePort = Get-FreeTcpPort
    $BaseHttpUrl = "http://127.0.0.1:$FreePort/"
    $FileEntries = New-Object System.Collections.Generic.List[object]
    foreach ($Rel in $CopiedRelFiles) {
        $SrvFile = Join-Path $DeltaServerDir $Rel
        $Fi = Get-Item -LiteralPath $SrvFile
        $UriRel = $Rel -replace '\\', '/'
        $FileEntries.Add([ordered]@{
            path = $UriRel
            url = $UriRel
            sizeBytes = [int64]$Fi.Length
            sha256 = (Get-FileSha256Lower -FilePath $SrvFile)
        })
    }

    $PatchManifestObj = [ordered]@{
        version = "4.6.0"
        patchVer = 83
        gameVer = 1051
        patchBaseUrl = $BaseHttpUrl
        totalFiles = $FileEntries.Count
        files = $FileEntries.ToArray()
    }
    $RelManifestObj = [ordered]@{
        version = "4.6.0"
        patchManifestUrl = "${BaseHttpUrl}patch_manifest.json"
        patchBaseUrl = $BaseHttpUrl
        changelog = "Local delta-patch verification"
    }

    $Utf8NoBom = New-Object System.Text.UTF8Encoding($false)
    [System.IO.File]::WriteAllText((Join-Path $DeltaServerDir "patch_manifest.json"), ($PatchManifestObj | ConvertTo-Json -Depth 6), $Utf8NoBom)
    [System.IO.File]::WriteAllText((Join-Path $DeltaServerDir "release_manifest.json"), ($RelManifestObj | ConvertTo-Json -Depth 4), $Utf8NoBom)

    # Inject exactly 1 Missing file and 1 Mismatch (corrupted) file into DeltaClientDir
    $MissingRel = $CopiedRelFiles[1]
    $CorruptRel = $CopiedRelFiles[2]
    $ClientMissingPath = Join-Path $DeltaClientDir $MissingRel
    $ClientCorruptPath = Join-Path $DeltaClientDir $CorruptRel
    Remove-Item -LiteralPath $ClientMissingPath -Force
    [System.IO.File]::WriteAllText($ClientCorruptPath, "CORRUPTED_DELTA_PATCH_TEST_PAYLOAD", $Utf8NoBom)

    $HttpPsi = New-Object System.Diagnostics.ProcessStartInfo
    $HttpPsi.FileName = $Ue5Python
    $HttpPsi.Arguments = "-m http.server $FreePort --bind 127.0.0.1 --directory `"$DeltaServerDir`""
    $HttpPsi.UseShellExecute = $false
    $HttpPsi.CreateNoWindow = $true
    $HttpProc = [System.Diagnostics.Process]::Start($HttpPsi)

    try {
        $ServerUp = $false
        $Deadline = [datetime]::UtcNow.AddSeconds(10)
        while ([datetime]::UtcNow -lt $Deadline) {
            try {
                $Tcp = New-Object System.Net.Sockets.TcpClient
                $Tcp.Connect("127.0.0.1", $FreePort)
                $Tcp.Close()
                $ServerUp = $true
                break
            } catch {
                Start-Sleep -Milliseconds 150
            }
        }
        if (-not $ServerUp) {
            $DeltaErrs.Add("Local Python http.server did not start on port $FreePort")
        } else {
            $PreOut = & powershell -NoProfile -ExecutionPolicy Bypass -File $LauncherPath -NoGui -CheckOnly `
                -GameRoot $DeltaClientDir `
                -PatchManifestUrl "${BaseHttpUrl}patch_manifest.json" `
                -PatchBaseUrl $BaseHttpUrl `
                -ReleaseManifestUrl "${BaseHttpUrl}release_manifest.json" `
                -ConfigPath $DeltaIniPath 2>&1
            $PreExit = $LASTEXITCODE
            $PreText = ($PreOut -join " | ")
            $PreMatchOk = ($PreText -match 'PatchCheck:\s+State=DeltaNeeded\s+MissingCount=1\s+MismatchCount=1')
            if (-not $PreMatchOk) {
                $DeltaErrs.Add("Pre-patch check did not report MissingCount=1 MismatchCount=1 (Exit=$PreExit): $PreText")
            }

            $ApplyOut = & powershell -NoProfile -ExecutionPolicy Bypass -File $LauncherPath -NoGui -ApplyPatch -SkipLaunch `
                -GameRoot $DeltaClientDir `
                -PatchManifestUrl "${BaseHttpUrl}patch_manifest.json" `
                -PatchBaseUrl $BaseHttpUrl `
                -ReleaseManifestUrl "${BaseHttpUrl}release_manifest.json" `
                -ConfigPath $DeltaIniPath 2>&1
            $ApplyExit = $LASTEXITCODE
            $ApplyText = ($ApplyOut -join " | ")
            $ApplyVerifyOk = ($ApplyExit -eq 0) -and ($ApplyText -match 'PatchVerify:\s+State=UpToDate\s+MissingCount=0\s+MismatchCount=0\s+PendingBytes=0')
            if (-not $ApplyVerifyOk) {
                $DeltaErrs.Add("ApplyPatch failed or did not converge to 0 pending (Exit=$ApplyExit): $ApplyText")
            }

            $ShaMissingOk = (Test-Path -LiteralPath $ClientMissingPath) -and ((Get-FileSha256Lower $ClientMissingPath) -eq (Get-FileSha256Lower (Join-Path $DeltaServerDir $MissingRel)))
            $ShaCorruptOk = (Test-Path -LiteralPath $ClientCorruptPath) -and ((Get-FileSha256Lower $ClientCorruptPath) -eq (Get-FileSha256Lower (Join-Path $DeltaServerDir $CorruptRel)))
            if (-not $ShaMissingOk -or -not $ShaCorruptOk) {
                $DeltaErrs.Add("Repaired file SHA-256 mismatch (MissingRestored=$ShaMissingOk CorruptRestored=$ShaCorruptOk)")
            }
            $DeltaDetail = "Port=$FreePort PreCheckExit=$PreExit PreMatch=$PreMatchOk ApplyExit=$ApplyExit Verified0Pending=$ApplyVerifyOk ShaOK=$($ShaMissingOk -and $ShaCorruptOk)"
        }
    } finally {
        if ($HttpProc -and -not $HttpProc.HasExited) {
            try { $HttpProc.Kill() } catch {}
            $HttpProc.WaitForExit(3000) | Out-Null
        }
        if ($HttpProc) { $HttpProc.Dispose() }
    }
}

$DeltaPass = ($DeltaErrs.Count -eq 0)
if (-not $DeltaPass) { $DeltaDetail += " | Errors: $($DeltaErrs -join '; ')" }
Write-Host "DeltaPatchGate: Pass=$DeltaPass | $DeltaDetail"
$PreflightChecks.Add([pscustomobject]@{
    Name = "Launcher_v460_OfflineHttpDeltaPatch"
    Passed = $DeltaPass
    Detail = $DeltaDetail
})

# 1.3 Packaged Content, PSO Cache & Cooked IoStore Asset Verification
Write-Host ""
Write-Host "=== [Gate 1.3] Packaged Pak / IoStore / Staged RanData Verification ===" -ForegroundColor Cyan
$PakPath = Join-Path $ProjectRoot "Packaged_Shipping\Windows\UEZEST\Content\Paks\UEZEST-Windows.pak"
$UtocPath = Join-Path $ProjectRoot "Packaged_Shipping\Windows\UEZEST\Content\Paks\UEZEST-Windows.utoc"
$StagedRanDataDir = Join-Path $ProjectRoot "Packaged_Shipping\Windows\UEZEST\Content\RanData"

$PsoOk = $false
$PsoBytes = 0
$RanDataOk = $false
$TsvCount = 0
$UtocChecks = @{}
$MissingPakParts = New-Object System.Collections.Generic.List[string]

if ((Test-Path -LiteralPath $UnrealPakExe) -and (Test-Path -LiteralPath $PakPath)) {
    $PakList = & $UnrealPakExe $PakPath -List 2>&1
    $PsoLines = @($PakList | Select-String -Pattern 'UEZEST_PCD3D_SM5\.stable\.upipelinecache' | ForEach-Object { $_.ToString().Trim() })
    if ($PsoLines.Count -gt 0 -and ($PsoLines[0] -match 'size:\s*(\d+)\s*bytes')) {
        $PsoBytes = [int64]$Matches[1]
        $PsoOk = ($PsoBytes -ge 72396)
    }
    if (-not $PsoOk) { $MissingPakParts.Add("UEZEST_PCD3D_SM5.stable.upipelinecache(>=72396B,got=$PsoBytes)") }

    $StagedTsvs = @()
    if (Test-Path -LiteralPath $StagedRanDataDir) {
        $StagedTsvs = @(Get-ChildItem -LiteralPath $StagedRanDataDir -Filter "*.tsv" -File -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Name)
    }
    $PakTsvs = @($PakList | Select-String -Pattern 'RanData/.*\.tsv' | ForEach-Object { $_.ToString() })
    $TsvCount = [math]::Max($StagedTsvs.Count, $PakTsvs.Count)
    $HasReqTsvs = ($StagedTsvs -contains "ItemCpsMap.tsv") -and ($StagedTsvs -contains "MapPropsRegistry.tsv") -and ($StagedTsvs -contains "MapEffectsRegistry.tsv") -and ($StagedTsvs -contains "EffectEgpRegistry.tsv") -and ($StagedTsvs -contains "RankRegistry.tsv")
    $RanDataOk = ($TsvCount -ge 23) -and $HasReqTsvs
    if (-not $RanDataOk) { $MissingPakParts.Add("RanData/*.tsv(count=$TsvCount,min=23,req=$HasReqTsvs)") }
} else {
    $MissingPakParts.Add("UnrealPak_or_PakMissing")
}

$UtocOk = $false
if ((Test-Path -LiteralPath $UnrealPakExe) -and (Test-Path -LiteralPath $UtocPath)) {
    $UtocList = @(& $UnrealPakExe $UtocPath -List 2>&1 | ForEach-Object { $_.ToString() })
    $RequiredAssetBuckets = [ordered]@{
        "MapProps"      = 'Content/RanMaps/Props/'
        "PropMaterials" = 'Content/RanMaps/Props/MI_Prop_'
        "PropTextures"  = 'Content/RanMaps/Props/Textures/T_Prop_'
        "Gear"          = 'Content/RanChars/Gear/'
        "WeaponSkins"   = 'Content/RanChars/Weapons/Skins/'
        "Accessories"   = 'Content/RanChars/Accessories/'
        "Armor"         = 'Content/RanChars/Armor/'
        "ArmorFemale"   = 'Content/RanChars/ArmorFemale/'
        "ArmorFemaleCps"= 'Content/RanChars/ArmorFemale/SKM_FArmor_Cps_'
        "LevelEditTex"  = 'Content/RanEffects/LevelEditTex/'
        "M_RanLevelEff" = 'Content/RanEffects/M_RanLevelEff_'
        "Ranks"         = 'Content/RanUI/Ranks/'
        "AudioSFX"      = 'Content/Audio/SFX/'
        "PlayerV2"      = 'Content/RanChars/PlayerV2/'
        "CrowsRigged"   = 'Content/RanChars/CrowsRigged/'
        "NpcRigged"     = 'Content/RanChars/NpcRigged/'
    }
    $MinThresholds = @{
        "MapProps"       = 50
        "PropMaterials"  = 150
        "PropTextures"   = 150
        "Gear"           = 100
        "WeaponSkins"    = 50
        "Accessories"    = 10
        "Armor"          = 50
        "ArmorFemale"    = 50
        "ArmorFemaleCps" = 10
        "LevelEditTex"   = 50
        "M_RanLevelEff"  = 2
        "Ranks"          = 10
        "AudioSFX"       = 125
    }
    $UtocOk = $true
    foreach ($Key in $RequiredAssetBuckets.Keys) {
        $Pat = $RequiredAssetBuckets[$Key]
        $Count = @($UtocList | Select-String -Pattern $Pat).Count
        $UtocChecks[$Key] = $Count
        $MinCount = if ($MinThresholds.ContainsKey($Key)) { $MinThresholds[$Key] } else { 1 }
        if ($Count -lt $MinCount) {
            $UtocOk = $false
            $MissingPakParts.Add("${Key}(got=$Count,min=$MinCount)")
        }
    }
} else {
    $MissingPakParts.Add("UEZEST-Windows.utoc_Missing")
}

$PakGatePass = $PsoOk -and $RanDataOk -and $UtocOk
$UtocSummary = ($UtocChecks.GetEnumerator() | ForEach-Object { "$($_.Key)=$($_.Value)" }) -join " "
$PakDetail = "PSO=${PsoBytes}B RanDataTSVs=$TsvCount $UtocSummary Missing=[$($MissingPakParts -join ', ')]"
Write-Host "PakGate: Pass=$PakGatePass | $PakDetail"
$PreflightChecks.Add([pscustomobject]@{
    Name = "Pak_IoStore_RanData_PhaseD_Assets"
    Passed = $PakGatePass
    Detail = $PakDetail
})

# Backup GameUserSettings.ini
$IniExistedBefore = Test-Path -LiteralPath $IniPath
$IniBackupBytes = if (-not $SkipIniBackup -and $IniExistedBefore) { [System.IO.File]::ReadAllBytes($IniPath) } else { $null }

# ---------------------------------------------------------------------------
# Scenario Matrix (v4.6.0 Phase D)
# ---------------------------------------------------------------------------

$ValidateMapSweep74 = {
    param($Lines, $A, $S9, $P, $PngPath, $PC, $PD, $SW)
    $E = @(Test-ZeroDebugClutter $Lines $false $true)
    if (-not $SW -or -not $SW.ContainsKey("_Raw")) {
        $E += "Missing [RanMapSweep] COMPLETE summary line"
        return $E
    }
    $MapsTested = Get-AuditScalar $SW @("MapsTested", "Total") 0
    $LoadedOk = Get-AuditScalar $SW @("LoadedOK") 0
    $FallbackCount = Get-AuditScalar $SW @("FallbackCount") -1
    $PoleViol = Get-AuditScalar $SW @("IndoorPoleViolations") -1
    $GrassViol = Get-AuditScalar $SW @("IndoorGrassViolations") -1
    $MissEff = Get-AuditScalar $SW @("MissingLevelEff") -1
    $MissProps = Get-AuditScalar $SW @("MissingProps") -1

    if ($MapsTested -lt 74) { $E += "Expected MapsTested=74, got $MapsTested ($($SW['_Raw']))" }
    if ($LoadedOk -lt 74) { $E += "Expected LoadedOK=74, got $LoadedOk ($($SW['_Raw']))" }
    if ($FallbackCount -ne 0) { $E += "Expected FallbackCount=0, got $FallbackCount ($($SW['_Raw']))" }
    if ($PoleViol -ne 0) { $E += "Expected IndoorPoleViolations=0, got $PoleViol ($($SW['_Raw']))" }
    if ($GrassViol -ne 0) { $E += "Expected IndoorGrassViolations=0, got $GrassViol ($($SW['_Raw']))" }
    if ($MissEff -ne 0) { $E += "Expected MissingLevelEff=0, got $MissEff ($($SW['_Raw']))" }
    if ($MissProps -ne 0) { $E += "Expected MissingProps=0, got $MissProps ($($SW['_Raw']))" }
    if ($SW["StreetLampAsset"] -ne "OK") { $E += "Expected StreetLampAsset=OK, got '$($SW['StreetLampAsset'])'" }
    return $E
}

$ValidateMapProps = {
    param($Lines, $A, $S9, $P, $PngPath, $PC, $PD, $SW)
    $E = @(Test-ZeroDebugClutter $Lines $false $true)
    $PropLine = $Lines | Where-Object { $_ -match '\[PhaseD\]\[MapProps\]' } | Select-Object -Last 1
    if (-not $PropLine) {
        $E += "Missing [PhaseD][MapProps] audit line"
    } else {
        $Map = Parse-KvFromLine $PropLine '[PhaseD][MapProps]'
        if ((Get-AuditScalar $Map @("Instances") 0) -le 0) { $E += "Expected Instances > 0 in $PropLine" }
        if ((Get-AuditScalar $Map @("MissingAssets") -1) -ne 0) { $E += "Expected MissingAssets=0 in $PropLine" }
    }
    return $E
}

$Scenarios = @(
    # --- Group A: 74/74 Map Sweep (DX11 + DX12) ---
    @{
        Id = "DX11_MapSweep_74"; Group = "PhaseD_MapSweep"; Title = "DX11 74/74 Full Map Sweep (-RanTestMapSweep -RanTestMapSweepAll)"
        ExpectShot = $false; Timeout = 120
        PollLogFile = "RanMapSweep.txt"; PollPattern = '\[RanMapSweep\] COMPLETE'
        PreRun = { Set-IniV460Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 }
        CliArgs = @("-dx11", "-RanTestStyle3", "-RanTestMapSweep", "-RanTestMapSweepAll", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = $ValidateMapSweep74
    },
    @{
        Id = "DX12_MapSweep_74"; Group = "DX12_DualRHI"; Title = "DX12 74/74 Full Map Sweep (-RanTestMapSweep -RanTestMapSweepAll)"
        ExpectShot = $false; Timeout = 120
        PollLogFile = "RanMapSweep.txt"; PollPattern = '\[RanMapSweep\] COMPLETE'
        PreRun = { Set-IniV460Profile -TargetIniPath $IniPath -GraphicsRHI "DX12" -QualityPreset 2 }
        CliArgs = @("-dx12", "-RanTestStyle3", "-RanTestMapSweep", "-RanTestMapSweepAll", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = $ValidateMapSweep74
    },

    # --- Group B: Phase D CPS Coverage, Map Props & Clean HUD ---
    @{
        Id = "DX11_PhaseD_CpsCoverage"; Group = "PhaseD_Core"; Title = "DX11 Phase D ItemCpsMap & Gear/Weapon/Wing/Vehicle/Armor CloseUp Coverage"
        PreRun = { Set-IniV460Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 }
        CliArgs = @("-dx11", "-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestCpsCoverage", "-RanTestArmor", "-RanTestCloseUp", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $S9, $P, $PngPath, $PC, $PD, $SW)
            $E = @(Test-ZeroDebugClutter $Lines $false $true)
            $CovLine = $Lines | Where-Object { $_ -match '\[PhaseD\]\[CpsCoverage\]' } | Select-Object -Last 1
            if (-not $CovLine) {
                $E += "Missing [PhaseD][CpsCoverage] audit line"
            } else {
                $Map = Parse-KvFromLine $CovLine '[PhaseD][CpsCoverage]'
                if ((Get-AuditScalar $Map @("TotalRows") 0) -lt 10900) { $E += "Expected TotalRows >= 10900 in $CovLine" }
                if ((Get-AuditScalar $Map @("HeadMapped") 0) -lt 495) { $E += "Expected HeadMapped >= 495 in $CovLine" }
                if ((Get-AuditScalar $Map @("WingMapped") 0) -lt 111) { $E += "Expected WingMapped >= 111 in $CovLine" }
                if ((Get-AuditScalar $Map @("VehicleMapped") 0) -lt 167) { $E += "Expected VehicleMapped >= 167 in $CovLine" }
                if ((Get-AuditScalar $Map @("Failed") -1) -ne 0) { $E += "Expected Failed=0 in $CovLine" }
            }
            return $E
        }
    },
    @{
        Id = "DX11_PhaseD_FemaleCostume"; Group = "PhaseD_Core"; Title = "DX11 Phase D Female Costume & Bip01_Pelvis Upright Check (-RanTestFemale -RanTestArmor -RanTestCloseUp)"
        PreRun = { Set-IniV460Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 }
        CliArgs = @("-dx11", "-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestCpsCoverage", "-RanTestFemale", "-RanTestArmor", "-RanTestCloseUp", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $S9, $P, $PngPath, $PC, $PD, $SW)
            $E = @(Test-ZeroDebugClutter $Lines $false $true)
            $CovLine = $Lines | Where-Object { $_ -match '\[PhaseD\]\[CpsCoverage\]' } | Select-Object -Last 1
            if (-not $CovLine) {
                $E += "Missing [PhaseD][CpsCoverage] audit line in FemaleCostume check"
            } else {
                $Map = Parse-KvFromLine $CovLine '[PhaseD][CpsCoverage]'
                if ((Get-AuditScalar $Map @("Failed") -1) -ne 0) { $E += "Expected Failed=0 in $CovLine" }
            }
            $FemLine = $Lines | Where-Object { $_ -match '\[PhaseD\]\[FemaleCostume\]' } | Select-Object -Last 1
            if ($FemLine -and ($FemLine -match 'TwistFail=1|Failed=([1-9]\d*)')) {
                $E += "Female costume check failed: $FemLine"
            }
            return $E
        }
    },
    @{
        Id = "DX11_MapProps_School01"; Group = "PhaseD_MapProps"; Title = "DX11 Map Props L_RanSchool01 (-RanTestMapProps)"
        CliArgs = @("-dx11", "-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestMapProps", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = $ValidateMapProps
    },
    @{
        Id = "DX11_MapProps_School02"; Group = "PhaseD_MapProps"; Title = "DX11 Map Props w_school_02 (-RanTestMapProps)"
        CliArgs = @("-dx11", "-RanTestStyle3", "-RanTestMapStem=w_school_02", "-RanTestMapProps", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = $ValidateMapProps
    },
    @{
        Id = "DX11_MapProps_City01"; Group = "PhaseD_MapProps"; Title = "DX11 Map Props w_city_01 (-RanTestMapProps)"
        CliArgs = @("-dx11", "-RanTestStyle3", "-RanTestMapStem=w_city_01", "-RanTestMapProps", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = $ValidateMapProps
    },
    @{
        Id = "DX12_MapProps_School01"; Group = "DX12_DualRHI"; Title = "DX12 Map Props L_RanSchool01 (-RanTestMapProps)"
        PreRun = { Set-IniV460Profile -TargetIniPath $IniPath -GraphicsRHI "DX12" -QualityPreset 2 }
        CliArgs = @("-dx12", "-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestMapProps", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = $ValidateMapProps
    },
    @{
        Id = "DX12_MapProps_School02"; Group = "DX12_DualRHI"; Title = "DX12 Map Props w_school_02 (-RanTestMapProps)"
        CliArgs = @("-dx12", "-RanTestStyle3", "-RanTestMapStem=w_school_02", "-RanTestMapProps", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = $ValidateMapProps
    },
    @{
        Id = "DX12_MapProps_City01"; Group = "DX12_DualRHI"; Title = "DX12 Map Props w_city_01 (-RanTestMapProps)"
        CliArgs = @("-dx12", "-RanTestStyle3", "-RanTestMapStem=w_city_01", "-RanTestMapProps", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = $ValidateMapProps
    },
    @{
        Id = "DX11_CleanHUD_School01_Day"; Group = "PhaseD_Core"; Title = "Clean Shipping -dx11 L_RanSchool01 Day (Zero Debug Clutter / Zero [PhaseC]/[PhaseD] Spam)"
        PreRun = { Set-IniV460Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 }
        CliArgs = @("-dx11", "-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestLightingMood=0", "-RanTestWeather=0", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = { param($Lines, $A, $S9, $P, $PngPath, $PC, $PD, $SW) return (Test-ZeroDebugClutter $Lines $false $false) }
    },

    # --- Group C: PerfBench (1080p High DX11) ---
    @{
        Id = "DX11_PerfBench_High_1080p"; Group = "DX11_Lookdev"; Title = "DX11 1080p High PerfBench (>= 60 FPS)"
        ExpectShot = $false; SamplePerf = $true
        PreRun = { Set-IniV460Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 -VSync $false }
        CliArgs = @("-dx11", "-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestPerfBench", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed", "-NoVSync")
        Validate = {
            param($Lines, $A, $S9, $P, $PngPath, $PC, $PD, $SW)
            $E = @()
            if (-not $P.ContainsKey("FPS")) { $E += "Missing [PerfBench] telemetry" }
            elseif ((Get-AuditScalar $P @("FPS") 0) -lt 60.0) { $E += "Expected >= 60 FPS @ 1080p High DX11, got $($P['FPS'])" }
            return $E
        }
    }
)

# --- Group D: Dual-RHI Low..Epic (0..3) Quality Matrix on L_RanSchool01 & L_RanMarket ---
$PresetNames = @("Low", "Med", "High", "Epic")
foreach ($RhiInfo in @(
    @{ Token = "DX11"; Flag = "-dx11"; Group = "DX11_Lookdev"; ExpectLumen = "0" },
    @{ Token = "DX12"; Flag = "-dx12"; Group = "DX12_DualRHI"; ExpectLumen = "" }
)) {
    foreach ($PresetIdx in 0..3) {
        $PName = $PresetNames[$PresetIdx]
        $RhiToken = $RhiInfo.Token
        $RhiFlag = $RhiInfo.Flag
        $GroupName = $RhiInfo.Group
        $ExpLumen = $RhiInfo.ExpectLumen
        $CaptPreset = $PresetIdx
        $CaptPName = $PName
        $CaptRhi = $RhiToken

        $Scenarios += @{
            Id = "${RhiToken}_Graphics_School01_${PName}"
            Group = $GroupName
            Title = "$RhiToken L_RanSchool01 Quality=$PName ($PresetIdx) + [Step9GraphicsAudit]"
            PreRun = { Set-IniV460Profile -TargetIniPath $IniPath -GraphicsRHI $CaptRhi -QualityPreset $CaptPreset }.GetNewClosure()
            CliArgs = @($RhiFlag, "-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestLightingMood=0", "-RanTestGraphics", "-RanTestGraphicsPreset=$PresetIdx", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
            Validate = {
                param($Lines, $A, $S9, $P, $PngPath, $PC, $PD, $SW)
                $E = @()
                if (-not ($Lines | Where-Object { $_ -match "\[Step9GraphicsAudit\].*Preset=$CaptPName.*RHI=$CaptRhi" })) {
                    $E += "Expected Preset=$CaptPName RHI=$CaptRhi in [Step9GraphicsAudit]"
                }
                if ($ExpLumen -ne "" -and -not ($Lines | Where-Object { $_ -match "\[Step9GraphicsAudit\].*LumenGI=$ExpLumen" })) {
                    $E += "Expected LumenGI=$ExpLumen on $CaptRhi"
                }
                if (-not ($Lines | Where-Object { $_ -match '\[Step9GraphicsAudit\] Verify .*CVarsOK=1 ExemptionsOK=1' })) {
                    $E += "Expected [Step9GraphicsAudit] Verify CVarsOK=1 ExemptionsOK=1"
                }
                return $E
            }.GetNewClosure()
        }

        $Scenarios += @{
            Id = "${RhiToken}_Graphics_Market_${PName}"
            Group = $GroupName
            Title = "$RhiToken L_RanMarket Quality=$PName ($PresetIdx) + [Step9GraphicsAudit] + PlazaLuma"
            PreRun = { Set-IniV460Profile -TargetIniPath $IniPath -GraphicsRHI $CaptRhi -QualityPreset $CaptPreset }.GetNewClosure()
            CliArgs = @($RhiFlag, "-RanTestMarket", "-RanTestLightingMood=0", "-RanTestGraphics", "-RanTestGraphicsPreset=$PresetIdx", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
            Validate = {
                param($Lines, $A, $S9, $P, $PngPath, $PC, $PD, $SW)
                $E = @()
                if (-not ($Lines | Where-Object { $_ -match "\[Step9GraphicsAudit\].*Preset=$CaptPName.*RHI=$CaptRhi" })) {
                    $E += "Expected Preset=$CaptPName RHI=$CaptRhi in [Step9GraphicsAudit]"
                }
                if ($ExpLumen -ne "" -and -not ($Lines | Where-Object { $_ -match "\[Step9GraphicsAudit\].*LumenGI=$ExpLumen" })) {
                    $E += "Expected LumenGI=$ExpLumen on $CaptRhi"
                }
                if (-not ($Lines | Where-Object { $_ -match '\[Step9GraphicsAudit\] Verify .*CVarsOK=1 ExemptionsOK=1' })) {
                    $E += "Expected [Step9GraphicsAudit] Verify CVarsOK=1 ExemptionsOK=1"
                }
                if ($A["MapStem"] -ne "mrm_tradezone_new") {
                    $E += "Expected MapStem=mrm_tradezone_new, got '$($A['MapStem'])'"
                }
                $Luma = Get-PngPlazaLuma $PngPath
                if (-not $Luma.Valid -or $Luma.PlazaFloorLuma -lt 35.0) {
                    $E += "Dark $CaptRhi Market ($CaptPName) plaza floor detected: PlazaFloorLuma=$($Luma.PlazaFloorLuma) AvgMidLuma=$($Luma.AvgMidLuma) (expected >= 35.0)"
                } else {
                    Write-Host "  [VisualLuma] ${CaptRhi}_Market_${CaptPName} PlazaFloorLuma=$($Luma.PlazaFloorLuma) AvgMidLuma=$($Luma.AvgMidLuma) (OK)"
                }
                return $E
            }.GetNewClosure()
        }
    }
}

if ($FilterScenarios -and $FilterScenarios.Count -gt 0) {
    $Scenarios = @($Scenarios | Where-Object {
        $Id = $_.Id
        $Matched = $false
        foreach ($Pat in $FilterScenarios) { if ($Id -like "*$Pat*") { $Matched = $true; break } }
        $Matched
    })
}

$Results = New-Object System.Collections.Generic.List[object]
$CrossChecks = New-Object System.Collections.Generic.List[object]

try {
    Stop-LingeringUezest
    Set-IniV460Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 -VSync $false

    foreach ($Sc in $Scenarios) {
        $Res = Invoke-V460Scenario -Scenario $Sc
        $null = $Results.Add($Res)
        if ($StopOnFailure -and -not $Res.Passed) {
            Write-Warning "Stopping early due to -StopOnFailure."
            break
        }
    }

    # --- Group E: Full 2-Account Live Functional QA (-dx11 -RanTestStep10, jv111 host + jv222 guest, >= 68s cooldown) ---
    $RunStep10 = (-not $EffectiveSkipLive) -and ((-not $FilterScenarios) -or ($FilterScenarios.Count -eq 0) -or ($FilterScenarios -match 'Step10|Live'))
    if ($RunStep10) {
        Write-Host ""
        Write-Host "=== [Live_Step10_2Account_QA] Dual-Account Live QA (-dx11 jv111 host + jv222 guest) ===" -ForegroundColor Cyan
        Wait-AccountCooldown -AccountId "jv111" -MinSpacingSec 68
        Wait-AccountCooldown -AccountId "jv222" -MinSpacingSec 68

        Stop-LingeringUezest
        Clear-AuditAndRuntimeLogs
        Set-IniV460Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 -VSync $false

        $Sw10 = [System.Diagnostics.Stopwatch]::StartNew()
        $HostArgs = "-dx11 -RanAutoTest -RanUser=jv111 -RanPass=123456 -RanTestCharIdx=$HostCharIdx -RanTestStep10 -RanQaRole=host -RanTestLevelEffects -RanTestMapProps -RanTestSfx -RanTestRanks -RanMuteAudio -ResX=1280 -ResY=720 -Windowed"
        $GuestArgs = "-dx11 -RanAutoTest -RanUser=jv222 -RanPass=123456 -RanTestCharIdx=$GuestCharIdx -RanTestStep10 -RanQaRole=guest -RanTestLevelEffects -RanTestMapProps -RanTestSfx -RanTestRanks -RanMuteAudio -ResX=1280 -ResY=720 -Windowed"

        $HostProc = Start-Process -FilePath $ExePath -ArgumentList $HostArgs -WorkingDirectory (Split-Path -Parent $ExePath) -PassThru
        Start-Sleep -Milliseconds 1200
        $GuestProc = Start-Process -FilePath $ExePath -ArgumentList $GuestArgs -WorkingDirectory (Split-Path -Parent $ExePath) -PassThru

        $HostAuditPath = Join-Path $LocalLogsDir "RanStep10Audit_host.txt"
        $GuestAuditPath = Join-Path $LocalLogsDir "RanStep10Audit_guest.txt"
        $HostCmdPath = Join-Path $LocalLogsDir "RanStep10Cmd_host.txt"
        $GuestCmdPath = Join-Path $LocalLogsDir "RanStep10Cmd_guest.txt"

        $BothReady = $false
        $Step10Failures = New-Object System.Collections.Generic.List[string]
        $CoLocated = $false
        $CoverageNotes = New-Object System.Collections.Generic.List[string]

        try {
            while ($Sw10.Elapsed.TotalSeconds -lt 55) {
                Start-Sleep -Milliseconds 700
                $HReady = (Test-Path -LiteralPath $HostAuditPath) -and ((Get-Content -LiteralPath $HostAuditPath -ErrorAction SilentlyContinue) -match 'DRIVER_READY')
                $GReady = (Test-Path -LiteralPath $GuestAuditPath) -and ((Get-Content -LiteralPath $GuestAuditPath -ErrorAction SilentlyContinue) -match 'DRIVER_READY')
                if ($HReady -and $GReady) { $BothReady = $true; break }
            }

            if ($BothReady) {
                $Utf8NoBom = New-Object System.Text.UTF8Encoding($false)
                [System.IO.File]::WriteAllLines($HostCmdPath, @(
                    "STATUS", "TARGET_NPC", "OPEN_SHOP market", "CLOSE_PANELS",
                    "UI_SHOW character", "UI_SHOW locker", "UI_SHOW bank", "UI_SHOW club", "CLOSE_PANELS"
                ), $Utf8NoBom)
                [System.IO.File]::WriteAllLines($GuestCmdPath, @(
                    "STATUS", "TARGET_MOB", "ATTACK_TARGET", "USE_SKILL 0",
                    "UI_SHOW inventory", "UI_SHOW party", "UI_SHOW pmarket", "UI_SHOW trade", "CLOSE_PANELS"
                ), $Utf8NoBom)
                Start-Sleep -Seconds 5

                $HRaw = @(Get-Content -LiteralPath $HostAuditPath -Encoding UTF8 -ErrorAction SilentlyContinue)
                $GRaw = @(Get-Content -LiteralPath $GuestAuditPath -Encoding UTF8 -ErrorAction SilentlyContinue)
                $HStatus = $HRaw | Where-Object { $_ -match 'CMD_OK STATUS Role=host' } | Select-Object -Last 1
                $GStatus = $GRaw | Where-Object { $_ -match 'CMD_OK STATUS Role=guest' } | Select-Object -Last 1

                $HMap = if ($HStatus -match 'Map=\(([^)]+)\)') { $Matches[1] } else { "" }
                $GMap = if ($GStatus -match 'Map=\(([^)]+)\)') { $Matches[1] } else { "" }
                $HRemote = if ($HStatus -match 'RemotePCs=(\d+)') { [int]$Matches[1] } else { 0 }
                $GRemote = if ($GStatus -match 'RemotePCs=(\d+)') { [int]$Matches[1] } else { 0 }
                $HInven = if ($HStatus -match 'InvenCount=(\d+)') { [int]$Matches[1] } else { 0 }
                $GInven = if ($GStatus -match 'InvenCount=(\d+)') { [int]$Matches[1] } else { 0 }
                $HPos = if ($HStatus -match 'RanPos=\(([^)]+)\)') { $Matches[1] } else { "" }
                $GPos = if ($GStatus -match 'RanPos=\(([^)]+)\)') { $Matches[1] } else { "" }

                $CoverageNotes.Add("HostMap=($HMap) Pos=($HPos) Inven=$HInven RemotePCs=$HRemote")
                $CoverageNotes.Add("GuestMap=($GMap) Pos=($GPos) Inven=$GInven RemotePCs=$GRemote")

                $CoLocated = ($HMap -ne "" -and $HMap -eq $GMap) -and ($HRemote -gt 0 -or $GRemote -gt 0)

                if ($CoLocated) {
                    Write-Host "[Step10] Host & Guest co-located on Map=($HMap) (RemotePCs H=$HRemote G=$GRemote); executing P2P Party/Trade/Duel suite..." -ForegroundColor Cyan
                    [System.IO.File]::WriteAllLines($HostCmdPath, @("TARGET_PC", "PARTY_INVITE"), $Utf8NoBom)
                    Start-Sleep -Seconds 2
                    [System.IO.File]::WriteAllLines($GuestCmdPath, @("PARTY_ACCEPT"), $Utf8NoBom)
                    Start-Sleep -Seconds 2
                    [System.IO.File]::WriteAllLines($HostCmdPath, @("PARTY_LEAVE", "TARGET_PC", "TRADE_REQ"), $Utf8NoBom)
                    Start-Sleep -Seconds 2
                    [System.IO.File]::WriteAllLines($GuestCmdPath, @("TRADE_ACCEPT", "CLOSE_PANELS"), $Utf8NoBom)
                    [System.IO.File]::WriteAllLines($HostCmdPath, @("CLOSE_PANELS", "STATUS"), $Utf8NoBom)
                    Start-Sleep -Seconds 2
                } else {
                    Write-Host "[Step10] CoLocated=False (Host Map=($HMap) Pos=($HPos) Remote=$HRemote, Guest Map=($GMap) Pos=($GPos) Remote=$GRemote); running per-client combat/skill/NPC/UI/PhaseC+D checks." -ForegroundColor Yellow
                }
            } else {
                $Step10Failures.Add("Both clients did not report DRIVER_READY within 55s")
            }
        } finally {
            foreach ($P in @($HostProc, $GuestProc)) {
                if ($P -and -not $P.HasExited) {
                    try { $P.Kill() } catch {}
                    $P.WaitForExit(3000) | Out-Null
                }
            }
            Stop-LingeringUezest
            $Script:LastAccountLoginUtc["jv111"] = [datetime]::UtcNow
            $Script:LastAccountLoginUtc["jv222"] = [datetime]::UtcNow
        }
        $Sw10.Stop()

        $S10Lines = @(Read-AllAuditAndRuntimeLines)
        $S10LogOut = Join-Path $ScenarioLogsDir "Live_Step10_2Account_QA.log"
        [System.IO.File]::WriteAllLines($S10LogOut, [string[]]$S10Lines, (New-Object System.Text.UTF8Encoding($false)))

        foreach ($FE in (Test-NoCrashOrFatalErrors $S10Lines)) {
            $Step10Failures.Add($FE)
        }

        $HStatusLine = $S10Lines | Where-Object { $_ -match 'CMD_OK STATUS Role=host' } | Select-Object -First 1
        $GStatusLine = $S10Lines | Where-Object { $_ -match 'CMD_OK STATUS Role=guest' } | Select-Object -First 1
        if (-not $HStatusLine) { $Step10Failures.Add("Missing CMD_OK STATUS Role=host") }
        elseif ($HStatusLine -notmatch 'UIPhase=2') { $Step10Failures.Add("Host did not reach UIPhase=2 (SNETLOBBY_CHARJOIN): $HStatusLine") }

        if (-not $GStatusLine) { $Step10Failures.Add("Missing CMD_OK STATUS Role=guest") }
        elseif ($GStatusLine -notmatch 'UIPhase=2') { $Step10Failures.Add("Guest did not reach UIPhase=2 (SNETLOBBY_CHARJOIN): $GStatusLine") }

        if ($BothReady) {
            if (-not ($S10Lines | Where-Object { $_ -match 'CMD_OK OPEN_SHOP Role=host' })) {
                $Step10Failures.Add("Host failed OPEN_SHOP market")
            }
            if (-not ($S10Lines | Where-Object { $_ -match 'CMD_OK UI_SHOW Role=host Panel=character' })) {
                $Step10Failures.Add("Host failed UI_SHOW character")
            }
            if (-not ($S10Lines | Where-Object { $_ -match 'CMD_OK UI_SHOW Role=host Panel=locker' })) {
                $Step10Failures.Add("Host failed UI_SHOW locker")
            }
            if (-not ($S10Lines | Where-Object { $_ -match 'CMD_OK UI_SHOW Role=host Panel=club' })) {
                $Step10Failures.Add("Host failed UI_SHOW club")
            }
            if (-not ($S10Lines | Where-Object { $_ -match 'CMD_OK UI_SHOW Role=guest Panel=inventory' })) {
                $Step10Failures.Add("Guest failed UI_SHOW inventory")
            }
            if (-not ($S10Lines | Where-Object { $_ -match 'CMD_OK UI_SHOW Role=guest Panel=pmarket' })) {
                $Step10Failures.Add("Guest failed UI_SHOW pmarket")
            }
            if (-not ($S10Lines | Where-Object { $_ -match 'CMD_OK USE_SKILL Role=guest' })) {
                $Step10Failures.Add("Guest failed USE_SKILL 0")
            }

            $LiveProps = $S10Lines | Where-Object { $_ -match '\[PhaseD\]\[MapProps\]' } | Select-Object -Last 1
            if (-not $LiveProps) {
                $Step10Failures.Add("Missing [PhaseD][MapProps] audit in live 2-account run")
            } else {
                $PropsMap = Parse-KvFromLine $LiveProps '[PhaseD][MapProps]'
                if ((Get-AuditScalar $PropsMap @("Instances") 0) -le 0) {
                    $Step10Failures.Add("Expected live map props Instances > 0 in $LiveProps")
                }
                if ((Get-AuditScalar $PropsMap @("MissingAssets") -1) -ne 0) {
                    $Step10Failures.Add("Expected live map props MissingAssets=0 in $LiveProps")
                }
                $CoverageNotes.Add("LiveProps=$LiveProps")
            }

            $LiveEff = $S10Lines | Where-Object { $_ -match '\[PhaseC\]\[LevelEff\]' } | Select-Object -Last 1
            if (-not $LiveEff) {
                $Step10Failures.Add("Missing [PhaseC][LevelEff] audit in live 2-account run")
            } else {
                $EffMap = Parse-KvFromLine $LiveEff '[PhaseC][LevelEff]'
                if ((Get-AuditScalar $EffMap @("Spawned") 0) -le 0) {
                    $Step10Failures.Add("Expected live map .egp effects Spawned > 0 in $LiveEff")
                }
            }

            $LiveSfx = $S10Lines | Where-Object { $_ -match '\[PhaseC\]\[SFX\]' } | Select-Object -Last 1
            if (-not $LiveSfx) {
                $Step10Failures.Add("Missing [PhaseC][SFX] audit in live 2-account run")
            } else {
                $SfxMap = Parse-KvFromLine $LiveSfx '[PhaseC][SFX]'
                if ((Get-AuditScalar $SfxMap @("CachedTotal", "DirectLoaded", "RegistrySFX") 0) -lt 125) {
                    $Step10Failures.Add("Expected >= 125 expanded SFX in live run: $LiveSfx")
                }
            }

            $LiveRank = $S10Lines | Where-Object { $_ -match '\[PhaseC\]\[Ranks\]|MMR=' } | Select-Object -Last 1
            if ($LiveRank) {
                $CoverageNotes.Add("LiveRank=$LiveRank")
            }

            if ($CoLocated) {
                if (-not ($S10Lines | Where-Object { $_ -match 'CMD_OK PARTY_ACCEPT Role=guest' })) {
                    $Step10Failures.Add("Co-located P2P PARTY_ACCEPT did not complete")
                }
                if (-not ($S10Lines | Where-Object { $_ -match 'CMD_OK TRADE_ACCEPT Role=guest' })) {
                    $Step10Failures.Add("Co-located P2P TRADE_ACCEPT did not complete")
                }
            }
        }

        $S10Pass = ($Step10Failures.Count -eq 0)
        Write-Host "[$(if ($S10Pass) { 'PASS' } else { 'FAIL' })] Live_Step10_2Account_QA | CoLocated=$CoLocated | Time=$([math]::Round($Sw10.Elapsed.TotalSeconds,2))s" -ForegroundColor $(if ($S10Pass) { 'Green' } else { 'Red' })
        foreach ($L in ($S10Lines | Where-Object { $_ -match 'DRIVER_READY|CMD_OK|CMD_ERR|\[PhaseC\]|\[PhaseD\]' })) { Write-Host "  $L" }
        foreach ($F in $Step10Failures) { Write-Host "  FAILURE: $F" -ForegroundColor Red }

        $null = $Results.Add([pscustomobject]@{
            Id = "Live_Step10_2Account_QA"
            Group = "Live_QA"
            Title = "2-Account Live QA (-dx11 jv111 host + jv222 guest)"
            Skipped = $false
            Passed = $S10Pass
            ExitCode = if ($S10Pass) { 0 } else { 1 }
            TimedOut = $false
            DurationSec = [math]::Round($Sw10.Elapsed.TotalSeconds, 2)
            ScreenshotPath = ""
            ScreenshotBytes = 0
            LogPath = $S10LogOut
            SummaryLine = "CoLocated=$CoLocated | " + ($CoverageNotes -join " | ")
            Failures = $Step10Failures.ToArray()
            AuditMap = @{}
            Step9Map = @{}
            PerfMap = @{}
            PhaseCMap = @{}
            PhaseDMap = @{}
            SweepMap = @{}
            MemStats = $null
        })
    }

    # --- Cross-Run DX11 vs DX12 Dual-RHI Comparison Checks ---
    $Dx11Sweep = $Results | Where-Object { $_.Id -eq "DX11_MapSweep_74" -and -not $_.Skipped } | Select-Object -First 1
    $Dx12Sweep = $Results | Where-Object { $_.Id -eq "DX12_MapSweep_74" -and -not $_.Skipped } | Select-Object -First 1
    if ($Dx11Sweep -and $Dx12Sweep) {
        $CrossChecks.Add([pscustomobject]@{
            Name = "DualRHI_DX11_And_DX12_MapSweep_74"
            Passed = ($Dx11Sweep.Passed -and $Dx12Sweep.Passed)
            Detail = "DX11=$($Dx11Sweep.Passed) ($($Dx11Sweep.DurationSec)s) | DX12=$($Dx12Sweep.Passed) ($($Dx12Sweep.DurationSec)s)"
        })
    }

    $Dx11Props = $Results | Where-Object { $_.Id -eq "DX11_MapProps_School01" -and -not $_.Skipped } | Select-Object -First 1
    $Dx12Props = $Results | Where-Object { $_.Id -eq "DX12_MapProps_School01" -and -not $_.Skipped } | Select-Object -First 1
    if ($Dx11Props -and $Dx12Props) {
        $PropsDualOk = $Dx11Props.Passed -and $Dx12Props.Passed -and ($Dx11Props.ScreenshotBytes -ge 10240) -and ($Dx12Props.ScreenshotBytes -ge 10240)
        $CrossChecks.Add([pscustomobject]@{
            Name = "DualRHI_DX11_And_DX12_MapProps_School01"
            Passed = $PropsDualOk
            Detail = "DX11=$($Dx11Props.Passed) ($($Dx11Props.ScreenshotBytes)B) | DX12=$($Dx12Props.Passed) ($($Dx12Props.ScreenshotBytes)B)"
        })
    }

    $SchoolTiers = @($Results | Where-Object { $_.Id -match '^DX1(1|2)_Graphics_School01_(Low|Med|High|Epic)$' -and -not $_.Skipped })
    if ($SchoolTiers.Count -ge 4) {
        $AllSchoolOk = (@($SchoolTiers | Where-Object { -not $_.Passed }).Count -eq 0)
        $CrossChecks.Add([pscustomobject]@{
            Name = "DualRHI_School01_Low_To_Epic_QualityMatrix"
            Passed = $AllSchoolOk
            Detail = "Count=$($SchoolTiers.Count) AllPassed=$AllSchoolOk"
        })
    }

    $MaleCov = $Results | Where-Object { $_.Id -eq "DX11_PhaseD_CpsCoverage" -and -not $_.Skipped } | Select-Object -First 1
    $FemCov = $Results | Where-Object { $_.Id -eq "DX11_PhaseD_FemaleCostume" -and -not $_.Skipped } | Select-Object -First 1
    if ($MaleCov -and $FemCov) {
        $CovBothOk = $MaleCov.Passed -and $FemCov.Passed -and ($MaleCov.ScreenshotBytes -ge 10240) -and ($FemCov.ScreenshotBytes -ge 10240)
        $CrossChecks.Add([pscustomobject]@{
            Name = "PhaseD_Male_And_Female_Costume_CloseUp_Screenshots"
            Passed = $CovBothOk
            Detail = "Male=$($MaleCov.Passed) ($($MaleCov.ScreenshotBytes)B) | Female=$($FemCov.Passed) ($($FemCov.ScreenshotBytes)B)"
        })
    }

    $MarketTiers = @($Results | Where-Object { $_.Id -match '^DX1(1|2)_Graphics_Market_(Low|Med|High|Epic)$' -and -not $_.Skipped })
    if ($MarketTiers.Count -ge 4) {
        $AllMarketOk = (@($MarketTiers | Where-Object { -not $_.Passed }).Count -eq 0)
        $CrossChecks.Add([pscustomobject]@{
            Name = "DualRHI_Market_Low_To_Epic_QualityMatrix"
            Passed = $AllMarketOk
            Detail = "Count=$($MarketTiers.Count) AllPassed=$AllMarketOk"
        })
    }
} finally {
    Stop-LingeringUezest
    if (-not $SkipIniBackup) {
        if ($IniExistedBefore -and $null -ne $IniBackupBytes) {
            Ensure-Directory (Split-Path -Parent $IniPath)
            [System.IO.File]::WriteAllBytes($IniPath, $IniBackupBytes)
            Write-Host "[Cleanup] Restored original GameUserSettings.ini."
        } elseif (-not $IniExistedBefore -and (Test-Path -LiteralPath $IniPath)) {
            Remove-Item -LiteralPath $IniPath -Force -ErrorAction SilentlyContinue
            Write-Host "[Cleanup] Removed temporary GameUserSettings.ini."
        }
    }
}

# ---------------------------------------------------------------------------
# Report Generation (report.json & report.md)
# ---------------------------------------------------------------------------

$Total = $Results.Count
$PassedCount = @($Results | Where-Object { $_.Passed }).Count
$FailedCount = $Total - $PassedCount
$FailedPre = @($PreflightChecks | Where-Object { -not $_.Passed }).Count
$FailedCross = @($CrossChecks | Where-Object { -not $_.Passed }).Count
$OverallPass = ($Total -gt 0) -and ($FailedCount -eq 0) -and ($FailedPre -eq 0) -and ($FailedCross -eq 0)

$Summary = [ordered]@{
    Version = "4.6.0"
    TimestampUtc = [datetime]::UtcNow.ToString("o")
    ExePath = $ExePath
    OutputDir = $OutputDir
    OverallPass = $OverallPass
    TotalScenarios = $Total
    PassedScenarios = $PassedCount
    FailedScenarios = $FailedCount
    PreflightChecks = $PreflightChecks.ToArray()
    CrossRunChecks = $CrossChecks.ToArray()
    Scenarios = $Results.ToArray()
}

$JsonPath = Join-Path $OutputDir "report.json"
$Summary | ConvertTo-Json -Depth 7 | Set-Content -LiteralPath $JsonPath -Encoding UTF8

$Md = New-Object System.Collections.Generic.List[string]
$Md.Add("# UEZEST v4.6.0 Win64 Shipping Verification Report")
$Md.Add("")
$Md.Add("- **Timestamp (UTC):** $($Summary.TimestampUtc)")
$Md.Add("- **Executable:** ``$ExePath``")
$Md.Add("- **Overall Result:** **$(if ($OverallPass) { 'PASS' } else { 'FAIL' })** ($PassedCount / $Total scenarios passed, $FailedPre gate failures, $FailedCross cross-run failures)")
$Md.Add("")
$Md.Add("## Static, Manifest & Launcher Delta-Patch Gates")
$Md.Add("")
$Md.Add("| Gate | Result | Detail |")
$Md.Add("|---|---|---|")
foreach ($PC in $PreflightChecks) {
    $Md.Add("| $($PC.Name) | $(if ($PC.Passed) { 'PASS' } else { 'FAIL' }) | $($PC.Detail.Replace('|','\|')) |")
}
$Md.Add("")
$Md.Add("## Scenario Results")
$Md.Add("")
$Md.Add("| Scenario | Group | Result | Exit | Time(s) | PNG Bytes | Notes / Telemetry |")
$Md.Add("|---|---|---|---:|---:|---:|---|")
foreach ($R in $Results) {
    $Note = if ($R.Passed) { [string]$R.SummaryLine } else { ($R.Failures -join "; ") }
    $Note = $Note.Replace("|", "\|")
    $Md.Add("| $($R.Id) | $($R.Group) | $(if ($R.Passed) { 'PASS' } else { 'FAIL' }) | $($R.ExitCode) | $($R.DurationSec) | $($R.ScreenshotBytes) | $Note |")
}
if ($CrossChecks.Count -gt 0) {
    $Md.Add("")
    $Md.Add("## Cross-Run Matrix Checks")
    $Md.Add("")
    $Md.Add("| Check | Result | Detail |")
    $Md.Add("|---|---|---|")
    foreach ($C in $CrossChecks) {
        $Md.Add("| $($C.Name) | $(if ($C.Passed) { 'PASS' } else { 'FAIL' }) | $($C.Detail) |")
    }
}

$MdPath = Join-Path $OutputDir "report.md"
[System.IO.File]::WriteAllLines($MdPath, $Md.ToArray(), (New-Object System.Text.UTF8Encoding($false)))

Write-Host ""
Write-Host "============================================================"
Write-Host "UEZEST v4.6.0 Verification Summary: $(if ($OverallPass) { 'PASS' } else { 'FAIL' }) ($PassedCount/$Total passed, GateFail=$FailedPre, CrossFail=$FailedCross)" -ForegroundColor $(if ($OverallPass) { 'Green' } else { 'Red' })
Write-Host "Report JSON: $JsonPath"
Write-Host "Report MD  : $MdPath"
Write-Host "Screenshots: $ShotsDir"
Write-Host "============================================================"

if (-not $OverallPass) { exit 1 }
exit 0
