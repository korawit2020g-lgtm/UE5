<#
.SYNOPSIS
    UEZEST v4.5.0 (Phase C — LevelEdit .egp World Effects, Skeleton/Bone/Anim Expansion,
    Batch Rigged Crows/NPCs, Expanded SFX & Rank/MMR Badges) Win64 Shipping Verification Suite.

.DESCRIPTION
    Executes automated black-box verification against Packaged Win64 Shipping
    (Packaged_Shipping\Windows\UEZEST\Binaries\Win64\UEZEST-Win64-Shipping.exe):
      1. Static & Sync Gates:
         - Tools\sync_client_data.py --check (4.5.0.83.1051, 22/22 TSVs)
         - UEZEST-Launcher.ps1 -NoGui -CheckOnly (v4.5.0, default DX11 + DX12 toggle persistence)
         - Pak / IoStore / Staged Content checks:
           * UEZEST-Windows.pak: UEZEST_PCD3D_SM5.stable.upipelinecache (>= 72,396 bytes)
           * Staged Content\RanData\*.tsv (22/22 incl. MapEffectsRegistry, EffectEgpRegistry, RankRegistry)
           * UEZEST-Windows.utoc: RanEffects/LevelEditTex/*, RanEffects/M_RanLevelEff_*,
             RanUI/Ranks/*, Audio/SFX/*, RanChars/PlayerV2/*, RanChars/CrowsRigged/*, RanChars/NpcRigged/*
      2. Offline Dual-RHI (-dx11 and -dx12) Phase C Verification:
         - LevelEdit .egp effects (-RanTestStyle3 -RanTestLevelEffects) on L_RanSchool01 & L_RanMarket
           (Spawned > 0, MissingTex=0, MissingMat=0, Get-PngPlazaLuma >= 35.0)
         - Animations & Rigging (-dx11 -RanTestAnims: >= 45 Male/Female clips, Wings on Bip01_Spine2,
           CrowRigAssetMap >= 1000)
         - Rank/MMR Badges & Clean HUD (-dx11 -RanTestRanks -RanTestPanels -RanTestPanelsPage=core1:
           10/10 rank textures + T_RanGui_MMR, [C] Rank + MMR, zero [ ] nameplate brackets & zero debug clutter)
         - Expanded SFX (-dx11 -RanTestSfx: >= 125 SFX loaded, Failed=0)
         - Lookdev & PerfBench (-dx11 & -dx12 L_RanSchool01 + L_RanMarket, DX11 1080p High >= 60 FPS)
      3. Live 2-Account Functional QA (-dx11 -RanTestStep10, jv111 host + jv222 guest, >= 68s cooldown):
         - SNETLOBBY_CHARJOIN (UIPhase=2, MMR/bRankName/bRankMark), map .egp effects spawned,
           expanded SFX, NPC/Mob/Skill/UI checks, P2P when co-located, and zero fatal/ensure errors.

    Saves screenshots, logs, report.json, and report.md under Saved\Verify_v450\ (or -OutputDir).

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
    $OutputDir = Join-Path $ProjectRoot "Saved\Verify_v450"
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

function Set-IniV450Profile {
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
    $ExplicitLogs = @("RanPhaseCAudit.txt", "RanStyle3Audit.txt", "RanStep7Audit.txt", "RanStep9Audit.txt", "RanPerfBench.txt", "RanM3VfxAudit.txt", "RanStep5Audit.txt", "RanStep10Audit_host.txt", "RanStep10Audit_guest.txt")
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

function Test-ZeroDebugClutter([string[]]$Lines, [bool]$AllowPhaseCAuditFile = $false) {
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

function Invoke-V450Scenario {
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
            Failures = @(); AuditMap = @{}; Step9Map = @{}; PerfMap = @{}; PhaseCMap = @{}; MemStats = $null
        }
    }
    if ($SkipDx12 -and $IsDx12) {
        Write-Host "[SKIP] $Id (-SkipDx12 enabled)" -ForegroundColor Yellow
        return [pscustomobject]@{
            Id = $Id; Group = $Scenario.Group; Title = $Scenario.Title; Skipped = $true
            Passed = $true; ExitCode = 0; TimedOut = $false; DurationSec = 0
            ScreenshotPath = ""; ScreenshotBytes = 0; LogPath = ""; SummaryLine = "SKIPPED (-SkipDx12)"
            Failures = @(); AuditMap = @{}; Step9Map = @{}; PerfMap = @{}; PhaseCMap = @{}; MemStats = $null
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
        $CustomErrs = & $Scenario.Validate $AuditLines $Style3Map $Step9Map $PerfMap $ShotPath $PhaseCMap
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
    if ($PhaseCMap.ContainsKey("_Raw")) { Write-Host "  $($PhaseCMap['_Raw'])" }
    if ($Step9Map.ContainsKey("_Raw"))  { Write-Host "  $($Step9Map['_Raw'])" }
    if ($Style3Map.ContainsKey("_Raw")) { Write-Host "  $($Style3Map['_Raw'])" }
    if ($PerfMap.ContainsKey("_Raw"))   { Write-Host "  $($PerfMap['_Raw'])" }
    if (-not $Passed) {
        foreach ($F in $Failures) { Write-Host "  FAILURE: $F" -ForegroundColor Red }
    }

    $SummaryLine = if ($PerfMap.ContainsKey("_Raw")) {
        $PerfMap["_Raw"]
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
        MemStats = [pscustomobject]@{ WorkingSetMB = $MaxWs; PrivateMemMB = $MaxPriv; DedicatedVRAM_MB = $MaxDedVram }
    }
}

# ---------------------------------------------------------------------------
# Gate 1: Static & Sync Checks (v4.5.0)
# ---------------------------------------------------------------------------

if (-not (Test-Path -LiteralPath $ExePath)) {
    throw "Packaged Win64 Shipping executable not found: $ExePath"
}

Ensure-Directory $OutputDir
Ensure-Directory $ShotsDir
Ensure-Directory $ScenarioLogsDir
Ensure-Directory $TempDir

$PreflightChecks = New-Object System.Collections.Generic.List[object]

# 1.1 sync_client_data.py --check (4.5.0.83.1051, 22/22 TSVs)
Write-Host "=== [Gate 1.1] Client Data Sync Check (4.5.0.83.1051, 22/22 TSVs) ===" -ForegroundColor Cyan
$SyncOut = & $Ue5Python (Join-Path $ProjectRoot "Tools\sync_client_data.py") --check 2>&1
$SyncExit = $LASTEXITCODE
$SyncJoined = ($SyncOut -join " | ")
Write-Host ($SyncOut -join "`n")
$SyncHasVer = ($SyncJoined -match '4\.5\.0\.83\.1051') -or (($SyncJoined -match 'PatchVer=83') -and ($SyncJoined -match 'GameVer=1051'))
$SyncHas22 = ($SyncJoined -match '22/22') -or ($SyncJoined -match '22\s+TSV')
$SyncPass = ($SyncExit -eq 0) -and $SyncHasVer -and $SyncHas22
$PreflightChecks.Add([pscustomobject]@{
    Name = "ClientDataSync_Check_v450"
    Passed = $SyncPass
    Detail = "Exit=$SyncExit | VerOK=$SyncHasVer | Tsv22OK=$SyncHas22 | $SyncJoined"
})

# 1.1b Permanent Regression Guards: 0x0204 WLD1_VER_3 & 0x0004 MESH EffectEgpRegistry.tsv integrity
Write-Host ""
Write-Host "=== [Gate 1.1b] Phase C TSV Regression Guards (MapEffectsRegistry & EffectEgpRegistry) ===" -ForegroundColor Cyan
$MapEffTsvPath = Join-Path $ProjectRoot "Content\RanData\MapEffectsRegistry.tsv"
$EgpTsvPath = Join-Path $ProjectRoot "Content\RanData\EffectEgpRegistry.tsv"
$TsvGuardErrs = New-Object System.Collections.Generic.List[string]
$MapEffDataRows = 0
$HasCdmIndoor = $false
$HasPvpMap = $false
$EgpTotalRows = 0
$EgpBadCols = 0
$EgpCtrlChars = 0

if (-not (Test-Path -LiteralPath $MapEffTsvPath)) {
    $TsvGuardErrs.Add("Missing MapEffectsRegistry.tsv")
} else {
    $MapLines = @([System.IO.File]::ReadAllLines($MapEffTsvPath, [System.Text.Encoding]::UTF8) | Where-Object { -not [string]::IsNullOrWhiteSpace($_) })
    $MapEffDataRows = [math]::Max(0, $MapLines.Count - 1)
    if ($MapEffDataRows -lt 680) { $TsvGuardErrs.Add("MapEffectsRegistry.tsv data rows=$MapEffDataRows (< 680)") }
    foreach ($ML in $MapLines) {
        if ($ML -match '^cdm_indoor\t') { $HasCdmIndoor = $true }
        if ($ML -match '^pvpMap\t') { $HasPvpMap = $true }
    }
    if (-not $HasCdmIndoor) { $TsvGuardErrs.Add("MapEffectsRegistry.tsv missing cdm_indoor (0x0204 WLD1_VER_3)") }
    if (-not $HasPvpMap) { $TsvGuardErrs.Add("MapEffectsRegistry.tsv missing pvpMap (0x0204 WLD1_VER_3)") }
}

if (-not (Test-Path -LiteralPath $EgpTsvPath)) {
    $TsvGuardErrs.Add("Missing EffectEgpRegistry.tsv")
} else {
    $EgpLines = @([System.IO.File]::ReadAllLines($EgpTsvPath, [System.Text.Encoding]::UTF8) | Where-Object { $_ -ne "" })
    $EgpTotalRows = $EgpLines.Count
    foreach ($EL in $EgpLines) {
        if ($EL -match '[\x00-\x08\x0A-\x1F]') {
            $EgpCtrlChars++
        }
        $Cols = $EL -split "`t", -1
        if ($Cols.Length -ne 19) {
            $EgpBadCols++
        }
    }
    if ($EgpTotalRows -le 1) { $TsvGuardErrs.Add("EffectEgpRegistry.tsv empty (rows=$EgpTotalRows)") }
    if ($EgpBadCols -gt 0) { $TsvGuardErrs.Add("EffectEgpRegistry.tsv has $EgpBadCols malformed rows (expected 19 tab columns)") }
    if ($EgpCtrlChars -gt 0) { $TsvGuardErrs.Add("EffectEgpRegistry.tsv has $EgpCtrlChars rows with ASCII control chars < 0x20") }
}

$TsvGuardPass = ($TsvGuardErrs.Count -eq 0)
$TsvGuardDetail = "MapEffRows=$MapEffDataRows cdm_indoor=$HasCdmIndoor pvpMap=$HasPvpMap | EgpRows=$EgpTotalRows BadCols=$EgpBadCols CtrlChars=$EgpCtrlChars"
if (-not $TsvGuardPass) { $TsvGuardDetail += " | Errors: $($TsvGuardErrs -join '; ')" }
Write-Host "TsvGuards: Pass=$TsvGuardPass | $TsvGuardDetail"
$PreflightChecks.Add([pscustomobject]@{
    Name = "PhaseC_TsvIntegrity_0204_And_Egp"
    Passed = $TsvGuardPass
    Detail = $TsvGuardDetail
})

# 1.2 UEZEST-Launcher.ps1 -NoGui -CheckOnly + RHI default DX11 + DX12 toggle persistence + v4.5.0 UserAgent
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
        if ($ManObj -and [string]$ManObj.version -eq "4.5.0") {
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
$LauncherVerOk = ($LauncherCheckText -match 'UEZEST Launcher v4\.5\.0')
$LauncherRaw = Get-Content -LiteralPath $LauncherPath -Raw -Encoding UTF8
$UserAgentOk = ($LauncherRaw -match 'UEZEST-Launcher/4\.5\.0')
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
Write-Host "LauncherGate: Pass=$LauncherPass | CheckExit=$LauncherCheckExit (LocalManifest=$UseLocalManifest) | DefaultDX11=$DefaultRhiOk | Ver450=$LauncherVerOk | UA450=$UserAgentOk | DX12Saved=$Dx12PersistedInIni | DX12Reloaded=$Dx12ReloadedOk"
$PreflightChecks.Add([pscustomobject]@{
    Name = "Launcher_v450_CheckOnly_RHI_Persistence"
    Passed = $LauncherPass
    Detail = "CheckExit=$LauncherCheckExit LocalManifest=$UseLocalManifest DefaultDX11=$DefaultRhiOk Ver450=$LauncherVerOk UA450=$UserAgentOk DX12Saved=$Dx12PersistedInIni DX12Reloaded=$Dx12ReloadedOk | Toggle=$ToggleText"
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
    if (-not $PsoOk) { $MissingPakParts.Add("UEZEST_PCD3D_SM5.stable.upipelinecache(>=72396B)") }

    # RanData/*.tsv may be staged Non-UFS on disk and/or inside .pak
    $StagedTsvs = @()
    if (Test-Path -LiteralPath $StagedRanDataDir) {
        $StagedTsvs = @(Get-ChildItem -LiteralPath $StagedRanDataDir -Filter "*.tsv" -File -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Name)
    }
    $PakTsvs = @($PakList | Select-String -Pattern 'RanData/.*\.tsv' | ForEach-Object { $_.ToString() })
    $TsvCount = [math]::Max($StagedTsvs.Count, $PakTsvs.Count)
    $HasReqTsvs = ($StagedTsvs -contains "MapEffectsRegistry.tsv") -and ($StagedTsvs -contains "EffectEgpRegistry.tsv") -and ($StagedTsvs -contains "RankRegistry.tsv")
    $RanDataOk = ($TsvCount -ge 22) -and $HasReqTsvs
    if (-not $RanDataOk) { $MissingPakParts.Add("RanData/*.tsv(count=$TsvCount,req=$HasReqTsvs)") }
} else {
    $MissingPakParts.Add("UnrealPak_or_PakMissing")
}

$UtocOk = $false
if ((Test-Path -LiteralPath $UnrealPakExe) -and (Test-Path -LiteralPath $UtocPath)) {
    # Note: UnrealPak.exe on .utoc prints LogIoStore entries and may return exit code 1; inspect output lines directly.
    $UtocList = @(& $UnrealPakExe $UtocPath -List 2>&1 | ForEach-Object { $_.ToString() })
    $RequiredAssetBuckets = [ordered]@{
        "LevelEditTex" = 'Content/RanEffects/LevelEditTex/'
        "M_RanLevelEff" = 'Content/RanEffects/M_RanLevelEff_'
        "Ranks"         = 'Content/RanUI/Ranks/'
        "AudioSFX"      = 'Content/Audio/SFX/'
        "PlayerV2"      = 'Content/RanChars/PlayerV2/'
        "CrowsRigged"   = 'Content/RanChars/CrowsRigged/'
        "NpcRigged"     = 'Content/RanChars/NpcRigged/'
    }
    $UtocOk = $true
    foreach ($Key in $RequiredAssetBuckets.Keys) {
        $Pat = $RequiredAssetBuckets[$Key]
        $Count = @($UtocList | Select-String -Pattern $Pat).Count
        $UtocChecks[$Key] = $Count
        $MinCount = if ($Key -eq "AudioSFX") { 125 } elseif ($Key -eq "LevelEditTex") { 50 } elseif ($Key -eq "Ranks") { 10 } else { 1 }
        if ($Count -lt $MinCount) {
            $UtocOk = $false
            $MissingPakParts.Add("${Key}(got=$Count,min=$MinCount)")
        }
    }
    foreach ($RecoveredTex in @("T_Eff_beam_120229", "T_Eff_cloud", "T_Eff_wavening_new11")) {
        if (-not ($UtocList | Select-String -Pattern $RecoveredTex -SimpleMatch)) {
            $UtocOk = $false
            $MissingPakParts.Add("MissingRecovered0204Tex($RecoveredTex)")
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
    Name = "Pak_IoStore_RanData_PhaseC_Assets"
    Passed = $PakGatePass
    Detail = $PakDetail
})

# Backup GameUserSettings.ini
$IniExistedBefore = Test-Path -LiteralPath $IniPath
$IniBackupBytes = if (-not $SkipIniBackup -and $IniExistedBefore) { [System.IO.File]::ReadAllBytes($IniPath) } else { $null }

# ---------------------------------------------------------------------------
# Scenario Matrix (v4.5.0 Phase C)
# ---------------------------------------------------------------------------

$Scenarios = @(
    # --- Group A: Offline Phase C LevelEdit .egp World Effects (DX11 + DX12) ---
    @{
        Id = "DX11_LevelEff_School01"; Group = "PhaseC_LevelEff"; Title = "DX11 LevelEdit .egp World Effects L_RanSchool01 (-RanTestLevelEffects)"
        PreRun = { Set-IniV450Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 }
        CliArgs = @("-dx11", "-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestLevelEffects", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $S9, $P, $PngPath, $PC)
            $E = @(Test-ZeroDebugClutter $Lines $true)
            $EffLine = $Lines | Where-Object { $_ -match '\[PhaseC\]\[LevelEff\]' } | Select-Object -Last 1
            if (-not $EffLine) {
                $E += "Missing [PhaseC][LevelEff] audit line"
            } else {
                $Map = Parse-KvFromLine $EffLine '[PhaseC][LevelEff]'
                if ((Get-AuditScalar $Map @("Spawned") 0) -le 0) { $E += "Expected Spawned > 0 in $EffLine" }
                if ((Get-AuditScalar $Map @("MissingTex") -1) -ne 0) { $E += "Expected MissingTex=0 in $EffLine" }
                if ((Get-AuditScalar $Map @("MissingMat") -1) -ne 0) { $E += "Expected MissingMat=0 in $EffLine" }
            }
            return $E
        }
    },
    @{
        Id = "DX11_LevelEff_School03"; Group = "PhaseC_LevelEff"; Title = "DX11 LevelEdit .egp World Effects L_RanSchool03 (-RanTestMapStem=w_school_03 -RanTestLevelEffects)"
        CliArgs = @("-dx11", "-RanTestStyle3", "-RanTestMapStem=w_school_03", "-RanTestLevelEffects", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $S9, $P, $PngPath, $PC)
            $E = @(Test-ZeroDebugClutter $Lines $true)
            $EffLine = $Lines | Where-Object { $_ -match '\[PhaseC\]\[LevelEff\]' } | Select-Object -Last 1
            if (-not $EffLine) {
                $E += "Missing [PhaseC][LevelEff] audit line for w_school_03"
            } else {
                $Map = Parse-KvFromLine $EffLine '[PhaseC][LevelEff]'
                if ((Get-AuditScalar $Map @("Spawned") 0) -le 0) { $E += "Expected Spawned > 0 in $EffLine" }
                if ((Get-AuditScalar $Map @("MissingTex") -1) -ne 0) { $E += "Expected MissingTex=0 in $EffLine" }
                if ((Get-AuditScalar $Map @("MissingMat") -1) -ne 0) { $E += "Expected MissingMat=0 in $EffLine" }
            }
            return $E
        }
    },
    @{
        Id = "DX11_LevelEff_Market"; Group = "PhaseC_LevelEff"; Title = "DX11 LevelEdit .egp World Effects L_RanMarket (-RanTestMarket -RanTestLevelEffects, MapDefs=0 safe)"
        CliArgs = @("-dx11", "-RanTestMarket", "-RanTestLevelEffects", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $S9, $P, $PngPath, $PC)
            $E = @(Test-ZeroDebugClutter $Lines $true)
            $EffLine = $Lines | Where-Object { $_ -match '\[PhaseC\]\[LevelEff\]' } | Select-Object -Last 1
            if (-not $EffLine) {
                $E += "Missing [PhaseC][LevelEff] audit line"
            } else {
                $Map = Parse-KvFromLine $EffLine '[PhaseC][LevelEff]'
                $MapDefs = Get-AuditScalar $Map @("MapDefs") 0
                if ($MapDefs -gt 0 -and (Get-AuditScalar $Map @("Spawned") 0) -le 0) { $E += "Expected Spawned > 0 when MapDefs=$MapDefs in $EffLine" }
                if ((Get-AuditScalar $Map @("MissingTex") -1) -ne 0) { $E += "Expected MissingTex=0 in $EffLine" }
                if ((Get-AuditScalar $Map @("MissingMat") -1) -ne 0) { $E += "Expected MissingMat=0 in $EffLine" }
            }
            $Luma = Get-PngPlazaLuma $PngPath
            if (-not $Luma.Valid -or $Luma.PlazaFloorLuma -lt 35.0) {
                $E += "Unexpected dark DX11 Market plaza floor: PlazaFloorLuma=$($Luma.PlazaFloorLuma)"
            }
            return $E
        }
    },
    @{
        Id = "DX12_LevelEff_School01"; Group = "DX12_DualRHI"; Title = "DX12 LevelEdit .egp World Effects L_RanSchool01 (-RanTestLevelEffects)"
        PreRun = { Set-IniV450Profile -TargetIniPath $IniPath -GraphicsRHI "DX12" -QualityPreset 2 }
        CliArgs = @("-dx12", "-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestLevelEffects", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $S9, $P, $PngPath, $PC)
            $E = @(Test-ZeroDebugClutter $Lines $true)
            $EffLine = $Lines | Where-Object { $_ -match '\[PhaseC\]\[LevelEff\]' } | Select-Object -Last 1
            if (-not $EffLine) {
                $E += "Missing [PhaseC][LevelEff] audit line on DX12"
            } else {
                $Map = Parse-KvFromLine $EffLine '[PhaseC][LevelEff]'
                if ((Get-AuditScalar $Map @("Spawned") 0) -le 0) { $E += "Expected Spawned > 0 in $EffLine" }
                if ((Get-AuditScalar $Map @("MissingTex") -1) -ne 0) { $E += "Expected MissingTex=0 in $EffLine" }
                if ((Get-AuditScalar $Map @("MissingMat") -1) -ne 0) { $E += "Expected MissingMat=0 in $EffLine" }
            }
            return $E
        }
    },
    @{
        Id = "DX12_LevelEff_Market"; Group = "DX12_DualRHI"; Title = "DX12 LevelEdit .egp World Effects L_RanMarket (-RanTestMarket -RanTestLevelEffects, MapDefs=0 safe)"
        CliArgs = @("-dx12", "-RanTestMarket", "-RanTestLevelEffects", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $S9, $P, $PngPath, $PC)
            $E = @(Test-ZeroDebugClutter $Lines $true)
            $EffLine = $Lines | Where-Object { $_ -match '\[PhaseC\]\[LevelEff\]' } | Select-Object -Last 1
            if (-not $EffLine) {
                $E += "Missing [PhaseC][LevelEff] audit line on DX12 Market"
            } else {
                $Map = Parse-KvFromLine $EffLine '[PhaseC][LevelEff]'
                $MapDefs = Get-AuditScalar $Map @("MapDefs") 0
                if ($MapDefs -gt 0 -and (Get-AuditScalar $Map @("Spawned") 0) -le 0) { $E += "Expected Spawned > 0 when MapDefs=$MapDefs in $EffLine" }
                if ((Get-AuditScalar $Map @("MissingTex") -1) -ne 0) { $E += "Expected MissingTex=0 in $EffLine" }
                if ((Get-AuditScalar $Map @("MissingMat") -1) -ne 0) { $E += "Expected MissingMat=0 in $EffLine" }
            }
            $Luma = Get-PngPlazaLuma $PngPath
            if (-not $Luma.Valid -or $Luma.PlazaFloorLuma -lt 35.0) {
                $E += "Pitch-black DX12 Market plaza floor detected: PlazaFloorLuma=$($Luma.PlazaFloorLuma)"
            }
            return $E
        }
    },

    # --- Group B: Phase C Animations, Wings Spine2 Socket, Batch Rigs, Ranks & Expanded SFX ---
    @{
        Id = "DX11_PhaseC_Anims_Rigging"; Group = "PhaseC_Core"; Title = "DX11 Phase C Anims (>=45 clips/gender, Wings Bip01_Spine2, CrowRigAssetMap >= 1000)"
        PreRun = { Set-IniV450Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 }
        CliArgs = @("-dx11", "-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestAnims", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $S9, $P, $PngPath, $PC)
            $E = @(Test-ZeroDebugClutter $Lines $true)
            $AnimLine = $Lines | Where-Object { $_ -match '\[PhaseC\]\[Anims\]' } | Select-Object -Last 1
            if (-not $AnimLine) {
                $E += "Missing [PhaseC][Anims] audit line"
            } else {
                $Map = Parse-KvFromLine $AnimLine '[PhaseC][Anims]'
                $MaleClips = Get-AuditScalar $Map @("MaleClips", "LoadedMale", "Loaded") 0
                $FemaleClips = Get-AuditScalar $Map @("FemaleClips", "LoadedFemale", "Loaded") 0
                $RigMapCount = Get-AuditScalar $Map @("CrowRigAssetMap", "CrowRigRows", "RiggedRows") 0
                if ($MaleClips -lt 45) { $E += "Expected MaleClips >= 45 in $AnimLine" }
                if ($FemaleClips -lt 45) { $E += "Expected FemaleClips >= 45 in $AnimLine" }
                if ($RigMapCount -lt 1000) { $E += "Expected CrowRigAssetMap >= 1000 in $AnimLine" }
                if ($AnimLine -notmatch 'Bip01_Spine2') { $E += "Expected Wings attachment Bip01_Spine2 in $AnimLine" }
            }
            return $E
        }
    },
    @{
        Id = "DX11_PhaseC_Ranks_CleanHUD"; Group = "PhaseC_Core"; Title = "DX11 Phase C Ranks (10/10 + T_RanGui_MMR, [C] Rank+MMR, Clean Nameplate, Zero Debug Clutter)"
        CliArgs = @("-dx11", "-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestRanks", "-RanTestPanels", "-RanTestPanelsPage=core1", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $S9, $P, $PngPath, $PC)
            $E = @(Test-ZeroDebugClutter $Lines $true)
            $RankLine = $Lines | Where-Object { $_ -match '\[PhaseC\]\[Ranks\]' } | Select-Object -Last 1
            if (-not $RankLine) {
                $E += "Missing [PhaseC][Ranks] audit line"
            } else {
                $Map = Parse-KvFromLine $RankLine '[PhaseC][Ranks]'
                $LoadedRanks = Get-AuditScalar $Map @("RankTextures", "Loaded", "RankTex") 0
                if ($LoadedRanks -lt 10) { $E += "Expected 10/10 rank textures loaded in $RankLine" }
                if ($RankLine -match 'Failed=([1-9]\d*)') { $E += "Unexpected Failed rank loads in $RankLine" }
                if ($RankLine -match 'BracketedNameplate=1') { $E += "Forbidden [ ] brackets on nameplate in $RankLine" }
            }
            if (-not ($Lines | Where-Object { $_ -match '\[Step7ParityAudit\].*Page=core1' })) {
                $E += "Missing [Step7ParityAudit] Page=core1"
            }
            return $E
        }
    },
    @{
        Id = "DX11_PhaseC_SFX"; Group = "PhaseC_Core"; Title = "DX11 Phase C Expanded SFX (>=125 loaded, Failed=0)"
        CliArgs = @("-dx11", "-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestSfx", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $S9, $P, $PngPath, $PC)
            $E = @(Test-ZeroDebugClutter $Lines $true)
            $SfxLine = $Lines | Where-Object { $_ -match '\[PhaseC\]\[SFX\]\s+Audit' } | Select-Object -Last 1
            if (-not $SfxLine) {
                $SfxLine = $Lines | Where-Object { $_ -match '\[PhaseC\]\[SFX\]' } | Select-Object -Last 1
            }
            if (-not $SfxLine) {
                $E += "Missing [PhaseC][SFX] audit line"
            } else {
                $Map = Parse-KvFromLine $SfxLine '[PhaseC][SFX]'
                $TotalSfx = Get-AuditScalar $Map @("CachedTotal", "DirectLoaded", "RegistrySFX") 0
                $FailedSfx = Get-AuditScalar $Map @("Failed") -1
                if ($TotalSfx -lt 125) { $E += "Expected >= 125 loaded SFX in $SfxLine" }
                if ($FailedSfx -ne 0) { $E += "Expected Failed=0 SFX loads in $SfxLine" }
            }
            return $E
        }
    },
    @{
        Id = "DX11_CleanHUD_School01_Day"; Group = "PhaseC_Core"; Title = "Clean Shipping -dx11 L_RanSchool01 Day (Zero Debug Clutter / Zero [PhaseC] Spam)"
        CliArgs = @("-dx11", "-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestLightingMood=0", "-RanTestWeather=0", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = { param($Lines, $A, $S9, $P, $PngPath, $PC) return (Test-ZeroDebugClutter $Lines $false) }
    },

    # --- Group C: Dual-RHI Lookdev & 1080p High PerfBench ---
    @{
        Id = "DX11_Graphics_School01_Day"; Group = "DX11_Lookdev"; Title = "DX11 Lookdev L_RanSchool01 Day + [Step9GraphicsAudit]"
        PreRun = { Set-IniV450Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 }
        CliArgs = @("-dx11", "-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestLightingMood=0", "-RanTestGraphics", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $S9, $P, $PngPath, $PC)
            $E = @()
            if (-not ($Lines | Where-Object { $_ -match '\[Step9GraphicsAudit\].*RHI=DX11' })) { $E += "Expected RHI=DX11 in [Step9GraphicsAudit]" }
            if (-not ($Lines | Where-Object { $_ -match '\[Step9GraphicsAudit\].*LumenGI=0' })) { $E += "Expected LumenGI=0 on DX11" }
            if (-not ($Lines | Where-Object { $_ -match '\[Step9GraphicsAudit\] Verify .*CVarsOK=1 ExemptionsOK=1' })) { $E += "Expected [Step9GraphicsAudit] Verify CVarsOK=1 ExemptionsOK=1" }
            return $E
        }
    },
    @{
        Id = "DX11_Graphics_Market_Day"; Group = "DX11_Lookdev"; Title = "DX11 Lookdev L_RanMarket Day + [Step9GraphicsAudit]"
        CliArgs = @("-dx11", "-RanTestMarket", "-RanTestLightingMood=0", "-RanTestGraphics", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $S9, $P, $PngPath, $PC)
            $E = @()
            if (-not ($Lines | Where-Object { $_ -match '\[Step9GraphicsAudit\].*RHI=DX11' })) { $E += "Expected RHI=DX11 in [Step9GraphicsAudit]" }
            if (-not ($Lines | Where-Object { $_ -match '\[Step9GraphicsAudit\].*LumenGI=0' })) { $E += "Expected LumenGI=0 on DX11" }
            if (-not ($Lines | Where-Object { $_ -match '\[Step9GraphicsAudit\] Verify .*CVarsOK=1 ExemptionsOK=1' })) { $E += "Expected [Step9GraphicsAudit] Verify CVarsOK=1 ExemptionsOK=1" }
            if ($A["MapStem"] -ne "mrm_tradezone_new") { $E += "Expected MapStem=mrm_tradezone_new, got '$($A['MapStem'])'" }
            $Luma = Get-PngPlazaLuma $PngPath
            if (-not $Luma.Valid -or $Luma.PlazaFloorLuma -lt 35.0) {
                $E += "Unexpected dark DX11 Market plaza floor: PlazaFloorLuma=$($Luma.PlazaFloorLuma)"
            }
            return $E
        }
    },
    @{
        Id = "DX11_PerfBench_High_1080p"; Group = "DX11_Lookdev"; Title = "DX11 1080p High PerfBench (>= 60 FPS)"
        ExpectShot = $false; SamplePerf = $true
        PreRun = { Set-IniV450Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 -VSync $false }
        CliArgs = @("-dx11", "-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestPerfBench", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed", "-NoVSync")
        Validate = {
            param($Lines, $A, $S9, $P, $PngPath, $PC)
            $E = @()
            if (-not $P.ContainsKey("FPS")) { $E += "Missing [PerfBench] telemetry" }
            elseif ((Get-AuditScalar $P @("FPS") 0) -lt 60.0) { $E += "Expected >= 60 FPS @ 1080p High DX11, got $($P['FPS'])" }
            return $E
        }
    },
    @{
        Id = "DX12_Graphics_School01_Day"; Group = "DX12_DualRHI"; Title = "DX12 Dual-RHI L_RanSchool01 Day + [Step9GraphicsAudit]"
        PreRun = { Set-IniV450Profile -TargetIniPath $IniPath -GraphicsRHI "DX12" -QualityPreset 2 }
        CliArgs = @("-dx12", "-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestLightingMood=0", "-RanTestGraphics", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $S9, $P, $PngPath, $PC)
            $E = @()
            if (-not ($Lines | Where-Object { $_ -match '\[Step9GraphicsAudit\].*RHI=DX12' })) { $E += "Expected RHI=DX12 in [Step9GraphicsAudit]" }
            if (-not ($Lines | Where-Object { $_ -match '\[Step9GraphicsAudit\] Verify .*CVarsOK=1 ExemptionsOK=1' })) { $E += "Expected [Step9GraphicsAudit] Verify CVarsOK=1 ExemptionsOK=1" }
            return $E
        }
    },
    @{
        Id = "DX12_Graphics_Market_Day"; Group = "DX12_DualRHI"; Title = "DX12 Dual-RHI L_RanMarket Day + [Step9GraphicsAudit]"
        CliArgs = @("-dx12", "-RanTestMarket", "-RanTestLightingMood=0", "-RanTestGraphics", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $S9, $P, $PngPath, $PC)
            $E = @()
            if (-not ($Lines | Where-Object { $_ -match '\[Step9GraphicsAudit\].*RHI=DX12' })) { $E += "Expected RHI=DX12 in [Step9GraphicsAudit]" }
            if (-not ($Lines | Where-Object { $_ -match '\[Step9GraphicsAudit\] Verify .*CVarsOK=1 ExemptionsOK=1' })) { $E += "Expected [Step9GraphicsAudit] Verify CVarsOK=1 ExemptionsOK=1" }
            if ($A["MapStem"] -ne "mrm_tradezone_new") { $E += "Expected MapStem=mrm_tradezone_new, got '$($A['MapStem'])'" }
            $Luma = Get-PngPlazaLuma $PngPath
            if (-not $Luma.Valid) {
                $E += "Missing/unreadable DX12 Market PNG for luma check: $PngPath"
            } elseif ($Luma.PlazaFloorLuma -lt 35.0) {
                $E += "Pitch-black DX12 Market plaza floor detected: PlazaFloorLuma=$($Luma.PlazaFloorLuma) AvgMidLuma=$($Luma.AvgMidLuma) (expected >= 35.0)"
            } else {
                Write-Host "  [VisualLuma] DX12_Market_Day PlazaFloorLuma=$($Luma.PlazaFloorLuma) AvgMidLuma=$($Luma.AvgMidLuma) (OK)"
            }
            return $E
        }
    }
)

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
    Set-IniV450Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 -VSync $false

    foreach ($Sc in $Scenarios) {
        $Res = Invoke-V450Scenario -Scenario $Sc
        $null = $Results.Add($Res)
        if ($StopOnFailure -and -not $Res.Passed) {
            Write-Warning "Stopping early due to -StopOnFailure."
            break
        }
    }

    # --- Group D: Live 2-Account Functional QA (-dx11 -RanTestStep10, jv111 host + jv222 guest, >= 68s cooldown) ---
    $RunStep10 = (-not $EffectiveSkipLive) -and ((-not $FilterScenarios) -or ($FilterScenarios.Count -eq 0) -or ($FilterScenarios -match 'Step10|Live'))
    if ($RunStep10) {
        Write-Host ""
        Write-Host "=== [Live_Step10_2Account_QA] Dual-Account Live QA (-dx11 jv111 host + jv222 guest) ===" -ForegroundColor Cyan
        Wait-AccountCooldown -AccountId "jv111" -MinSpacingSec 68
        Wait-AccountCooldown -AccountId "jv222" -MinSpacingSec 68

        Stop-LingeringUezest
        Clear-AuditAndRuntimeLogs
        Set-IniV450Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 -VSync $false

        $Sw10 = [System.Diagnostics.Stopwatch]::StartNew()
        $HostArgs = "-dx11 -RanAutoTest -RanUser=jv111 -RanPass=123456 -RanTestCharIdx=$HostCharIdx -RanTestStep10 -RanQaRole=host -RanTestLevelEffects -RanTestSfx -RanTestRanks -RanMuteAudio -ResX=1280 -ResY=720 -Windowed"
        $GuestArgs = "-dx11 -RanAutoTest -RanUser=jv222 -RanPass=123456 -RanTestCharIdx=$GuestCharIdx -RanTestStep10 -RanQaRole=guest -RanTestLevelEffects -RanTestSfx -RanTestRanks -RanMuteAudio -ResX=1280 -ResY=720 -Windowed"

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
                    Write-Host "[Step10] CoLocated=False (Host Map=($HMap) Pos=($HPos) Remote=$HRemote, Guest Map=($GMap) Pos=($GPos) Remote=$GRemote); running per-client combat/skill/NPC/UI/PhaseC checks." -ForegroundColor Yellow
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
            if (-not ($S10Lines | Where-Object { $_ -match 'CMD_OK UI_SHOW Role=guest Panel=inventory' })) {
                $Step10Failures.Add("Guest failed UI_SHOW inventory")
            }
            if (-not ($S10Lines | Where-Object { $_ -match 'CMD_OK USE_SKILL Role=guest' })) {
                $Step10Failures.Add("Guest failed USE_SKILL 0")
            }

            # Verify Phase C live telemetry (map .egp effects spawned, expanded SFX, rank/MMR fields)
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
        foreach ($L in ($S10Lines | Where-Object { $_ -match 'DRIVER_READY|CMD_OK|CMD_ERR|\[PhaseC\]' })) { Write-Host "  $L" }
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
            MemStats = $null
        })
    }

    # --- Cross-Run DX11 vs DX12 Dual-RHI Comparison Checks ---
    $Dx11Eff = $Results | Where-Object { $_.Id -eq "DX11_LevelEff_School01" -and -not $_.Skipped } | Select-Object -First 1
    $Dx12Eff = $Results | Where-Object { $_.Id -eq "DX12_LevelEff_School01" -and -not $_.Skipped } | Select-Object -First 1
    if ($Dx11Eff -and $Dx12Eff) {
        $EffDualOk = $Dx11Eff.Passed -and $Dx12Eff.Passed -and ($Dx11Eff.ScreenshotBytes -ge 10240) -and ($Dx12Eff.ScreenshotBytes -ge 10240)
        $CrossChecks.Add([pscustomobject]@{
            Name = "DualRHI_DX11_And_DX12_LevelEffects_School01"
            Passed = $EffDualOk
            Detail = "DX11=$($Dx11Eff.Passed) ($($Dx11Eff.ScreenshotBytes)B) | DX12=$($Dx12Eff.Passed) ($($Dx12Eff.ScreenshotBytes)B)"
        })
    }

    $Dx11School = $Results | Where-Object { $_.Id -eq "DX11_Graphics_School01_Day" -and -not $_.Skipped } | Select-Object -First 1
    $Dx12School = $Results | Where-Object { $_.Id -eq "DX12_Graphics_School01_Day" -and -not $_.Skipped } | Select-Object -First 1
    if ($Dx11School -and $Dx12School) {
        $DualOk = $Dx11School.Passed -and $Dx12School.Passed -and ($Dx11School.ScreenshotBytes -ge 10240) -and ($Dx12School.ScreenshotBytes -ge 10240)
        $CrossChecks.Add([pscustomobject]@{
            Name = "DualRHI_DX11_And_DX12_School01_Parity"
            Passed = $DualOk
            Detail = "DX11=$($Dx11School.Passed) ($($Dx11School.ScreenshotBytes)B) | DX12=$($Dx12School.Passed) ($($Dx12School.ScreenshotBytes)B)"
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
    Version = "4.5.0"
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
$Md.Add("# UEZEST v4.5.0 Win64 Shipping Verification Report")
$Md.Add("")
$Md.Add("- **Timestamp (UTC):** $($Summary.TimestampUtc)")
$Md.Add("- **Executable:** ``$ExePath``")
$Md.Add("- **Overall Result:** **$(if ($OverallPass) { 'PASS' } else { 'FAIL' })** ($PassedCount / $Total scenarios passed, $FailedPre gate failures, $FailedCross cross-run failures)")
$Md.Add("")
$Md.Add("## Static & Manifest Gates")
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
Write-Host "UEZEST v4.5.0 Verification Summary: $(if ($OverallPass) { 'PASS' } else { 'FAIL' }) ($PassedCount/$Total passed, GateFail=$FailedPre, CrossFail=$FailedCross)" -ForegroundColor $(if ($OverallPass) { 'Green' } else { 'Red' })
Write-Host "Report JSON: $JsonPath"
Write-Host "Report MD  : $MdPath"
Write-Host "Screenshots: $ShotsDir"
Write-Host "============================================================"

if (-not $OverallPass) { exit 1 }
exit 0
