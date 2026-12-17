<#
.SYNOPSIS
    UEZEST v4.7.0 (Phase E — Skill .egp VFX, EffectChar Skin/Grade FX,
    Animation.rcc StrikeFrame & Sound Triggers, 826-WAV SFX Bank,
    EXP% Sync, Set Option Tooltips, Bus/Taxi Transport UI & Dual-RHI QA)
    Win64 Shipping Verification Suite.

.DESCRIPTION
    Executes automated black-box verification against Packaged Win64 Shipping
    (Packaged_Shipping\Windows\UEZEST\Binaries\Win64\UEZEST-Win64-Shipping.exe):
      1. Static, Sync, Win32-Free, Pak/IoStore & Launcher Delta-Patch Preflight:
         - Tools\sync_client_data.py --check --key-dir "D:\Juver2010\Source\_Private\KeyRotation20261101"
           (4.7.0.83.1051, 29/29 TSVs)
         - Validate all 6 new Phase E TSVs (SkillEffectsRegistry, EffectCharRegistry,
           AnimCfgRegistry, ExpTable, SetOptionRegistry, TransportRegistry)
           + AudioRegistry.tsv (>= 1628 rows / 826 disk wavs)
           + CrowChfMap.tsv 5th col SkeletonStem (1328 rows)
         - UEZEST-Launcher.ps1 -NoGui -CheckOnly (v4.7.0, default DX11 + DX12 toggle)
         - Win32-free scan on Plugins\RanNetBridge\Source\RanNetBridge\**
           (0 <windows.h>, WinHttp, WinSock, bcrypt.h, AllowWindowsPlatformTypes)
         - UEZEST-Windows.pak (UEZEST_PCD3D_SM5.stable.upipelinecache >= 72,396 B, 29/29 RanData/*.tsv)
           & UEZEST-Windows.utoc (newly imported T_Eff_* >= 885 and SFX_* >= 826 cooked/staged)
         - Offline local HTTP delta-patch test (Missing=1, Mismatch=1 -> -ApplyPatch -> 0 pending, SHA-256 verified)
      2. Offline Dual-RHI (-dx11 and -dx12) Scenarios (with real PNG screenshot verification):
         - DX11_PhaseE_Audit (-dx11 -RanTestPhaseE)
         - DX12_PhaseE_Audit (-dx12 -RanTestPhaseE)
         - DX11_PhaseE_Bus_Window (-dx11 -RanTestPhaseE -RanTestPhaseEWindow=bus)
         - DX11_PhaseE_Taxi_Window (-dx11 -RanTestPhaseE -RanTestPhaseEWindow=taxi)
         - DX11_PhaseE_SetOption_Tooltip (-dx11 -RanTestPhaseE -RanTestPhaseEWindow=tooltip)
         - DX11_CleanHUD_School01_Day (zero debug clutter, zero [PhaseC]/[PhaseD]/[PhaseE] spam)
         - DX11_Graphics_School01_{Low,Med,High,Epic}, DX12_Graphics_School01_High
         - DX11_Graphics_Market_High, DX12_Graphics_Market_High (PlazaFloorLuma >= 35.0)
         - DX11_PerfBench_1080p_High (>= 60 FPS)
         - DX11_MapSweep_74 (74/74 maps, FallbackCount=0)
      3. Live 2-Account QA (-dx11 -RanTestStep10 -RanTestPhaseE, jv111 host + jv222 guest, >= 68s cooldown):
         - Existing Step10 checks PLUS PHASEE_AUDIT / SET_OPTION_AUDIT / BUS_OPEN / TAXI_OPEN checks
           and zero Fatal/Ensure errors.

    Saves screenshots, logs, report.json, and report.md under Saved\Verify_v470\ (or -OutputDir).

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
    $OutputDir = Join-Path $ProjectRoot "Saved\Verify_v470"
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
$KeyDir = "D:\Juver2010\Source\_Private\KeyRotation20261101"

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

function Set-IniV470Profile {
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
        "RanPhaseCAudit.txt", "RanPhaseDAudit.txt", "RanPhaseEAudit.txt", "RanMapSweep.txt",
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

function Test-ZeroDebugClutter(
    [string[]]$Lines,
    [bool]$AllowPhaseCAuditFile = $false,
    [bool]$AllowPhaseDAuditFile = $false,
    [bool]$AllowPhaseEAuditFile = $false
) {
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
        if ($AllowPhaseEAuditFile -and ($L -match '^\[(RanPhaseEAudit\.txt|UEZEST\.log)\].*\[PhaseE\]')) {
            continue
        }
        if ((-not $AllowPhaseEAuditFile) -and ($L -match '\[PhaseE\]')) {
            $Errs.Add("Unexpected [PhaseE] telemetry without -RanTestPhaseE flag: $L")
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

function Invoke-V470Scenario {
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
            Failures = @(); AuditMap = @{}; Step9Map = @{}; PerfMap = @{}; PhaseCMap = @{}; PhaseDMap = @{}; PhaseEMap = @{}; SweepMap = @{}; MemStats = $null
        }
    }
    if ($SkipDx12 -and $IsDx12) {
        Write-Host "[SKIP] $Id (-SkipDx12 enabled)" -ForegroundColor Yellow
        return [pscustomobject]@{
            Id = $Id; Group = $Scenario.Group; Title = $Scenario.Title; Skipped = $true
            Passed = $true; ExitCode = 0; TimedOut = $false; DurationSec = 0
            ScreenshotPath = ""; ScreenshotBytes = 0; LogPath = ""; SummaryLine = "SKIPPED (-SkipDx12)"
            Failures = @(); AuditMap = @{}; Step9Map = @{}; PerfMap = @{}; PhaseCMap = @{}; PhaseDMap = @{}; PhaseEMap = @{}; SweepMap = @{}; MemStats = $null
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
    $PhaseEMap = @{}
    $PhaseELines = New-Object System.Collections.Generic.List[string]
    foreach ($L in $AuditLines) {
        if ($L -match '\[PhaseE\]\s+([A-Za-z0-9_]+)\b') {
            $SubKey = $Matches[1]
            $Tag = "[PhaseE] " + $SubKey
            $ParsedE = Parse-KvFromLine $L $Tag
            if ($ParsedE) {
                $PhaseEMap[$SubKey] = $ParsedE
                $PhaseELines.Add($L)
            }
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
        $CustomErrs = & $Scenario.Validate $AuditLines $Style3Map $Step9Map $PerfMap $ShotPath $PhaseCMap $PhaseDMap $SweepMap $PhaseEMap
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
    foreach ($ELine in $PhaseELines)   { Write-Host "  $ELine" }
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
    } elseif ($PhaseELines.Count -gt 0) {
        ($PhaseELines -join " | ")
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
        PhaseEMap = $PhaseEMap
        SweepMap = $SweepMap
        MemStats = [pscustomobject]@{ WorkingSetMB = $MaxWs; PrivateMemMB = $MaxPriv; DedicatedVRAM_MB = $MaxDedVram }
    }
}

# ---------------------------------------------------------------------------
# Gate 1: Static, Sync, Win32-Free, Pak/IoStore & Launcher Delta-Patch Checks
# ---------------------------------------------------------------------------

if (-not (Test-Path -LiteralPath $ExePath)) {
    throw "Packaged Win64 Shipping executable not found: $ExePath"
}

Ensure-Directory $OutputDir
Ensure-Directory $ShotsDir
Ensure-Directory $ScenarioLogsDir
Ensure-Directory $TempDir

$PreflightChecks = New-Object System.Collections.Generic.List[object]

# 1.1 sync_client_data.py --check --key-dir ... (4.7.0.83.1051, 29/29 TSVs)
Write-Host "=== [Gate 1.1] Client Data Sync Check (4.7.0.83.1051, 29/29 TSVs) ===" -ForegroundColor Cyan
$SyncOut = & $Ue5Python (Join-Path $ProjectRoot "Tools\sync_client_data.py") --check --key-dir $KeyDir 2>&1
$SyncExit = $LASTEXITCODE
$SyncJoined = ($SyncOut -join " | ")
Write-Host ($SyncOut -join "`n")
$SyncHasVer = ($SyncJoined -match '4\.7\.0\.83\.1051') -or (($SyncJoined -match 'PatchVer=83') -and ($SyncJoined -match 'GameVer=1051'))
$SyncHas29 = ($SyncJoined -match '29/29') -or ($SyncJoined -match '29\s+TSV')
$SyncPass = ($SyncExit -eq 0) -and $SyncHasVer -and $SyncHas29
$PreflightChecks.Add([pscustomobject]@{
    Name = "ClientDataSync_Check_v470"
    Passed = $SyncPass
    Detail = "Exit=$SyncExit | VerOK=$SyncHasVer | Tsv29OK=$SyncHas29 | $SyncJoined"
})

# 1.1b Phase E TSV Integrity: 6 new TSVs + AudioRegistry.tsv (>=1628 rows / 826 disk wavs) + CrowChfMap.tsv SkeletonStem (1328 rows)
Write-Host ""
Write-Host "=== [Gate 1.1b] Phase E TSV Integrity (6 New TSVs, AudioRegistry, CrowChfMap SkeletonStem) ===" -ForegroundColor Cyan
$TsvErrs = New-Object System.Collections.Generic.List[string]
$RanDataDir = Join-Path $ProjectRoot "Content\RanData"

function Test-TsvFile {
    param(
        [string]$FileName,
        [int]$MinDataRows,
        [int]$ExactCols = -1,
        [int]$MinCols = 1,
        [string[]]$ExpectedHeaderCols = @()
    )
    $Path = Join-Path $RanDataDir $FileName
    if (-not (Test-Path -LiteralPath $Path)) {
        $TsvErrs.Add("Missing $FileName")
        return @{ Lines = @(); DataRows = 0 }
    }
    $RawLines = @([System.IO.File]::ReadAllLines($Path, [System.Text.Encoding]::UTF8) | Where-Object { $_ -ne "" })
    if ($RawLines.Count -lt 1) {
        $TsvErrs.Add("$FileName is empty")
        return @{ Lines = @(); DataRows = 0 }
    }
    $HdrCols = $RawLines[0] -split "`t", -1
    if ($ExpectedHeaderCols.Count -gt 0) {
        for ($h = 0; $h -lt $ExpectedHeaderCols.Count; $h++) {
            if ($h -ge $HdrCols.Length -or $HdrCols[$h].Trim() -ne $ExpectedHeaderCols[$h]) {
                $TsvErrs.Add("$FileName header col[$h] expected '$($ExpectedHeaderCols[$h])', got '$(if ($h -lt $HdrCols.Length) { $HdrCols[$h] } else { '<missing>' })'")
            }
        }
    }
    $BadCols = 0; $CtrlChars = 0
    for ($i = 1; $i -lt $RawLines.Count; $i++) {
        $L = $RawLines[$i]
        if ($L -match '[\x00-\x08\x0A-\x1F]') { $CtrlChars++ }
        $Cols = $L -split "`t", -1
        if ($ExactCols -gt 0 -and $Cols.Length -ne $ExactCols) { $BadCols++ }
        elseif ($Cols.Length -lt $MinCols) { $BadCols++ }
    }
    $DataRows = [math]::Max(0, $RawLines.Count - 1)
    if ($DataRows -lt $MinDataRows) { $TsvErrs.Add("$FileName rows=$DataRows (< $MinDataRows)") }
    if ($BadCols -gt 0) { $TsvErrs.Add("$FileName has $BadCols malformed rows") }
    if ($CtrlChars -gt 0) { $TsvErrs.Add("$FileName has $CtrlChars rows with control chars < 0x20") }
    return @{ Lines = $RawLines; DataRows = $DataRows }
}

$SkFxTsv = Test-TsvFile -FileName "SkillEffectsRegistry.tsv" -MinDataRows 800 -ExactCols 35 -ExpectedHeaderCols @("MainID","SubID","AnimMain","AnimSub","Delay4Damage")
$EffCharTsv = Test-TsvFile -FileName "EffectCharRegistry.tsv" -MinDataRows 492 -ExactCols 11 -ExpectedHeaderCols @("FileName","IsArray","PieceType","LayerIdx","EffTypeID","EffTypeName","EgpRef","TextureStem","ColorRGBA","Intensity","Flags")
$EffCharStems = New-Object 'System.Collections.Generic.HashSet[string]' ([System.StringComparer]::OrdinalIgnoreCase)
for ($i = 1; $i -lt $EffCharTsv.Lines.Count; $i++) {
    $C = $EffCharTsv.Lines[$i] -split "`t", -1
    if ($C.Length -ge 1 -and -not [string]::IsNullOrWhiteSpace($C[0])) { $null = $EffCharStems.Add($C[0].Trim()) }
}
if ($EffCharStems.Count -lt 243) { $TsvErrs.Add("EffectCharRegistry.tsv unique stems=$($EffCharStems.Count) (< 243)") }

$AnimCfgTsv = Test-TsvFile -FileName "AnimCfgRegistry.tsv" -MinDataRows 7392 -ExactCols 10 -ExpectedHeaderCols @("CfgStem","SkeletonStem","MainType","SubType","Flag","UnitTime","STime","ETime","StrikeEvents","SoundEvents")
$StrikeRows = 0; $SoundTrigRows = 0
for ($i = 1; $i -lt $AnimCfgTsv.Lines.Count; $i++) {
    $C = $AnimCfgTsv.Lines[$i] -split "`t", -1
    if ($C.Length -ge 10) {
        if (-not [string]::IsNullOrWhiteSpace($C[8])) { $StrikeRows++ }
        if (-not [string]::IsNullOrWhiteSpace($C[9])) { $SoundTrigRows++ }
    }
}
if ($StrikeRows -lt 2500) { $TsvErrs.Add("AnimCfgRegistry.tsv strike rows=$StrikeRows (< 2500)") }
if ($SoundTrigRows -lt 1800) { $TsvErrs.Add("AnimCfgRegistry.tsv sound trigger rows=$SoundTrigRows (< 1800)") }

$ExpTsv = Test-TsvFile -FileName "ExpTable.tsv" -MinDataRows 300 -ExactCols 4 -ExpectedHeaderCols @("Level","ExpMax","ExpMax2nd","ExpPcBase")
$SetOptTsv = Test-TsvFile -FileName "SetOptionRegistry.tsv" -MinDataRows 1 -ExactCols 6 -ExpectedHeaderCols @("SetID","SetName","PartsMask","PartsLabels","StagesSpec","GenSources")

$TransTsv = Test-TsvFile -FileName "TransportRegistry.tsv" -MinDataRows 119 -ExactCols 16 -ExpectedHeaderCols @("Kind","SourceFile","LinkID","TaxiMapIdx","TaxiStopIdx","MapMain","MapSub")
$BusRows = 0; $TaxiRows = 0
for ($i = 1; $i -lt $TransTsv.Lines.Count; $i++) {
    $C = $TransTsv.Lines[$i] -split "`t", -1
    if ($C[0] -eq "BUS") { $BusRows++ }
    elseif ($C[0] -eq "TAXI") { $TaxiRows++ }
}
if ($BusRows -lt 70) { $TsvErrs.Add("TransportRegistry.tsv BUS rows=$BusRows (< 70)") }
if ($TaxiRows -lt 42) { $TsvErrs.Add("TransportRegistry.tsv TAXI rows=$TaxiRows (< 42)") }

$AudioTsv = Test-TsvFile -FileName "AudioRegistry.tsv" -MinDataRows 1628 -MinCols 4 -ExpectedHeaderCols @("LogicalKey","Category","AssetPath","SourceFile")
$DiskWavs = New-Object 'System.Collections.Generic.HashSet[string]' ([System.StringComparer]::OrdinalIgnoreCase)
$AudioKeys = New-Object 'System.Collections.Generic.HashSet[string]' ([System.StringComparer]::OrdinalIgnoreCase)
for ($i = 1; $i -lt $AudioTsv.Lines.Count; $i++) {
    $C = $AudioTsv.Lines[$i] -split "`t", -1
    if ($C.Length -ge 4) {
        $null = $AudioKeys.Add($C[0].Trim())
        $Src = $C[3].Trim().ToLowerInvariant()
        if ($Src.StartsWith("sounds/sfx/") -and $Src.EndsWith(".wav")) {
            $null = $DiskWavs.Add($Src)
        }
    }
}
if ($DiskWavs.Count -lt 826) { $TsvErrs.Add("AudioRegistry.tsv unique sounds/sfx/*.wav=$($DiskWavs.Count) (< 826)") }
foreach ($LegKey in @("SFX_Ran_Click","SFX_Ran_Sword_Cast","SFX_Ran_Magic_Cast_01","SFX_Ran_LevelUp","SFX_Ran_Warp","SFX_Ran_Coin","SFX_Ran_Loot","SFX_Ran_Bow_Cast","SFX_Ran_Gun_Cast","SFX_Ran_Gun","SFX_Ran_Quest_Accept","BGM_intro")) {
    if (-not $AudioKeys.Contains($LegKey)) {
        $TsvErrs.Add("AudioRegistry.tsv missing legacy key '$LegKey'")
    }
}

$CrowChfTsv = Test-TsvFile -FileName "CrowChfMap.tsv" -MinDataRows 1328 -ExactCols 5 -ExpectedHeaderCols @("Key","ChfStem","AssetName","RiggedAssetPath","SkeletonStem")
$NonEmptySkel = 0
for ($i = 1; $i -lt $CrowChfTsv.Lines.Count; $i++) {
    $C = $CrowChfTsv.Lines[$i] -split "`t", -1
    if ($C.Length -ge 5 -and -not [string]::IsNullOrWhiteSpace($C[4])) { $NonEmptySkel++ }
}
if ($CrowChfTsv.DataRows -ne 1328) { $TsvErrs.Add("CrowChfMap.tsv rows=$($CrowChfTsv.DataRows) (expected 1328)") }
if ($NonEmptySkel -lt 1328) { $TsvErrs.Add("CrowChfMap.tsv non-empty SkeletonStem=$NonEmptySkel (< 1328)") }

$TsvPass = ($TsvErrs.Count -eq 0)
$TsvDetail = "SkillEffects=$($SkFxTsv.DataRows) EffectChar=$($EffCharTsv.DataRows)($($EffCharStems.Count)stems) AnimCfg=$($AnimCfgTsv.DataRows)(Strikes=$StrikeRows,Sounds=$SoundTrigRows) Exp=$($ExpTsv.DataRows) SetOpt=$($SetOptTsv.DataRows) Transport=$($TransTsv.DataRows)(BUS=$BusRows,TAXI=$TaxiRows) Audio=$($AudioTsv.DataRows)(Wavs=$($DiskWavs.Count)) CrowChf=$($CrowChfTsv.DataRows)(Skel=$NonEmptySkel)"
if (-not $TsvPass) { $TsvDetail += " | Errors: $($TsvErrs -join '; ')" }
Write-Host "PhaseETsvGate: Pass=$TsvPass | $TsvDetail"
$PreflightChecks.Add([pscustomobject]@{
    Name = "PhaseE_TsvIntegrity_All6New_Audio_CrowChf"
    Passed = $TsvPass
    Detail = $TsvDetail
})

# 1.2 UEZEST-Launcher.ps1 -NoGui -CheckOnly (v4.7.0)
Write-Host ""
Write-Host "=== [Gate 1.2] UEZEST-Launcher.ps1 (-NoGui -CheckOnly & DX11/DX12 Temp INI Toggle, v4.7.0) ===" -ForegroundColor Cyan
$LauncherPath = Join-Path $ProjectRoot "UEZEST-Launcher.ps1"
$TempLauncherIni = Join-Path $TempDir "LauncherRhiTest_GameUserSettings.ini"
if (Test-Path -LiteralPath $TempLauncherIni) { Remove-Item -LiteralPath $TempLauncherIni -Force -ErrorAction SilentlyContinue }

$LocalManifestPath = Join-Path $ProjectRoot "Release\patch_manifest.json"
$UseLocalManifest = $false
if (Test-Path -LiteralPath $LocalManifestPath) {
    try {
        $ManObj = (Get-Content -LiteralPath $LocalManifestPath -Raw -Encoding UTF8) | ConvertFrom-Json
        if ($ManObj -and [string]$ManObj.version -eq "4.7.0") {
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
$LauncherVerOk = ($LauncherCheckText -match 'UEZEST Launcher v4\.7\.0')
$LauncherRaw = Get-Content -LiteralPath $LauncherPath -Raw -Encoding UTF8
$UserAgentOk = ($LauncherRaw -match 'UEZEST-Launcher/4\.7\.0')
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
Write-Host "LauncherGate: Pass=$LauncherPass | CheckExit=$LauncherCheckExit (LocalManifest=$UseLocalManifest) | DefaultDX11=$DefaultRhiOk | Ver470=$LauncherVerOk | UA470=$UserAgentOk | DX12Saved=$Dx12PersistedInIni | DX12Reloaded=$Dx12ReloadedOk"
$PreflightChecks.Add([pscustomobject]@{
    Name = "Launcher_v470_CheckOnly_RHI_Persistence"
    Passed = $LauncherPass
    Detail = "CheckExit=$LauncherCheckExit LocalManifest=$UseLocalManifest DefaultDX11=$DefaultRhiOk Ver470=$LauncherVerOk UA470=$UserAgentOk DX12Saved=$Dx12PersistedInIni DX12Reloaded=$Dx12ReloadedOk | Toggle=$ToggleText"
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
    "Windows\UEZEST\Content\RanData\SkillEffectsRegistry.tsv",
    "Windows\UEZEST\Content\RanData\TransportRegistry.tsv"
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
        version = "4.7.0"
        patchVer = 83
        gameVer = 1051
        patchBaseUrl = $BaseHttpUrl
        totalFiles = $FileEntries.Count
        files = $FileEntries.ToArray()
    }
    $RelManifestObj = [ordered]@{
        version = "4.7.0"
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
    Name = "Launcher_v470_OfflineHttpDeltaPatch"
    Passed = $DeltaPass
    Detail = $DeltaDetail
})

# 1.3 Win32-free scan on Plugins/RanNetBridge/Source/RanNetBridge/**
Write-Host ""
Write-Host "=== [Gate 1.3] RanNetBridge Win32-Free Portability Scan ===" -ForegroundColor Cyan
$RanNetBridgeSrcDir = Join-Path $ProjectRoot "Plugins\RanNetBridge\Source\RanNetBridge"
$Win32Hits = @()
if (Test-Path -LiteralPath $RanNetBridgeSrcDir) {
    $SrcFiles = Get-ChildItem -LiteralPath $RanNetBridgeSrcDir -Recurse -File -Include *.h,*.cpp,*.cs
    $Win32Hits = @($SrcFiles | Select-String -Pattern '<windows\.h>|WinHttp|WinSock|bcrypt\.h|AllowWindowsPlatformTypes')
} else {
    $Win32Hits = @("Missing directory: $RanNetBridgeSrcDir")
}
$Win32Pass = ($Win32Hits.Count -eq 0)
$Win32Detail = if ($Win32Pass) {
    "0 Win32 API hits across RanNetBridge source files"
} else {
    "Hits=$($Win32Hits.Count): $(($Win32Hits | Select-Object -First 5 | ForEach-Object { $_.ToString() }) -join ' | ')"
}
Write-Host "Win32FreeGate: Pass=$Win32Pass | $Win32Detail"
$PreflightChecks.Add([pscustomobject]@{
    Name = "RanNetBridge_Win32Free_Scan"
    Passed = $Win32Pass
    Detail = $Win32Detail
})

# 1.4 Packaged Content, PSO Cache & Cooked IoStore Asset Verification
Write-Host ""
Write-Host "=== [Gate 1.4] Packaged Pak / IoStore / Staged RanData & Phase E Assets ===" -ForegroundColor Cyan
$PakPath = Join-Path $ProjectRoot "Packaged_Shipping\Windows\UEZEST\Content\Paks\UEZEST-Windows.pak"
$UtocPath = Join-Path $ProjectRoot "Packaged_Shipping\Windows\UEZEST\Content\Paks\UEZEST-Windows.utoc"
$StagedRanDataDir = Join-Path $ProjectRoot "Packaged_Shipping\Windows\UEZEST\Content\RanData"

$PsoOk = $false
$PsoBytes = 0
$RanDataOk = $false
$TsvCount = 0
$UtocChecks = @{}
$MissingPakParts = New-Object System.Collections.Generic.List[string]

$RequiredStagedTsvs = @(
    "SkillEffectsRegistry.tsv",
    "EffectCharRegistry.tsv",
    "AnimCfgRegistry.tsv",
    "ExpTable.tsv",
    "SetOptionRegistry.tsv",
    "TransportRegistry.tsv",
    "AudioRegistry.tsv",
    "CrowChfMap.tsv",
    "ItemCpsMap.tsv",
    "MapPropsRegistry.tsv",
    "MapEffectsRegistry.tsv",
    "EffectEgpRegistry.tsv",
    "RankRegistry.tsv"
)

if ((Test-Path -LiteralPath $UnrealPakExe) -and (Test-Path -LiteralPath $PakPath)) {
    $PakList = @(& $UnrealPakExe $PakPath -List 2>&1 | ForEach-Object { $_.ToString() })
    $PsoLines = @($PakList | Select-String -Pattern 'UEZEST_PCD3D_SM5\.stable\.upipelinecache' | ForEach-Object { $_.ToString().Trim() })
    if ($PsoLines.Count -gt 0 -and ($PsoLines[0] -match 'size:\s*(\d+)\s*bytes')) {
        $PsoBytes = [int64]$Matches[1]
        $PsoOk = ($PsoBytes -ge 72396)
    }
    if (-not $PsoOk) { $MissingPakParts.Add("UEZEST_PCD3D_SM5.stable.upipelinecache(>=72396B,got=$PsoBytes)") }

    $PakTsvNames = New-Object 'System.Collections.Generic.HashSet[string]' ([System.StringComparer]::OrdinalIgnoreCase)
    foreach ($Line in $PakList) {
        if ($Line -match 'RanData[/\\]([^/\\"\s]+\.tsv)') {
            $null = $PakTsvNames.Add($Matches[1])
        }
    }
    $StagedTsvs = @()
    if (Test-Path -LiteralPath $StagedRanDataDir) {
        $StagedTsvs = @(Get-ChildItem -LiteralPath $StagedRanDataDir -Filter "*.tsv" -File -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Name)
    }
    $TsvCount = [math]::Max($PakTsvNames.Count, $StagedTsvs.Count)
    $MissingReqTsvs = @()
    foreach ($ReqTsv in $RequiredStagedTsvs) {
        if (-not $PakTsvNames.Contains($ReqTsv) -and -not ($StagedTsvs -contains $ReqTsv)) {
            $MissingReqTsvs += $ReqTsv
        }
    }
    $RanDataOk = ($TsvCount -ge 29) -and ($MissingReqTsvs.Count -eq 0)
    if (-not $RanDataOk) {
        $MissingPakParts.Add("RanData/*.tsv(count=$TsvCount,min=29,missing=$($MissingReqTsvs -join ','))")
    }
} else {
    $MissingPakParts.Add("UnrealPak_or_PakMissing")
}

$UtocOk = $false
if ((Test-Path -LiteralPath $UnrealPakExe) -and (Test-Path -LiteralPath $UtocPath)) {
    $UtocList = @(& $UnrealPakExe $UtocPath -List 2>&1 | ForEach-Object { $_.ToString() })
    $RequiredAssetBuckets = [ordered]@{
        "T_Eff_Textures" = 'Content/RanEffects/LevelEditTex/T_Eff_'
        "AudioSFX_PhaseE"= 'Content/Audio/SFX/SFX_'
        "M_RanLevelEff"  = 'Content/RanEffects/M_RanLevelEff_'
        "NiagaraVFX"     = 'Content/RanEffects/Niagara/NS_Ran_'
        "MapProps"       = 'Content/RanMaps/Props/'
        "Gear"           = 'Content/RanChars/Gear/'
        "WeaponSkins"    = 'Content/RanChars/Weapons/Skins/'
        "Armor"          = 'Content/RanChars/Armor/'
        "ArmorFemale"    = 'Content/RanChars/ArmorFemale/'
        "Ranks"          = 'Content/RanUI/Ranks/'
        "PlayerV2"       = 'Content/RanChars/PlayerV2/'
        "CrowsRigged"    = 'Content/RanChars/CrowsRigged/'
        "NpcRigged"      = 'Content/RanChars/NpcRigged/'
    }
    $MinThresholds = @{
        "T_Eff_Textures"  = 885
        "AudioSFX_PhaseE" = 826
        "M_RanLevelEff"   = 2
        "NiagaraVFX"      = 10
        "MapProps"        = 50
        "Gear"            = 100
        "WeaponSkins"     = 50
        "Armor"           = 50
        "ArmorFemale"     = 50
        "Ranks"           = 10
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
    Name = "Pak_IoStore_RanData_PhaseE_Assets"
    Passed = $PakGatePass
    Detail = $PakDetail
})

# Backup GameUserSettings.ini
$IniExistedBefore = Test-Path -LiteralPath $IniPath
$IniBackupBytes = if (-not $SkipIniBackup -and $IniExistedBefore) { [System.IO.File]::ReadAllBytes($IniPath) } else { $null }

# ---------------------------------------------------------------------------
# Scenario Matrix (v4.7.0 Phase E)
# ---------------------------------------------------------------------------

$ValidatePhaseEAudit = {
    param($Lines, $A, $S9, $P, $PngPath, $PC, $PD, $SW, $PE)
    $E = @(Test-ZeroDebugClutter $Lines $false $false $true)
    if (-not $PE -or $PE.Count -eq 0) {
        $E += "Missing [PhaseE] audit telemetry lines"
        return $E
    }

    if (-not $PE.ContainsKey("Registries")) {
        $E += "Missing [PhaseE] Registries line"
    } else {
        $Reg = $PE["Registries"]
        if ((Get-AuditScalar $Reg @("SkillEffects") 0) -lt 800) { $E += "Expected SkillEffects >= 800 in $($Reg['_Raw'])" }
        if ((Get-AuditScalar $Reg @("EffectChar") 0) -lt 243) { $E += "Expected EffectChar >= 243 in $($Reg['_Raw'])" }
        if ((Get-AuditScalar $Reg @("AnimCfg") 0) -lt 7392) { $E += "Expected AnimCfg >= 7392 in $($Reg['_Raw'])" }
        if ((Get-AuditScalar $Reg @("Strikes") 0) -lt 2500) { $E += "Expected Strikes >= 2500 in $($Reg['_Raw'])" }
        if ((Get-AuditScalar $Reg @("SoundTrigs") 0) -lt 1800) { $E += "Expected SoundTrigs >= 1800 in $($Reg['_Raw'])" }
        if ((Get-AuditScalar $Reg @("ExpRows") 0) -lt 300) { $E += "Expected ExpRows >= 300 in $($Reg['_Raw'])" }
        if ((Get-AuditScalar $Reg @("SetOptions") 0) -lt 1) { $E += "Expected SetOptions >= 1 in $($Reg['_Raw'])" }
        if ((Get-AuditScalar $Reg @("Transport") 0) -lt 120) { $E += "Expected Transport >= 120 in $($Reg['_Raw'])" }
        if ((Get-AuditScalar $Reg @("Audio") 0) -lt 1628) { $E += "Expected Audio >= 1628 in $($Reg['_Raw'])" }
    }

    if (-not $PE.ContainsKey("SfxBank")) {
        $E += "Missing [PhaseE] SfxBank line"
    } else {
        $Sfx = $PE["SfxBank"]
        if ((Get-AuditScalar $Sfx @("Loaded") 0) -lt 826) { $E += "Expected SfxBank Loaded >= 826 in $($Sfx['_Raw'])" }
        if ((Get-AuditScalar $Sfx @("MissingCritical") -1) -ne 0) { $E += "Expected SfxBank MissingCritical=0 in $($Sfx['_Raw'])" }
    }

    if (-not $PE.ContainsKey("SkillVfx")) {
        $E += "Missing [PhaseE] SkillVfx line"
    } else {
        $Vfx = $PE["SkillVfx"]
        if ((Get-AuditScalar $Vfx @("EgpLayers") -1) -lt 0) { $E += "Invalid EgpLayers in $($Vfx['_Raw'])" }
    }

    if (-not $PE.ContainsKey("ExpSync")) {
        $E += "Missing [PhaseE] ExpSync line"
    } else {
        $Exp = $PE["ExpSync"]
        if ((Get-AuditScalar $Exp @("ExpMax") 0) -le 0) { $E += "Expected ExpMax > 0 in $($Exp['_Raw'])" }
        if ((Get-AuditScalar $Exp @("BarPct") -1) -lt 0.0) { $E += "Expected BarPct >= 0 in $($Exp['_Raw'])" }
    }

    if (-not $PE.ContainsKey("SetOption")) {
        $E += "Missing [PhaseE] SetOption line"
    } else {
        $Set = $PE["SetOption"]
        if ($Set["Name"] -eq "(missing)") { $E += "Expected SetOption Name resolved in $($Set['_Raw'])" }
        if ((Get-AuditScalar $Set @("Stages") 0) -lt 4) { $E += "Expected SetOption Stages >= 4 in $($Set['_Raw'])" }
        if ((Get-AuditScalar $Set @("TooltipLen") 0) -le 0) { $E += "Expected SetOption TooltipLen > 0 in $($Set['_Raw'])" }
    }

    if (-not $PE.ContainsKey("Transport")) {
        $E += "Missing [PhaseE] Transport line"
    } else {
        $Tr = $PE["Transport"]
        if ((Get-AuditScalar $Tr @("BusStops") 0) -le 0) { $E += "Expected BusStops > 0 in $($Tr['_Raw'])" }
        if ((Get-AuditScalar $Tr @("TaxiStops") 0) -lt 42) { $E += "Expected TaxiStops >= 42 in $($Tr['_Raw'])" }
        if ((Get-AuditScalar $Tr @("BasicCharge") 0) -ne 8000) { $E += "Expected BasicCharge=8000 in $($Tr['_Raw'])" }
    }

    return $E
}

$ValidateMapSweep74 = {
    param($Lines, $A, $S9, $P, $PngPath, $PC, $PD, $SW, $PE)
    $E = @(Test-ZeroDebugClutter $Lines $false $true $false)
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

$Scenarios = @(
    # --- Group A: Phase E Core Audits & Window Renders (DX11 + DX12) ---
    @{
        Id = "DX11_PhaseE_Audit"; Group = "PhaseE_Core"; Title = "DX11 Phase E Registries, SfxBank, SkillVfx, ExpSync, SetOption & Transport"
        PreRun = { Set-IniV470Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 }
        CliArgs = @("-dx11", "-RanTestPhaseE", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = $ValidatePhaseEAudit
    },
    @{
        Id = "DX12_PhaseE_Audit"; Group = "DX12_DualRHI"; Title = "DX12 Phase E Registries, SfxBank, SkillVfx, ExpSync, SetOption & Transport"
        PreRun = { Set-IniV470Profile -TargetIniPath $IniPath -GraphicsRHI "DX12" -QualityPreset 2 }
        CliArgs = @("-dx12", "-RanTestPhaseE", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = $ValidatePhaseEAudit
    },
    @{
        Id = "DX11_PhaseE_Bus_Window"; Group = "PhaseE_UI"; Title = "DX11 Phase E Bus Station Window Render (-RanTestPhaseEWindow=bus)"
        PreRun = { Set-IniV470Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 }
        CliArgs = @("-dx11", "-RanTestPhaseE", "-RanTestPhaseEWindow=bus", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = $ValidatePhaseEAudit
    },
    @{
        Id = "DX11_PhaseE_Taxi_Window"; Group = "PhaseE_UI"; Title = "DX11 Phase E Taxi Card Window Render (-RanTestPhaseEWindow=taxi)"
        PreRun = { Set-IniV470Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 }
        CliArgs = @("-dx11", "-RanTestPhaseE", "-RanTestPhaseEWindow=taxi", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = $ValidatePhaseEAudit
    },
    @{
        Id = "DX11_PhaseE_SetOption_Tooltip"; Group = "PhaseE_UI"; Title = "DX11 Phase E Set Option Tooltip & Inventory Render (-RanTestPhaseEWindow=tooltip)"
        PreRun = { Set-IniV470Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 }
        CliArgs = @("-dx11", "-RanTestPhaseE", "-RanTestPhaseEWindow=tooltip", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = $ValidatePhaseEAudit
    },

    # --- Group B: Clean HUD, PerfBench & 74/74 Map Sweep ---
    @{
        Id = "DX11_CleanHUD_School01_Day"; Group = "PhaseE_Core"; Title = "Clean Shipping -dx11 L_RanSchool01 Day (Zero Debug Clutter / Zero [PhaseC]/[PhaseD]/[PhaseE] Spam)"
        PreRun = { Set-IniV470Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 }
        CliArgs = @("-dx11", "-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestLightingMood=0", "-RanTestWeather=0", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = { param($Lines, $A, $S9, $P, $PngPath, $PC, $PD, $SW, $PE) return (Test-ZeroDebugClutter $Lines $false $false $false) }
    },
    @{
        Id = "DX11_PerfBench_1080p_High"; Group = "DX11_Lookdev"; Title = "DX11 1080p High PerfBench (>= 60 FPS)"
        ExpectShot = $false; SamplePerf = $true
        PreRun = { Set-IniV470Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 -VSync $false }
        CliArgs = @("-dx11", "-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestPerfBench", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed", "-NoVSync")
        Validate = {
            param($Lines, $A, $S9, $P, $PngPath, $PC, $PD, $SW, $PE)
            $E = @()
            if (-not $P.ContainsKey("FPS")) { $E += "Missing [PerfBench] telemetry" }
            elseif ((Get-AuditScalar $P @("FPS") 0) -lt 60.0) { $E += "Expected >= 60 FPS @ 1080p High DX11, got $($P['FPS'])" }
            return $E
        }
    },
    @{
        Id = "DX11_MapSweep_74"; Group = "PhaseE_MapSweep"; Title = "DX11 74/74 Full Map Sweep (-RanTestMapSweep -RanTestMapSweepAll)"
        ExpectShot = $false; Timeout = 120
        PollLogFile = "RanMapSweep.txt"; PollPattern = '\[RanMapSweep\] COMPLETE'
        PreRun = { Set-IniV470Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 }
        CliArgs = @("-dx11", "-RanTestStyle3", "-RanTestMapSweep", "-RanTestMapSweepAll", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = $ValidateMapSweep74
    }
)

# --- Group C: Graphics Scalability & Dual-RHI Market/School01 Checks ---
$PresetNames = @("Low", "Med", "High", "Epic")
foreach ($PresetIdx in 0..3) {
    $PName = $PresetNames[$PresetIdx]
    $CaptPreset = $PresetIdx
    $CaptPName = $PName
    $Scenarios += @{
        Id = "DX11_Graphics_School01_${PName}"
        Group = "DX11_Lookdev"
        Title = "DX11 L_RanSchool01 Quality=$PName ($PresetIdx) + [Step9GraphicsAudit]"
        PreRun = { Set-IniV470Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset $CaptPreset }.GetNewClosure()
        CliArgs = @("-dx11", "-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestLightingMood=0", "-RanTestGraphics", "-RanTestGraphicsPreset=$PresetIdx", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $S9, $P, $PngPath, $PC, $PD, $SW, $PE)
            $E = @()
            if (-not ($Lines | Where-Object { $_ -match "\[Step9GraphicsAudit\].*Preset=$CaptPName.*RHI=DX11" })) {
                $E += "Expected Preset=$CaptPName RHI=DX11 in [Step9GraphicsAudit]"
            }
            if (-not ($Lines | Where-Object { $_ -match '\[Step9GraphicsAudit\].*LumenGI=0' })) {
                $E += "Expected LumenGI=0 on DX11"
            }
            if (-not ($Lines | Where-Object { $_ -match '\[Step9GraphicsAudit\] Verify .*CVarsOK=1 ExemptionsOK=1' })) {
                $E += "Expected [Step9GraphicsAudit] Verify CVarsOK=1 ExemptionsOK=1"
            }
            return $E
        }.GetNewClosure()
    }
}

$Scenarios += @{
    Id = "DX12_Graphics_School01_High"
    Group = "DX12_DualRHI"
    Title = "DX12 L_RanSchool01 Quality=High (2) + [Step9GraphicsAudit]"
    PreRun = { Set-IniV470Profile -TargetIniPath $IniPath -GraphicsRHI "DX12" -QualityPreset 2 }
    CliArgs = @("-dx12", "-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestLightingMood=0", "-RanTestGraphics", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
    Validate = {
        param($Lines, $A, $S9, $P, $PngPath, $PC, $PD, $SW, $PE)
        $E = @()
        if (-not ($Lines | Where-Object { $_ -match '\[Step9GraphicsAudit\].*Preset=High.*RHI=DX12' })) {
            $E += "Expected Preset=High RHI=DX12 in [Step9GraphicsAudit]"
        }
        if (-not ($Lines | Where-Object { $_ -match '\[Step9GraphicsAudit\] Verify .*CVarsOK=1 ExemptionsOK=1' })) {
            $E += "Expected [Step9GraphicsAudit] Verify CVarsOK=1 ExemptionsOK=1"
        }
        return $E
    }
}

foreach ($MarketRhi in @(
    @{ Token = "DX11"; Flag = "-dx11"; Group = "DX11_Lookdev"; ExpectLumen = "0" },
    @{ Token = "DX12"; Flag = "-dx12"; Group = "DX12_DualRHI"; ExpectLumen = "" }
)) {
    $CaptRhi = $MarketRhi.Token
    $CaptFlag = $MarketRhi.Flag
    $CaptGroup = $MarketRhi.Group
    $ExpLumen = $MarketRhi.ExpectLumen
    $Scenarios += @{
        Id = "${CaptRhi}_Graphics_Market_High"
        Group = $CaptGroup
        Title = "$CaptRhi L_RanMarket Quality=High (2) + [Step9GraphicsAudit] + PlazaLuma"
        PreRun = { Set-IniV470Profile -TargetIniPath $IniPath -GraphicsRHI $CaptRhi -QualityPreset 2 }.GetNewClosure()
        CliArgs = @($CaptFlag, "-RanTestMarket", "-RanTestLightingMood=0", "-RanTestGraphics", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $S9, $P, $PngPath, $PC, $PD, $SW, $PE)
            $E = @()
            if (-not ($Lines | Where-Object { $_ -match "\[Step9GraphicsAudit\].*Preset=High.*RHI=$CaptRhi" })) {
                $E += "Expected Preset=High RHI=$CaptRhi in [Step9GraphicsAudit]"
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
                $E += "Dark $CaptRhi Market (High) plaza floor detected: PlazaFloorLuma=$($Luma.PlazaFloorLuma) AvgMidLuma=$($Luma.AvgMidLuma) (expected >= 35.0)"
            } else {
                Write-Host "  [VisualLuma] ${CaptRhi}_Market_High PlazaFloorLuma=$($Luma.PlazaFloorLuma) AvgMidLuma=$($Luma.AvgMidLuma) (OK)"
            }
            return $E
        }.GetNewClosure()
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
    Set-IniV470Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 -VSync $false

    foreach ($Sc in $Scenarios) {
        $Res = Invoke-V470Scenario -Scenario $Sc
        $null = $Results.Add($Res)
        if ($StopOnFailure -and -not $Res.Passed) {
            Write-Warning "Stopping early due to -StopOnFailure."
            break
        }
    }

    # --- Group D: Full 2-Account Live Functional QA (-dx11 -RanTestStep10 -RanTestPhaseE, jv111 host + jv222 guest, >= 68s cooldown) ---
    $RunStep10 = (-not $EffectiveSkipLive) -and ((-not $FilterScenarios) -or ($FilterScenarios.Count -eq 0) -or ($FilterScenarios -match 'Step10|Live'))
    if ($RunStep10) {
        Write-Host ""
        Write-Host "=== [Live_Step10_2Account_QA] Dual-Account Live QA (-dx11 -RanTestStep10 -RanTestPhaseE jv111 host + jv222 guest) ===" -ForegroundColor Cyan
        Wait-AccountCooldown -AccountId "jv111" -MinSpacingSec 68
        Wait-AccountCooldown -AccountId "jv222" -MinSpacingSec 68

        Stop-LingeringUezest
        Clear-AuditAndRuntimeLogs
        Set-IniV470Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 -VSync $false

        $Sw10 = [System.Diagnostics.Stopwatch]::StartNew()
        $HostArgs = "-dx11 -RanAutoTest -RanUser=jv111 -RanPass=123456 -RanTestCharIdx=$HostCharIdx -RanTestStep10 -RanTestPhaseE -RanQaRole=host -RanTestLevelEffects -RanTestMapProps -RanTestSfx -RanTestRanks -RanMuteAudio -ResX=1280 -ResY=720 -Windowed"
        $GuestArgs = "-dx11 -RanAutoTest -RanUser=jv222 -RanPass=123456 -RanTestCharIdx=$GuestCharIdx -RanTestStep10 -RanTestPhaseE -RanQaRole=guest -RanTestLevelEffects -RanTestMapProps -RanTestSfx -RanTestRanks -RanMuteAudio -ResX=1280 -ResY=720 -Windowed"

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
                    "UI_SHOW character", "UI_SHOW locker", "UI_SHOW bank", "UI_SHOW club", "CLOSE_PANELS",
                    "PHASEE_AUDIT", "SET_OPTION_AUDIT 1", "BUS_OPEN busstation.ini", "TAXI_OPEN", "CLOSE_PANELS"
                ), $Utf8NoBom)
                [System.IO.File]::WriteAllLines($GuestCmdPath, @(
                    "STATUS", "TARGET_MOB", "ATTACK_TARGET", "USE_SKILL 0",
                    "UI_SHOW inventory", "UI_SHOW party", "UI_SHOW pmarket", "UI_SHOW trade", "CLOSE_PANELS",
                    "PHASEE_AUDIT", "SET_OPTION_AUDIT 1", "CLOSE_PANELS"
                ), $Utf8NoBom)
                Start-Sleep -Seconds 6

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
                    Write-Host "[Step10] CoLocated=False (Host Map=($HMap) Pos=($HPos) Remote=$HRemote, Guest Map=($GMap) Pos=($GPos) Remote=$GRemote); running per-client combat/skill/NPC/UI/PhaseE checks." -ForegroundColor Yellow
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

            # Phase E Live QA command assertions
            foreach ($RoleName in @("host", "guest")) {
                $PhaseEAuthLine = $S10Lines | Where-Object { $_ -match "CMD_OK PHASEE_AUDIT Role=$RoleName\b" } | Select-Object -Last 1
                if (-not $PhaseEAuthLine) {
                    $Step10Failures.Add("Missing CMD_OK PHASEE_AUDIT Role=$RoleName")
                } else {
                    $PMap = Parse-KvFromLine $PhaseEAuthLine "CMD_OK PHASEE_AUDIT"
                    if ((Get-AuditScalar $PMap @("SkillFx") 0) -lt 800) { $Step10Failures.Add("$RoleName PHASEE_AUDIT SkillFx < 800: $PhaseEAuthLine") }
                    if ((Get-AuditScalar $PMap @("EffChar") 0) -lt 243) { $Step10Failures.Add("$RoleName PHASEE_AUDIT EffChar < 243: $PhaseEAuthLine") }
                    if ((Get-AuditScalar $PMap @("AnimCfg") 0) -lt 7392) { $Step10Failures.Add("$RoleName PHASEE_AUDIT AnimCfg < 7392: $PhaseEAuthLine") }
                    if ((Get-AuditScalar $PMap @("ExpRows") 0) -lt 300) { $Step10Failures.Add("$RoleName PHASEE_AUDIT ExpRows < 300: $PhaseEAuthLine") }
                    if ((Get-AuditScalar $PMap @("SetOpts") 0) -lt 1) { $Step10Failures.Add("$RoleName PHASEE_AUDIT SetOpts < 1: $PhaseEAuthLine") }
                    if ((Get-AuditScalar $PMap @("Trans") 0) -lt 120) { $Step10Failures.Add("$RoleName PHASEE_AUDIT Trans < 120: $PhaseEAuthLine") }
                    if ((Get-AuditScalar $PMap @("Audio") 0) -lt 1628) { $Step10Failures.Add("$RoleName PHASEE_AUDIT Audio < 1628: $PhaseEAuthLine") }
                    if ((Get-AuditScalar $PMap @("ExpMax") 0) -le 0) { $Step10Failures.Add("$RoleName PHASEE_AUDIT ExpMax <= 0: $PhaseEAuthLine") }
                    if ((Get-AuditScalar $PMap @("TooltipLen") 0) -le 0) { $Step10Failures.Add("$RoleName PHASEE_AUDIT TooltipLen <= 0: $PhaseEAuthLine") }
                    if ($RoleName -eq "host") { $CoverageNotes.Add("HostPhaseE=$PhaseEAuthLine") }
                }

                $SetOptLine = $S10Lines | Where-Object { $_ -match "CMD_OK SET_OPTION_AUDIT Role=$RoleName\b" } | Select-Object -Last 1
                if (-not $SetOptLine) {
                    $Step10Failures.Add("Missing CMD_OK SET_OPTION_AUDIT Role=$RoleName")
                } else {
                    $SMap = Parse-KvFromLine $SetOptLine "CMD_OK SET_OPTION_AUDIT"
                    if ((Get-AuditScalar $SMap @("Found") 0) -ne 1) { $Step10Failures.Add("$RoleName SET_OPTION_AUDIT Found != 1: $SetOptLine") }
                    if ((Get-AuditScalar $SMap @("Stages") 0) -lt 4) { $Step10Failures.Add("$RoleName SET_OPTION_AUDIT Stages < 4: $SetOptLine") }
                    if ((Get-AuditScalar $SMap @("TooltipLen") 0) -le 0) { $Step10Failures.Add("$RoleName SET_OPTION_AUDIT TooltipLen <= 0: $SetOptLine") }
                }
            }

            $BusLine = $S10Lines | Where-Object { $_ -match 'CMD_OK BUS_OPEN Role=host\b' } | Select-Object -Last 1
            if (-not $BusLine) {
                $Step10Failures.Add("Missing CMD_OK BUS_OPEN Role=host")
            } else {
                $BMap = Parse-KvFromLine $BusLine "CMD_OK BUS_OPEN"
                if ((Get-AuditScalar $BMap @("Stops") 0) -le 0) { $Step10Failures.Add("Host BUS_OPEN Stops <= 0: $BusLine") }
                $CoverageNotes.Add("HostBus=$BusLine")
            }

            $TaxiLine = $S10Lines | Where-Object { $_ -match 'CMD_OK TAXI_OPEN Role=host\b' } | Select-Object -Last 1
            if (-not $TaxiLine) {
                $Step10Failures.Add("Missing CMD_OK TAXI_OPEN Role=host")
            } else {
                $TMap = Parse-KvFromLine $TaxiLine "CMD_OK TAXI_OPEN"
                if ((Get-AuditScalar $TMap @("Stops") 0) -lt 42) { $Step10Failures.Add("Host TAXI_OPEN Stops < 42: $TaxiLine") }
                $CoverageNotes.Add("HostTaxi=$TaxiLine")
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
        foreach ($L in ($S10Lines | Where-Object { $_ -match 'DRIVER_READY|CMD_OK|CMD_ERR|\[PhaseC\]|\[PhaseD\]|\[PhaseE\]' })) { Write-Host "  $L" }
        foreach ($F in $Step10Failures) { Write-Host "  FAILURE: $F" -ForegroundColor Red }

        $null = $Results.Add([pscustomobject]@{
            Id = "Live_Step10_2Account_QA"
            Group = "Live_QA"
            Title = "2-Account Live QA (-dx11 -RanTestStep10 -RanTestPhaseE jv111 host + jv222 guest)"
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
            PhaseEMap = @{}
            SweepMap = @{}
            MemStats = $null
        })
    }

    # --- Cross-Run DX11 vs DX12 Dual-RHI & Phase E Matrix Checks ---
    $Dx11PhaseE = $Results | Where-Object { $_.Id -eq "DX11_PhaseE_Audit" -and -not $_.Skipped } | Select-Object -First 1
    $Dx12PhaseE = $Results | Where-Object { $_.Id -eq "DX12_PhaseE_Audit" -and -not $_.Skipped } | Select-Object -First 1
    if ($Dx11PhaseE -and $Dx12PhaseE) {
        $DualPhaseEOk = $Dx11PhaseE.Passed -and $Dx12PhaseE.Passed -and ($Dx11PhaseE.ScreenshotBytes -ge 10240) -and ($Dx12PhaseE.ScreenshotBytes -ge 10240)
        $CrossChecks.Add([pscustomobject]@{
            Name = "DualRHI_DX11_And_DX12_PhaseE_Audit"
            Passed = $DualPhaseEOk
            Detail = "DX11=$($Dx11PhaseE.Passed) ($($Dx11PhaseE.ScreenshotBytes)B) | DX12=$($Dx12PhaseE.Passed) ($($Dx12PhaseE.ScreenshotBytes)B)"
        })
    }

    $PhaseEUiWins = @($Results | Where-Object { $_.Id -in @("DX11_PhaseE_Bus_Window","DX11_PhaseE_Taxi_Window","DX11_PhaseE_SetOption_Tooltip") -and -not $_.Skipped })
    if ($PhaseEUiWins.Count -eq 3) {
        $UiOk = (@($PhaseEUiWins | Where-Object { -not $_.Passed -or $_.ScreenshotBytes -lt 10240 }).Count -eq 0)
        $CrossChecks.Add([pscustomobject]@{
            Name = "PhaseE_Bus_Taxi_SetOption_UI_Screenshots"
            Passed = $UiOk
            Detail = ($PhaseEUiWins | ForEach-Object { "$($_.Id)=$($_.Passed)($($_.ScreenshotBytes)B)" }) -join " | "
        })
    }

    $SchoolTiers = @($Results | Where-Object { $_.Id -match '^DX11_Graphics_School01_(Low|Med|High|Epic)$' -and -not $_.Skipped })
    if ($SchoolTiers.Count -eq 4) {
        $AllSchoolOk = (@($SchoolTiers | Where-Object { -not $_.Passed }).Count -eq 0)
        $CrossChecks.Add([pscustomobject]@{
            Name = "DX11_School01_Low_To_Epic_QualityMatrix"
            Passed = $AllSchoolOk
            Detail = "Count=$($SchoolTiers.Count) AllPassed=$AllSchoolOk"
        })
    }

    $MarketDual = @($Results | Where-Object { $_.Id -in @("DX11_Graphics_Market_High","DX12_Graphics_Market_High") -and -not $_.Skipped })
    if ($MarketDual.Count -eq 2) {
        $MarketOk = (@($MarketDual | Where-Object { -not $_.Passed -or $_.ScreenshotBytes -lt 10240 }).Count -eq 0)
        $CrossChecks.Add([pscustomobject]@{
            Name = "DualRHI_DX11_And_DX12_Market_High"
            Passed = $MarketOk
            Detail = ($MarketDual | ForEach-Object { "$($_.Id)=$($_.Passed)($($_.ScreenshotBytes)B)" }) -join " | "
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
    Version = "4.7.0"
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
$Md.Add("# UEZEST v4.7.0 Win64 Shipping Verification Report")
$Md.Add("")
$Md.Add("- **Timestamp (UTC):** $($Summary.TimestampUtc)")
$Md.Add("- **Executable:** ``$ExePath``")
$Md.Add("- **Overall Result:** **$(if ($OverallPass) { 'PASS' } else { 'FAIL' })** ($PassedCount / $Total scenarios passed, $FailedPre gate failures, $FailedCross cross-run failures)")
$Md.Add("")
$Md.Add("## Static, Sync, Win32-Free, Pak/IoStore & Delta-Patch Gates")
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
Write-Host "UEZEST v4.7.0 Verification Summary: $(if ($OverallPass) { 'PASS' } else { 'FAIL' }) ($PassedCount/$Total passed, GateFail=$FailedPre, CrossFail=$FailedCross)" -ForegroundColor $(if ($OverallPass) { 'Green' } else { 'Red' })
Write-Host "Report JSON: $JsonPath"
Write-Host "Report MD  : $MdPath"
Write-Host "Screenshots: $ShotsDir"
Write-Host "============================================================"

if (-not $OverallPass) { exit 1 }
exit 0
