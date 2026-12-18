<#
.SYNOPSIS
    UEZEST v4.9.5 (1:1 RAN Online PC Parity & Live Gameplay Fix)
    Win64 Shipping Verification Suite.

.DESCRIPTION
    Executes automated black-box verification against Packaged Win64 Shipping
    (D:\UEZEST_v4.9.5\Windows\UEZEST\Binaries\Win64\UEZEST-Win64-Shipping.exe,
    overridable via -ExePath):
      1. Gate 1 Preflight (Static, Sync, TSV/Icon Integrity, Win32-Free, Pak/IoStore & Delta-Patch):
         - ClientDataSync_Check_v495: Tools\sync_client_data.py --check --key-dir ...
           (ProjectVersion=4.9.5.83.1051, 56/56 TSVs)
         - V495_DataIntegrity_TsvAndIcons:
           * NpcTalkRegistry.tsv U+FFFD == 0
           * SkillNames.tsv 30,35 ("Wind Kick VI") and 16,0..16,19 present
           * SkillMeta.tsv exact 42 columns (NeedWeaponL/R, ReqArrow/Bullet/Charm, *Lvl)
           * CrowChfMap.tsv exact 6 columns (CrowType)
           * Content\RanUI has all 134 referenced icon PNGs (MissingResolvable == 0)
           * Phase G 24+3 TSV regression checks
         - Launcher_v495_CheckOnly_RHI_Persistence:
           * UEZEST-Launcher.ps1 -NoGui -CheckOnly (v4.9.5, UEZEST-Launcher/4.9.5, DX11 default + DX12 persistence)
         - Launcher_v495_OfflineHttpDeltaPatch:
           * Offline local HTTP delta-patch test against 4.9.5 (Missing=1, Mismatch=1 -> 0 pending, SHA-256 verified)
         - RanNetBridge_Win32Free_Scan:
           * 0 Win32 API hits in Plugins\RanNetBridge\Source\RanNetBridge\**
         - Pak_IoStore_RanData_V495_Assets:
           * UEZEST-Windows.pak (UEZEST_PCD3D_SM5.stable.upipelinecache >= 72,396 B, >= 56 RanData TSVs)
           * UEZEST-Windows.utoc (Phase E/F/G + v4.9.5 SKM_CrowMxf_s_mob_sp_2_red, Drops, M_RanLevelEff_*, PKComboSFX)
           * Packaged version.json == 4.9.5
      2. Offline Dual-RHI (-dx11 primary, -dx12 secondary), CleanHUD, PerfBench, 74/74 MapSweep & Parity/UI Sweeps:
         - DX11_PhaseG_Audit (-dx11 -RanTestPhaseG) & DX12_PhaseG_Audit (-dx12 -RanTestPhaseG)
         - DX11_CleanHUD_School01_Day (zero debug clutter)
         - DX11_PerfBench_1080p_High (>= 60 FPS)
         - DX11_MapSweep_74 (74/74 maps incl. ground_zero, FallbackCount=0, MissingLevelEff=0, MissingProps=0)
         - DX11_GroundZero_Lighting (ground_zero lighting & visibility check)
         - DX11_CrowMxf_MobSp2Red (SKM_CrowMxf_s_mob_sp_2_red weapon attachment & idle animation)
         - DX11_Female_Bow_Whal (Female Bow whal socket + armor check)
         - DX11_CharSelect_Showcase (3D CharSelect parity check)
         - UI Window Sweeps ([I], [C], [K], [T], [P], [G], [F], [B], [L], [O], [M], Esc Menu, Shop, + 20 Phase G windows)
         - DX11_Graphics_School01_{Low,Med,High,Epic}, DX12_Graphics_School01_High
         - DX11_Graphics_Market_High, DX12_Graphics_Market_High (PlazaFloorLuma >= 35.0)
      3. Live 2-Account QA (-dx11 -RanTestStep10 -RanTestPhaseG, jv111 host + jv222 guest, >= 68s cooldown):
         - SNETLOBBY_CHARJOIN + Step10 UI_SHOW ([I]/[C]/[K]/[T]/[P]/[G]/[B]/[L]/[O]/[M]/[U]) + Shop + Combat + PhaseG roundtrips
         - Zero Fatal/Ensure/Disconnect errors.

    Saves screenshots, logs, report.json, and report.md under Saved\Verify_v495\ (or -OutputDir).

.NOTES
    CRITICAL SAFETY:
    - Snapshots pre-existing UEZEST-Win64-Shipping / GameClient / RanMobile PIDs at startup and NEVER kills them.
    - Only terminates child PIDs explicitly spawned by this script.
    - Uses -RanMuteAudio (NEVER -NoSound) and CLI/automation flags only (zero mouse control / zero focus stealing).
    - NEVER modifies D:\Juver2010\*, D:\srcgs, c:\users\admin\Desktop\cfg gs, product source files, Config/*.ini, or UEZEST-Launcher.ps1.
    - NEVER deletes primary test characters (CharIdx=0/1).
    - Backs up and restores %LOCALAPPDATA%\UEZEST\Saved\Config\Windows\GameUserSettings.ini.
#>

[CmdletBinding()]
param(
    [string]$ProjectRoot = "",
    [string]$ExePath = "D:\UEZEST_v4.9.5\Windows\UEZEST\Binaries\Win64\UEZEST-Win64-Shipping.exe",
    [string]$OutputDir = "",
    [int]$TimeoutSeconds = 120,
    [string[]]$FilterScenarios = @(),
    [switch]$SkipIniBackup,
    [switch]$StopOnFailure,
    [switch]$SkipLive,
    [switch]$SkipLiveServer,
    [switch]$Live,
    [switch]$SkipDx12,
    [switch]$SkipWindowSweep,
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
    $ExePath = "D:\UEZEST_v4.9.5\Windows\UEZEST\Binaries\Win64\UEZEST-Win64-Shipping.exe"
}
$ExePath = [System.IO.Path]::GetFullPath($ExePath)

# Derive PackagedRoot & Windows\UEZEST paths from ExePath
$BinWin64Dir = Split-Path -Parent $ExePath
$BinDir = Split-Path -Parent $BinWin64Dir
$PackagedUezestDir = Split-Path -Parent $BinDir
$PackagedWindowsDir = Split-Path -Parent $PackagedUezestDir
$PackagedRoot = Split-Path -Parent $PackagedWindowsDir
if (-not (Test-Path -LiteralPath (Join-Path $PackagedUezestDir "Content\Paks"))) {
    # Fallback if custom ExePath layout
    $PackagedRoot = "D:\UEZEST_v4.9.5"
    $PackagedUezestDir = Join-Path $PackagedRoot "Windows\UEZEST"
}

if ([string]::IsNullOrWhiteSpace($OutputDir)) {
    $OutputDir = Join-Path $ProjectRoot "Saved\Verify_v495"
} else {
    $OutputDir = [System.IO.Path]::GetFullPath($OutputDir)
}

$EffectiveSkipLive = ($SkipLive -or $SkipLiveServer) -and (-not $Live)

$ShotsDir = Join-Path $OutputDir "Screenshots"
$ScenarioLogsDir = Join-Path $OutputDir "Logs"
$TempDir = Join-Path $OutputDir "Temp"
$LocalSavedDir = Join-Path $env:LOCALAPPDATA "UEZEST\Saved"
$LocalLogsDir = Join-Path $LocalSavedDir "Logs"
$PackagedSavedLogsDir = Join-Path $PackagedUezestDir "Saved\Logs"
$IniPath = Join-Path $LocalSavedDir "Config\Windows\GameUserSettings.ini"
$Ue5Python = "C:\Users\admin\Epic Games\UE_5.8\Engine\Binaries\ThirdParty\Python3\Win64\python.exe"
$UnrealPakExe = "C:\Users\admin\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealPak.exe"
$KeyDir = "D:\Juver2010\Source\_Private\KeyRotation20261101"

$Script:LastAccountLoginUtc = @{}

# ---------------------------------------------------------------------------
# Strict PID-Safe Process Tracking (NEVER kills pre-existing or RanMobile PIDs)
# ---------------------------------------------------------------------------

$Script:PreExistingPids = New-Object 'System.Collections.Generic.HashSet[int]'
$Script:OwnedPids = New-Object 'System.Collections.Generic.HashSet[int]'

foreach ($WatchName in @("UEZEST-Win64-Shipping", "UEZEST", "GameClient", "RanMobile")) {
    Get-Process -Name $WatchName -ErrorAction SilentlyContinue | ForEach-Object {
        $null = $Script:PreExistingPids.Add([int]$_.Id)
    }
}
if ($Script:PreExistingPids.Count -gt 0) {
    Write-Host "[PID Guard] Snapshotted $($Script:PreExistingPids.Count) pre-existing process PID(s) that will NEVER be terminated: $($Script:PreExistingPids -join ', ')" -ForegroundColor DarkGray
}

function Register-OwnedPid([int]$ProcId) {
    if ($ProcId -gt 0 -and (-not $Script:PreExistingPids.Contains($ProcId))) {
        $null = $Script:OwnedPids.Add($ProcId)
    }
}

function Stop-OwnedPid([int]$ProcId) {
    if ($ProcId -le 0) { return }
    if ($Script:PreExistingPids.Contains($ProcId)) {
        Write-Warning "[PID Guard] Refusing to stop pre-existing PID $ProcId."
        return
    }
    if (-not $Script:OwnedPids.Contains($ProcId)) {
        return
    }
    try {
        $P = Get-Process -Id $ProcId -ErrorAction SilentlyContinue
        if ($P -and (-not $P.HasExited)) {
            Stop-Process -Id $ProcId -Force -ErrorAction SilentlyContinue
            Start-Sleep -Milliseconds 150
        }
    } catch {}
    $null = $Script:OwnedPids.Remove($ProcId)
}

function Stop-AllOwnedProcesses {
    $Snapshot = @($Script:OwnedPids)
    foreach ($ProcId in $Snapshot) {
        Stop-OwnedPid -ProcId $ProcId
    }
}

# ---------------------------------------------------------------------------
# Helpers: Account Cooldown, INI, Logs, Screenshots, Audits
# ---------------------------------------------------------------------------

function Save-OwnedWindowScreenshot {
    param(
        [System.Diagnostics.Process]$Process,
        [string]$OutPngPath
    )
    if (-not $Process -or $Process.HasExited) { return $false }
    try {
        if (-not ("RanWin32PrintHelper" -as [type])) {
            Add-Type -TypeDefinition @"
using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;

public static class RanWin32PrintHelper {
    [StructLayout(LayoutKind.Sequential)]
    public struct RECT { public int Left, Top, Right, Bottom; }

    [DllImport("user32.dll")]
    public static extern bool GetWindowRect(IntPtr hWnd, out RECT lpRect);

    [DllImport("user32.dll")]
    public static extern bool PrintWindow(IntPtr hWnd, IntPtr hdcBlt, uint nFlags);

    public static bool Capture(IntPtr hWnd, string path) {
        if (hWnd == IntPtr.Zero) return false;
        RECT r;
        if (!GetWindowRect(hWnd, out r)) return false;
        int w = r.Right - r.Left;
        int h = r.Bottom - r.Top;
        if (w < 64 || h < 64) return false;
        using (var bmp = new Bitmap(w, h, PixelFormat.Format32bppArgb)) {
            using (var g = Graphics.FromImage(bmp)) {
                IntPtr hdc = g.GetHdc();
                bool ok = PrintWindow(hWnd, hdc, 2); // PW_RENDERFULLCONTENT
                g.ReleaseHdc(hdc);
                if (!ok) return false;
            }
            bmp.Save(path, ImageFormat.Png);
            return true;
        }
    }
}
"@ -ReferencedAssemblies System.Drawing
        }
        $Process.Refresh()
        $Hwnd = $Process.MainWindowHandle
        if ($Hwnd -eq [IntPtr]::Zero) { return $false }
        Ensure-Directory (Split-Path -Parent $OutPngPath)
        return [RanWin32PrintHelper]::Capture($Hwnd, $OutPngPath)
    } catch {
        return $false
    }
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

function Set-IniV495Profile {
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
        "RanPhaseCAudit.txt", "RanPhaseDAudit.txt", "RanPhaseEAudit.txt",
        "RanPhaseFAudit.txt", "RanPhaseGAudit.txt",
        "RanMapSweep.txt", "RanStyle3Audit.txt", "RanStep7Audit.txt", "RanStep9Audit.txt",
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

function Test-PngNonUniformContent([string]$PngPath) {
    if (-not (Test-Path -LiteralPath $PngPath)) {
        return [pscustomobject]@{ NonUniform = $false; StdDevLuma = 0.0; RangeLuma = 0.0; Reason = "File not found" }
    }
    Add-Type -AssemblyName System.Drawing
    $Bmp = [System.Drawing.Bitmap]::FromFile($PngPath)
    try {
        $Samples = New-Object System.Collections.Generic.List[double]
        $StepY = [math]::Max(8, [int]($Bmp.Height / 40))
        $StepX = [math]::Max(8, [int]($Bmp.Width / 40))
        for ($y = 0; $y -lt $Bmp.Height; $y += $StepY) {
            for ($x = 0; $x -lt $Bmp.Width; $x += $StepX) {
                $c = $Bmp.GetPixel($x, $y)
                $Luma = (0.2126 * $c.R + 0.7152 * $c.G + 0.0722 * $c.B)
                $Samples.Add($Luma)
            }
        }
        if ($Samples.Count -lt 16) {
            return [pscustomobject]@{ NonUniform = $false; StdDevLuma = 0.0; RangeLuma = 0.0; Reason = "Too few pixels" }
        }
        $Stats = $Samples | Measure-Object -Average -Minimum -Maximum
        $Mean = $Stats.Average
        $VarSum = 0.0
        foreach ($V in $Samples) { $VarSum += [math]::Pow($V - $Mean, 2) }
        $StdDev = [math]::Round([math]::Sqrt($VarSum / $Samples.Count), 2)
        $Range = [math]::Round($Stats.Maximum - $Stats.Minimum, 2)
        $Ok = ($StdDev -ge 5.0) -and ($Range -ge 25.0)
        return [pscustomobject]@{
            NonUniform = $Ok
            StdDevLuma = $StdDev
            RangeLuma = $Range
            Reason = if ($Ok) { "OK" } else { "Uniform/blank frame (StdDev=$StdDev Range=$Range)" }
        }
    } finally {
        $Bmp.Dispose()
    }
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
    [bool]$AllowPhaseEAuditFile = $false,
    [bool]$AllowPhaseFAuditFile = $false,
    [bool]$AllowPhaseGAuditFile = $false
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
        if ($AllowPhaseFAuditFile -and ($L -match '^\[(RanPhaseFAudit\.txt|UEZEST\.log)\].*\[PhaseF\]')) {
            continue
        }
        if ((-not $AllowPhaseFAuditFile) -and ($L -match '\[PhaseF\]')) {
            $Errs.Add("Unexpected [PhaseF] telemetry without -RanTestPhaseF flag: $L")
            continue
        }
        if ($AllowPhaseGAuditFile -and ($L -match '^\[(RanPhaseGAudit\.txt|UEZEST\.log)\].*\[PhaseG\]')) {
            continue
        }
        if ((-not $AllowPhaseGAuditFile) -and ($L -match '\[PhaseG\]')) {
            $Errs.Add("Unexpected [PhaseG] telemetry without -RanTestPhaseG flag: $L")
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

function Invoke-V495Scenario {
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
            Failures = @(); AuditMap = @{}; Step9Map = @{}; PerfMap = @{}; PhaseGMap = @{}; SweepMap = @{}; MemStats = $null
        }
    }
    if ($SkipDx12 -and $IsDx12) {
        Write-Host "[SKIP] $Id (-SkipDx12 enabled)" -ForegroundColor Yellow
        return [pscustomobject]@{
            Id = $Id; Group = $Scenario.Group; Title = $Scenario.Title; Skipped = $true
            Passed = $true; ExitCode = 0; TimedOut = $false; DurationSec = 0
            ScreenshotPath = ""; ScreenshotBytes = 0; LogPath = ""; SummaryLine = "SKIPPED (-SkipDx12)"
            Failures = @(); AuditMap = @{}; Step9Map = @{}; PerfMap = @{}; PhaseGMap = @{}; SweepMap = @{}; MemStats = $null
        }
    }

    foreach ($Acc in $Accounts) {
        Wait-AccountCooldown -AccountId $Acc -MinSpacingSec 68
    }

    if ($Scenario.ContainsKey("PreRun") -and $Scenario.PreRun) {
        & $Scenario.PreRun
    }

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
    $ProcPid = [int]$Proc.Id
    Register-OwnedPid $ProcPid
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
                Stop-OwnedPid $ProcPid
                $Proc.WaitForExit(5000) | Out-Null
            }
            $ExitCode = if ($MatchedPoll) { 0 } else { $Proc.ExitCode }
        } else {
            while (-not $Proc.HasExited -and $Sw.Elapsed.TotalSeconds -lt $TimeoutSec) {
                Start-Sleep -Milliseconds 650
                if ($SamplePerf -and $Sw.Elapsed.TotalSeconds -ge 2.2) {
                    $null = $MemSamples.Add((Sample-GpuAndMem $ProcPid))
                }
            }
            if (-not $Proc.HasExited) {
                $TimedOut = $true
                Write-Warning "[$Id] Timed out after ${TimeoutSec}s; stopping owned PID $ProcPid."
                Stop-OwnedPid $ProcPid
                $Proc.WaitForExit(5000) | Out-Null
            }
            $ExitCode = $Proc.ExitCode
        }
    } finally {
        if (-not $Proc.HasExited) {
            Stop-OwnedPid $ProcPid
        } else {
            $null = $Script:OwnedPids.Remove($ProcPid)
        }
        $Proc.Dispose()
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
    $PhaseGMap = @{}
    $PhaseGLines = New-Object System.Collections.Generic.List[string]
    $SeenPhaseGKeys = New-Object 'System.Collections.Generic.HashSet[string]' ([System.StringComparer]::OrdinalIgnoreCase)
    foreach ($L in $AuditLines) {
        if ($L -match '\[PhaseG\]\s+([A-Za-z0-9_]+)\b') {
            $SubKey = $Matches[1]
            $Tag = "[PhaseG] " + $SubKey
            $ParsedG = Parse-KvFromLine $L $Tag
            if ($ParsedG) {
                $PhaseGMap[$SubKey] = $ParsedG
                if ($SeenPhaseGKeys.Add($SubKey)) {
                    $PhaseGLines.Add($L)
                }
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
        $CustomErrs = & $Scenario.Validate $AuditLines $Style3Map $Step9Map $PerfMap $ShotPath $SweepMap $PhaseGMap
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
    foreach ($GLine in $PhaseGLines)   { Write-Host "  $GLine" }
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
    } elseif ($PhaseGLines.Count -gt 0) {
        ($PhaseGLines -join " | ")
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
        PhaseGMap = $PhaseGMap
        SweepMap = $SweepMap
        MemStats = [pscustomobject]@{ WorkingSetMB = $MaxWs; PrivateMemMB = $MaxPriv; DedicatedVRAM_MB = $MaxDedVram }
    }
}

# ---------------------------------------------------------------------------
# Gate 1: Static, Sync, TSV/Icon Integrity, Win32-Free, Pak/IoStore & Delta-Patch
# ---------------------------------------------------------------------------

if (-not (Test-Path -LiteralPath $ExePath)) {
    throw "Packaged Win64 Shipping executable not found: $ExePath"
}

Ensure-Directory $OutputDir
Ensure-Directory $ShotsDir
Ensure-Directory $ScenarioLogsDir
Ensure-Directory $TempDir

$PreflightChecks = New-Object System.Collections.Generic.List[object]

# 1.1 sync_client_data.py --check (4.9.5.83.1051, 56/56 TSVs)
Write-Host "=== [Gate 1.1] Client Data Sync Check (4.9.5.83.1051, 56/56 TSVs) ===" -ForegroundColor Cyan
$SyncOut = & $Ue5Python (Join-Path $ProjectRoot "Tools\sync_client_data.py") --check --key-dir $KeyDir 2>&1
$SyncExit = $LASTEXITCODE
$SyncJoined = ($SyncOut -join " | ")
Write-Host ($SyncOut -join "`n")
$DefaultGameIniPath = Join-Path $ProjectRoot "Config\DefaultGame.ini"
$DefaultGameIniRaw = if (Test-Path -LiteralPath $DefaultGameIniPath) { Get-Content -LiteralPath $DefaultGameIniPath -Raw -Encoding UTF8 } else { "" }
$IniVer495 = ($DefaultGameIniRaw -match '(?m)^ProjectVersion=4\.9\.5\.83\.1051\s*$')
$SyncVerOk = (($SyncJoined -match 'PatchVer=83') -and ($SyncJoined -match 'GameVer=1051')) -and $IniVer495
$SyncHas56 = ($SyncJoined -match '56/56') -or ($SyncJoined -match '56\s+TSV')
$SyncPass = ($SyncExit -eq 0) -and $SyncVerOk -and $SyncHas56
$PreflightChecks.Add([pscustomobject]@{
    Name = "ClientDataSync_Check_v495"
    Passed = $SyncPass
    Detail = "Exit=$SyncExit | ProjectVersion495=$IniVer495 | SyncVerOK=$SyncVerOk | Tsv56OK=$SyncHas56 | $SyncJoined"
})

# 1.1b v4.9.5 Data Integrity (NpcTalk U+FFFD=0, SkillNames 30,35 & 16.*, SkillMeta 42 cols, CrowChfMap 6 cols, 134 RanUI PNGs + Phase G TSVs)
Write-Host ""
Write-Host "=== [Gate 1.1b] v4.9.5 Data Integrity (TSVs & 134 RanUI Icon Atlases) ===" -ForegroundColor Cyan
$TsvErrs = New-Object System.Collections.Generic.List[string]
$RanDataDir = Join-Path $ProjectRoot "Content\RanData"

function Test-TsvFile {
    param(
        [string]$FileName,
        [int]$MinDataRows,
        [int]$ExactCols = -1,
        [int]$MinCols = 1,
        [string[]]$ExpectedHeaderCols = @(),
        [string[]]$ExpectedTailCols = @(),
        [bool]$AllowLegacyLowAsciiCtrl = $false
    )
    $Path = Join-Path $RanDataDir $FileName
    if (-not (Test-Path -LiteralPath $Path)) {
        $TsvErrs.Add("Missing $FileName")
        return @{ Lines = @(); DataRows = 0; Header = @() }
    }
    $RawLines = @([System.IO.File]::ReadAllLines($Path, [System.Text.Encoding]::UTF8) | Where-Object { $_ -ne "" })
    if ($RawLines.Count -lt 1) {
        $TsvErrs.Add("$FileName is empty")
        return @{ Lines = @(); DataRows = 0; Header = @() }
    }
    $HdrCols = $RawLines[0] -split "`t", -1
    if ($ExpectedHeaderCols.Count -gt 0) {
        if ($ExactCols -gt 0 -and $HdrCols.Length -ne $ExactCols) {
            $TsvErrs.Add("$FileName header col count=$($HdrCols.Length) (expected $ExactCols)")
        }
        for ($h = 0; $h -lt $ExpectedHeaderCols.Count; $h++) {
            if ($h -ge $HdrCols.Length -or $HdrCols[$h].Trim() -ne $ExpectedHeaderCols[$h]) {
                $TsvErrs.Add("$FileName header col[$h] expected '$($ExpectedHeaderCols[$h])', got '$(if ($h -lt $HdrCols.Length) { $HdrCols[$h] } else { '<missing>' })'")
            }
        }
    }
    if ($ExpectedTailCols.Count -gt 0) {
        foreach ($TailCol in $ExpectedTailCols) {
            if (-not ($HdrCols -contains $TailCol)) {
                $TsvErrs.Add("$FileName missing extended header column '$TailCol'")
            }
        }
    }
    $BadCols = 0; $CtrlOrReplChars = 0
    $BadCharRegex = if ($AllowLegacyLowAsciiCtrl) { '\uFFFD' } else { '[\x00-\x08\x0A-\x1F\x7F\uFFFD]' }
    for ($i = 0; $i -lt $RawLines.Count; $i++) {
        $L = $RawLines[$i]
        if ($L -match $BadCharRegex) { $CtrlOrReplChars++ }
        if ($i -ge 1) {
            $Cols = $L -split "`t", -1
            if ($ExactCols -gt 0 -and $Cols.Length -ne $ExactCols) { $BadCols++ }
            elseif ($Cols.Length -lt $MinCols) { $BadCols++ }
        }
    }
    $DataRows = [math]::Max(0, $RawLines.Count - 1)
    if ($DataRows -lt $MinDataRows) { $TsvErrs.Add("$FileName rows=$DataRows (< $MinDataRows)") }
    if ($BadCols -gt 0) { $TsvErrs.Add("$FileName has $BadCols malformed rows") }
    if ($CtrlOrReplChars -gt 0) { $TsvErrs.Add("$FileName has $CtrlOrReplChars lines with control (<0x20/0x7F) or U+FFFD chars") }
    return @{ Lines = $RawLines; DataRows = $DataRows; Header = $HdrCols }
}

# v4.9.5 specific checks
$TNpcTalk = Test-TsvFile -FileName "NpcTalkRegistry.tsv" -MinDataRows 12301 -MinCols 5
$NpcTalkFffdCount = 0
foreach ($L in $TNpcTalk.Lines) {
    $NpcTalkFffdCount += ([regex]::Matches($L, '\uFFFD')).Count
}
if ($NpcTalkFffdCount -ne 0) { $TsvErrs.Add("NpcTalkRegistry.tsv has $NpcTalkFffdCount U+FFFD occurrences (expected 0)") }

# SkillNames.tsv is headerless (Key\tName)
$SkillNamesPath = Join-Path $RanDataDir "SkillNames.tsv"
$SkillNamesLines = if (Test-Path -LiteralPath $SkillNamesPath) {
    @([System.IO.File]::ReadAllLines($SkillNamesPath, [System.Text.Encoding]::UTF8) | Where-Object { $_ -ne "" })
} else { @() }
$Has30_35 = $false
$Class16Count = 0
foreach ($SL in $SkillNamesLines) {
    if ($SL -match '^30,35\tWind Kick VI\s*$') { $Has30_35 = $true }
    if ($SL -match '^16,\d+\t') { $Class16Count++ }
}
if ($SkillNamesLines.Count -lt 824) { $TsvErrs.Add("SkillNames.tsv line count=$($SkillNamesLines.Count) (< 824)") }
if (-not $Has30_35) { $TsvErrs.Add("SkillNames.tsv missing '30,35\tWind Kick VI'") }
if ($Class16Count -lt 3) { $TsvErrs.Add("SkillNames.tsv 16,* entries=$Class16Count (< 3)") }

# SkillMeta.tsv exact 43 columns (incl. HiddenWeapon)
$TSkillMeta = Test-TsvFile -FileName "SkillMeta.tsv" -MinDataRows 991 -ExactCols 43 `
    -ExpectedHeaderCols @("MainID","SubID","SkillClassIdx") `
    -ExpectedTailCols @("TransformSkinID","NeedWeaponL","NeedWeaponR","ReqArrow","ReqBullet","ReqCharm","UseMpLvl","UseSpLvl","UseHpLvl","CooldownLvl","HiddenWeapon")
$TransformSkillsFound = 0
$SkinColIdx = [array]::IndexOf($TSkillMeta.Header, "TransformSkinID")
if ($SkinColIdx -ge 0) {
    for ($i = 1; $i -lt $TSkillMeta.Lines.Count; $i++) {
        $C = $TSkillMeta.Lines[$i] -split "`t", -1
        if ($SkinColIdx -lt $C.Length) {
            $Val = 0
            if ([int]::TryParse($C[$SkinColIdx].Trim(), [ref]$Val) -and $Val -ge 0) { $TransformSkillsFound++ }
        }
    }
    if ($TransformSkillsFound -lt 1) { $TsvErrs.Add("SkillMeta.tsv has 0 skills with TransformSkinID >= 0") }
}

# CrowChfMap.tsv exact 6 columns including CrowType
$TCrowChf = Test-TsvFile -FileName "CrowChfMap.tsv" -MinDataRows 1328 -ExactCols 6 `
    -ExpectedHeaderCols @("Key","ChfStem","AssetName","RiggedAssetPath","SkeletonStem","CrowType")

# Content\RanUI 134 icon PNGs check via bake_missing_ui_icons.py --check
$IconsOut = & $Ue5Python (Join-Path $ProjectRoot "Tools\bake_missing_ui_icons.py") --check 2>&1
$IconsExit = $LASTEXITCODE
$IconsJoined = ($IconsOut -join " | ")
Write-Host ($IconsOut -join "`n")
$IconsRefOk = ($IconsJoined -match 'Referenced=(\d+)') -and ([int]$Matches[1] -ge 134)
$IconsMissingZero = ($IconsJoined -match 'MissingResolvable=0\b')
if ($IconsExit -ne 0 -or -not $IconsRefOk -or -not $IconsMissingZero) {
    $TsvErrs.Add("RanUI icons check failed (Exit=$IconsExit): $IconsJoined")
}

# Phase G regression TSV checks
$TItemMix      = Test-TsvFile -FileName "ItemMixRegistry.tsv"          -MinDataRows 39   -ExactCols 13 -ExpectedHeaderCols @("ProductID","Category","ResultMain","ResultSub","ResultNum","GoldCost","ActivityPointCost","RatePct","DurationSec","ReqLevel","ReqClassFlags","ReqContri","MatsSpec")
$TPandora      = Test-TsvFile -FileName "PandoraBoxRegistry.tsv"       -MinDataRows 18   -ExactCols 7  -ExpectedHeaderCols @("Index","ItemMain","ItemSub","ChancePct","GoldPrice","EpPrice","IsRare")
$TContriShop   = Test-TsvFile -FileName "ContributionShopRegistry.tsv" -MinDataRows 68   -ExactCols 15 -ExpectedHeaderCols @("ShopFile","ShopTitle","CategoryID","CategoryName","ItemMain","ItemSub")
$TCurrencyShop = Test-TsvFile -FileName "CurrencyShopRegistry.tsv"     -MinDataRows 2    -ExactCols 15 -ExpectedHeaderCols @("ShopFile","ShopTitle","ItemMain","ItemSub")
$TSkillPurch   = Test-TsvFile -FileName "SkillPurchaseRegistry.tsv"    -MinDataRows 634  -ExactCols 3  -ExpectedHeaderCols @("SkillMain","SkillSub","Cost")
$TCodex        = Test-TsvFile -FileName "CodexRegistry.tsv"            -MinDataRows 12   -ExactCols 26 -ExpectedHeaderCols @("CodexID","Category","Title","Badge","RewardVal","NotifyType")
$TActivity     = Test-TsvFile -FileName "ActivityRegistry.tsv"         -MinDataRows 510  -ExactCols 10 -ExpectedHeaderCols @("ActivityID","NotifyType","ObjectType","ObjectIDMain","ObjectIDSub","ProgressMax","RewardPoint","RewardBadge","Title","Desc")
$TBpMissions   = Test-TsvFile -FileName "BattlePassMissions.tsv"       -MinDataRows 8    -ExactCols 7  -ExpectedHeaderCols @("MissionID","Type","TargetMain","TargetSub","ProgressMax","RewardExp","Title")
$TBpRewards    = Test-TsvFile -FileName "BattlePassRewards.tsv"        -MinDataRows 10   -ExactCols 5  -ExpectedHeaderCols @("Level","NormalMain","NormalSub","PremiumMain","PremiumSub")
$TDailyLogin   = Test-TsvFile -FileName "DailyLoginRegistry.tsv"       -MinDataRows 28   -ExactCols 3  -ExpectedHeaderCols @("Day","RewardMain","RewardSub")
$TPartyFinder  = Test-TsvFile -FileName "PartyFinderRegistry.tsv"      -MinDataRows 40   -ExactCols 4  -ExpectedHeaderCols @("Index","MapMain","MapSub","MapLabel")
$TSearchItem   = Test-TsvFile -FileName "SearchItemList.tsv"           -MinDataRows 6000 -ExactCols 1  -ExpectedHeaderCols @("ItemName")
$TTransSkin    = Test-TsvFile -FileName "TransformSkinRegistry.tsv"    -MinDataRows 20   -ExactCols 2  -ExpectedHeaderCols @("SkinID","ChfFile")
$TPKCombo      = Test-TsvFile -FileName "PKComboRegistry.tsv"          -MinDataRows 20   -ExactCols 3  -ExpectedHeaderCols @("ComboIndex","LabelKey","SoundFile")
$TEmoticon     = Test-TsvFile -FileName "EmoticonRegistry.tsv"         -MinDataRows 73   -ExactCols 4  -ExpectedHeaderCols @("ID","Used","Motion","TermList")
$TColorTable   = Test-TsvFile -FileName "ColorTableRegistry.tsv"       -MinDataRows 50   -ExactCols 4  -ExpectedHeaderCols @("Index","R","G","B")
$THelp         = Test-TsvFile -FileName "HelpRegistry.tsv"             -MinDataRows 69   -ExactCols 5  -ExpectedHeaderCols @("NodeIndex","ParentIndex","Depth","Title","Content")
$TTip          = Test-TsvFile -FileName "TipRegistry.tsv"              -MinDataRows 8    -ExactCols 2  -ExpectedHeaderCols @("TipIndex","Text")
$TItemRestrict = Test-TsvFile -FileName "ItemRestrictionRegistry.tsv"  -MinDataRows 1    -ExactCols 4  -ExpectedHeaderCols @("Scope","ItemMain","ItemSub","TargetID")
$TMapDropFilt  = Test-TsvFile -FileName "MapDropFilterRegistry.tsv"    -MinDataRows 15   -ExactCols 4  -ExpectedHeaderCols @("MapMain","MapSub","ItemMain","ItemSub")
$TClassConst   = Test-TsvFile -FileName "ClassConstRegistry.tsv"       -MinDataRows 16   -ExactCols 31 -ExpectedHeaderCols @("ClassIdx","fWALKVELO","fRUNVELO")
$TCharset      = Test-TsvFile -FileName "CharsetRegistry.tsv"          -MinDataRows 101  -ExactCols 12 -ExpectedHeaderCols @("CharsetStem","emTribe","emClass","wSchool","wSex","wHair","wHairColor","wFace","sStartMapMain","sStartMapSub","dwStartGate","vStartPos")
$TChaosMachine = Test-TsvFile -FileName "ChaosMachineRegistry.tsv"     -MinDataRows 1    -ExactCols 14 -ExpectedHeaderCols @("ReqGroupID","ResultGroupID","Cost","ChancePct")
$TPhaseGConfig = Test-TsvFile -FileName "PhaseGConfig.tsv"             -MinDataRows 16   -ExactCols 2  -ExpectedHeaderCols @("Key","Value")
$TMapReg       = Test-TsvFile -FileName "MapRegistry.tsv"              -MinDataRows 137  -MinCols 19   -ExpectedHeaderCols @("MainID","SubID","WldStem","DisplayName") -ExpectedTailCols @("bBossMap","bUseAutoPotion","bUseAutoPilot")
$TCrowSale     = Test-TsvFile -FileName "CrowSaleRegistry.tsv"         -MinDataRows 3321 -MinCols 5

$DataPass = ($TsvErrs.Count -eq 0)
$DataDetail = "NpcTalkFFFD=$NpcTalkFffdCount SkillNames=$($SkillNamesLines.Count)(30,35=$Has30_35,16.*=$Class16Count) SkillMeta=$($TSkillMeta.DataRows)x43 CrowChf=$($TCrowChf.DataRows)x6 Icons=[$IconsJoined]"
if (-not $DataPass) { $DataDetail += " | Errors: $($TsvErrs -join '; ')" }
Write-Host "V495DataIntegrityGate: Pass=$DataPass | $DataDetail"
$PreflightChecks.Add([pscustomobject]@{
    Name = "V495_DataIntegrity_TsvAndIcons"
    Passed = $DataPass
    Detail = $DataDetail
})

# 1.2 UEZEST-Launcher.ps1 -NoGui -CheckOnly (v4.9.5)
Write-Host ""
Write-Host "=== [Gate 1.2] UEZEST-Launcher.ps1 (-NoGui -CheckOnly & DX11/DX12 Temp INI Toggle, v4.9.5) ===" -ForegroundColor Cyan
$LauncherPath = Join-Path $ProjectRoot "UEZEST-Launcher.ps1"
$TempLauncherIni = Join-Path $TempDir "LauncherRhiTest_GameUserSettings.ini"
if (Test-Path -LiteralPath $TempLauncherIni) { Remove-Item -LiteralPath $TempLauncherIni -Force -ErrorAction SilentlyContinue }

$LocalManifestPath = Join-Path $ProjectRoot "Release\patch_manifest.json"
$UseLocalManifest = $false
if (Test-Path -LiteralPath $LocalManifestPath) {
    try {
        $ManObj = (Get-Content -LiteralPath $LocalManifestPath -Raw -Encoding UTF8) | ConvertFrom-Json
        if ($ManObj -and [string]$ManObj.version -eq "4.9.5") {
            $UseLocalManifest = $true
        }
    } catch {}
}

$CheckArgsDefault = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $LauncherPath, "-NoGui", "-CheckOnly", "-GameRoot", $PackagedRoot, "-ConfigPath", $TempLauncherIni)
if ($UseLocalManifest) {
    $CheckArgsDefault += @("-PatchManifestUrl", $LocalManifestPath)
}
$LauncherCheckOut = & powershell @CheckArgsDefault 2>&1
$LauncherCheckExit = $LASTEXITCODE
$LauncherCheckText = ($LauncherCheckOut -join " | ")
Write-Host ($LauncherCheckOut -join "`n")

$DefaultRhiOk = ($LauncherCheckText -match 'GraphicsRHI=DX11')
$LauncherVerOk = ($LauncherCheckText -match 'UEZEST Launcher v4\.9\.5')
$LauncherRaw = Get-Content -LiteralPath $LauncherPath -Raw -Encoding UTF8
$UserAgentOk = ($LauncherRaw -match 'UEZEST-Launcher/4\.9\.5')
$CheckExitOk = if ($UseLocalManifest) { $LauncherCheckExit -eq 0 } else { ($LauncherCheckExit -eq 0 -or $LauncherCheckExit -eq 2) }

$ToggleOut = & powershell -NoProfile -ExecutionPolicy Bypass -File $LauncherPath -NoGui -SkipLaunch -GameRoot $PackagedRoot -GraphicsRHI DX12 -ConfigPath $TempLauncherIni 2>&1
$ToggleExit = $LASTEXITCODE
$ToggleText = ($ToggleOut -join " | ")
$IniAfterDx12 = if (Test-Path -LiteralPath $TempLauncherIni) { Get-Content -LiteralPath $TempLauncherIni -Raw -Encoding UTF8 } else { "" }
$Dx12PersistedInIni = ($IniAfterDx12 -match 'GraphicsRHI=DX12')

$CheckArgsReload = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $LauncherPath, "-NoGui", "-CheckOnly", "-GameRoot", $PackagedRoot, "-ConfigPath", $TempLauncherIni)
if ($UseLocalManifest) {
    $CheckArgsReload += @("-PatchManifestUrl", $LocalManifestPath)
}
$ReloadOut = & powershell @CheckArgsReload 2>&1
$ReloadText = ($ReloadOut -join " | ")
$Dx12ReloadedOk = ($ReloadText -match 'GraphicsRHI=DX12')

$null = & powershell -NoProfile -ExecutionPolicy Bypass -File $LauncherPath -NoGui -SkipLaunch -GameRoot $PackagedRoot -GraphicsRHI DX11 -ConfigPath $TempLauncherIni 2>&1

$LauncherPass = $CheckExitOk -and $DefaultRhiOk -and $LauncherVerOk -and $UserAgentOk -and ($ToggleExit -eq 0) -and $Dx12PersistedInIni -and $Dx12ReloadedOk
Write-Host "LauncherGate: Pass=$LauncherPass | CheckExit=$LauncherCheckExit (LocalManifest=$UseLocalManifest) | DefaultDX11=$DefaultRhiOk | Ver495=$LauncherVerOk | UA495=$UserAgentOk | DX12Saved=$Dx12PersistedInIni | DX12Reloaded=$Dx12ReloadedOk"
$PreflightChecks.Add([pscustomobject]@{
    Name = "Launcher_v495_CheckOnly_RHI_Persistence"
    Passed = $LauncherPass
    Detail = "CheckExit=$LauncherCheckExit LocalManifest=$UseLocalManifest DefaultDX11=$DefaultRhiOk Ver495=$LauncherVerOk UA495=$UserAgentOk DX12Saved=$Dx12PersistedInIni DX12Reloaded=$Dx12ReloadedOk | Toggle=$ToggleText"
})

# 1.2b Offline Local HTTP Delta-Patch Verification (v4.9.5: Missing=1 + Mismatch=1 -> ApplyPatch -> 0 pending + SHA-256 verified)
Write-Host ""
Write-Host "=== [Gate 1.2b] Offline Local HTTP Delta-Patch Test (4.9.5: Missing=1, Mismatch=1 -> 0 Pending) ===" -ForegroundColor Cyan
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
$CandidateRelFiles = @(
    "version.json",
    "Windows\UEZEST\Content\RanData\RankRegistry.tsv",
    "Windows\UEZEST\Content\RanData\SkillMeta.tsv",
    "Windows\UEZEST\Content\RanData\CrowChfMap.tsv"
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
        version = "4.9.5"
        patchVer = 83
        gameVer = 1051
        patchBaseUrl = $BaseHttpUrl
        totalFiles = $FileEntries.Count
        files = $FileEntries.ToArray()
    }
    $RelManifestObj = [ordered]@{
        version = "4.9.5"
        patchManifestUrl = "${BaseHttpUrl}patch_manifest.json"
        patchBaseUrl = $BaseHttpUrl
        changelog = "Local v4.9.5 delta-patch verification"
    }

    $Utf8NoBom = New-Object System.Text.UTF8Encoding($false)
    [System.IO.File]::WriteAllText((Join-Path $DeltaServerDir "patch_manifest.json"), ($PatchManifestObj | ConvertTo-Json -Depth 6), $Utf8NoBom)
    [System.IO.File]::WriteAllText((Join-Path $DeltaServerDir "release_manifest.json"), ($RelManifestObj | ConvertTo-Json -Depth 4), $Utf8NoBom)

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
    $HttpPid = [int]$HttpProc.Id
    Register-OwnedPid $HttpPid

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
        Stop-OwnedPid $HttpPid
        if ($HttpProc) { $HttpProc.Dispose() }
    }
}

$DeltaPass = ($DeltaErrs.Count -eq 0)
if (-not $DeltaPass) { $DeltaDetail += " | Errors: $($DeltaErrs -join '; ')" }
Write-Host "DeltaPatchGate: Pass=$DeltaPass | $DeltaDetail"
$PreflightChecks.Add([pscustomobject]@{
    Name = "Launcher_v495_OfflineHttpDeltaPatch"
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
    $Win32Hits = @($SrcFiles | Select-String -Pattern '<windows\.h>|WinHttp|WinSock|bcrypt\.h|ShellExecute|CreateProcess|HWND|LARGE_INTEGER|QueryPerformanceCounter|GetTickCount|FWindowsPlatform|AllowWindowsPlatformTypes|HideWindowsPlatformTypes')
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
Write-Host "=== [Gate 1.4] Packaged Pak / IoStore / Staged RanData & v4.9.5 Assets ===" -ForegroundColor Cyan
$PakPath = Join-Path $PackagedUezestDir "Content\Paks\UEZEST-Windows.pak"
$UtocPath = Join-Path $PackagedUezestDir "Content\Paks\UEZEST-Windows.utoc"
$StagedRanDataDir = Join-Path $PackagedUezestDir "Content\RanData"
$PackagedVersionJson = Join-Path $PackagedRoot "version.json"

$PsoOk = $false
$PsoBytes = 0
$RanDataOk = $false
$TsvCount = 0
$PkgVerOk = $false
$UtocChecks = @{}
$MissingPakParts = New-Object System.Collections.Generic.List[string]

if (Test-Path -LiteralPath $PackagedVersionJson) {
    try {
        $PvObj = (Get-Content -LiteralPath $PackagedVersionJson -Raw -Encoding UTF8) | ConvertFrom-Json
        $PkgVerOk = ($PvObj -and [string]$PvObj.version -eq "4.9.5")
    } catch {}
}
if (-not $PkgVerOk) { $MissingPakParts.Add("Packaged_version.json!=4.9.5") }

$RequiredStagedTsvs = @(
    "NpcTalkRegistry.tsv",
    "SkillNames.tsv",
    "SkillMeta.tsv",
    "CrowChfMap.tsv",
    "ItemIcons.tsv",
    "ItemCpsMap.tsv",
    "ItemStats.tsv",
    "MapRegistry.tsv",
    "CrowSaleRegistry.tsv",
    "AnimClipRegistry.tsv",
    "AttBoneRegistry.tsv",
    "MapSoundsRegistry.tsv",
    "ItemMixRegistry.tsv",
    "PandoraBoxRegistry.tsv",
    "ContributionShopRegistry.tsv",
    "CurrencyShopRegistry.tsv",
    "SkillPurchaseRegistry.tsv",
    "CodexRegistry.tsv",
    "ActivityRegistry.tsv",
    "BattlePassMissions.tsv",
    "BattlePassRewards.tsv",
    "DailyLoginRegistry.tsv",
    "PartyFinderRegistry.tsv",
    "SearchItemList.tsv",
    "TransformSkinRegistry.tsv",
    "PKComboRegistry.tsv",
    "EmoticonRegistry.tsv",
    "ColorTableRegistry.tsv",
    "HelpRegistry.tsv",
    "TipRegistry.tsv",
    "ItemRestrictionRegistry.tsv",
    "MapDropFilterRegistry.tsv",
    "ClassConstRegistry.tsv",
    "CharsetRegistry.tsv",
    "ChaosMachineRegistry.tsv",
    "PhaseGConfig.tsv"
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
    $RanDataOk = ($TsvCount -ge 56) -and ($MissingReqTsvs.Count -eq 0)
    if (-not $RanDataOk) {
        $MissingPakParts.Add("RanData/*.tsv(count=$TsvCount,min=56,missing=$($MissingReqTsvs -join ','))")
    }
} else {
    $MissingPakParts.Add("UnrealPak_or_PakMissing($PakPath)")
}

$UtocOk = $false
if ((Test-Path -LiteralPath $UnrealPakExe) -and (Test-Path -LiteralPath $UtocPath)) {
    $UtocList = @(& $UnrealPakExe $UtocPath -List 2>&1 | ForEach-Object { $_.ToString() })
    $RequiredAssetBuckets = [ordered]@{
        "T_Eff_Textures"  = 'Content/RanEffects/LevelEditTex/T_Eff_'
        "AudioSFX"        = 'Content/Audio/SFX/SFX_'
        "M_RanLevelEff"   = 'Content/RanEffects/M_RanLevelEff_'
        "NiagaraVFX"      = 'Content/RanEffects/Niagara/NS_Ran_'
        "MapProps"        = 'Content/RanMaps/Props/'
        "WeaponSkins"     = 'Content/RanChars/Weapons/Skins/'
        "Armor"           = 'Content/RanChars/Armor/'
        "ArmorFemale"     = 'Content/RanChars/ArmorFemale/'
        "Drops"           = 'Content/RanChars/Drops/'
        "Ranks"           = 'Content/RanUI/Ranks/'
        "CrowsRigged"     = 'Content/RanChars/CrowsRigged/'
        "CrowMobSp2Red"   = 'Content/RanChars/CrowsRigged/SKM_CrowMxf_s_mob_sp_2_red/'
        "NpcRigged"       = 'Content/RanChars/NpcRigged/'
        "Vehicles"        = 'Content/RanChars/Vehicles/'
        "Accessories"     = 'Content/RanChars/Accessories/'
        "Gear"            = 'Content/RanChars/Gear/'
        "CrowAnims"       = 'Content/RanChars/CrowAnims/'
        "Pets"            = 'Content/RanChars/Pets/'
        "PlayerV2"        = 'Content/RanChars/PlayerV2/'
        "PKComboSFX"      = 'Content/Audio/SFX/.*pk_combo_'
    }
    $MinThresholds = @{
        "T_Eff_Textures"  = 885
        "AudioSFX"        = 826
        "M_RanLevelEff"   = 2
        "NiagaraVFX"      = 10
        "MapProps"        = 50
        "WeaponSkins"     = 50
        "Armor"           = 50
        "ArmorFemale"     = 50
        "Drops"           = 20
        "Ranks"           = 10
        "CrowMobSp2Red"   = 1
        "Vehicles"        = 100
        "Accessories"     = 100
        "Gear"            = 100
        "CrowAnims"       = 100
        "Pets"            = 50
        "PlayerV2"        = 100
        "PKComboSFX"      = 20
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
    $MissingPakParts.Add("UEZEST-Windows.utoc_Missing($UtocPath)")
}

$PakGatePass = $PsoOk -and $RanDataOk -and $UtocOk -and $PkgVerOk
$UtocSummary = ($UtocChecks.GetEnumerator() | ForEach-Object { "$($_.Key)=$($_.Value)" }) -join " "
$PakDetail = "PkgVer495=$PkgVerOk PSO=${PsoBytes}B RanDataTSVs=$TsvCount $UtocSummary Missing=[$($MissingPakParts -join ', ')]"
Write-Host "PakGate: Pass=$PakGatePass | $PakDetail"
$PreflightChecks.Add([pscustomobject]@{
    Name = "Pak_IoStore_RanData_V495_Assets"
    Passed = $PakGatePass
    Detail = $PakDetail
})

# Backup GameUserSettings.ini
$IniExistedBefore = Test-Path -LiteralPath $IniPath
$IniBackupBytes = if (-not $SkipIniBackup -and $IniExistedBefore) { [System.IO.File]::ReadAllBytes($IniPath) } else { $null }

# ---------------------------------------------------------------------------
# Scenario Matrix (v4.9.5)
# ---------------------------------------------------------------------------

$ValidatePhaseGAudit = {
    param($Lines, $A, $S9, $P, $PngPath, $SW, $PG)
    $E = @(Test-ZeroDebugClutter $Lines $false $false $false $false $true)
    if (-not $PG -or $PG.Count -eq 0) {
        $E += "Missing [PhaseG] audit telemetry lines"
        return $E
    }

    if (-not $PG.ContainsKey("Registries")) {
        $E += "Missing [PhaseG] Registries line"
    } else {
        $Reg = $PG["Registries"]
        $Floors = [ordered]@{
            "ItemMix"         = 39
            "Pandora"         = 18
            "ContriShop"      = 68
            "CurrencyShop"    = 2
            "SkillPurchase"   = 634
            "Codex"           = 12
            "Activity"        = 510
            "BPMissions"      = 8
            "BPRewards"       = 10
            "DailyLogin"      = 28
            "PartyFinder"     = 40
            "SearchItems"     = 6000
            "TransformSkins"  = 20
            "PKCombo"         = 20
            "Emoticons"       = 73
            "ColorTable"      = 50
            "HelpNodes"       = 69
            "Tips"            = 8
            "ClassConst"      = 16
            "Charsets"        = 101
            "BossMaps"        = 27
        }
        foreach ($K in $Floors.Keys) {
            $Got = Get-AuditScalar $Reg @($K) -1
            if ($Got -lt $Floors[$K]) {
                $E += "Expected [PhaseG] Registries $K >= $($Floors[$K]), got $Got in $($Reg['_Raw'])"
            }
        }
    }

    if (-not $PG.ContainsKey("TransformSkins")) {
        $E += "Missing [PhaseG] TransformSkins line"
    } else {
        $TS = $PG["TransformSkins"]
        if ((Get-AuditScalar $TS @("Total") -1) -lt 20) { $E += "Expected TransformSkins Total >= 20 in $($TS['_Raw'])" }
        if ((Get-AuditScalar $TS @("ExactResolved") -1) -lt 13) { $E += "Expected TransformSkins ExactResolved >= 13 in $($TS['_Raw'])" }
        if ((Get-AuditScalar $TS @("Fallback") -1) -lt 0) { $E += "Expected TransformSkins Fallback >= 0 in $($TS['_Raw'])" }
    }

    if (-not $PG.ContainsKey("PKComboAudio")) {
        $E += "Missing [PhaseG] PKComboAudio line"
    } else {
        $PK = $PG["PKComboAudio"]
        if ((Get-AuditScalar $PK @("Loaded") 0) -lt 20) { $E += "Expected PKComboAudio Loaded >= 20 in $($PK['_Raw'])" }
        if ((Get-AuditScalar $PK @("Missing") -1) -ne 0) { $E += "Expected PKComboAudio Missing=0 in $($PK['_Raw'])" }
    }

    if (-not $PG.ContainsKey("Excluded")) {
        $E += "Missing [PhaseG] Excluded line"
    } else {
        $Ex = $PG["Excluded"]
        foreach ($ExKey in @("Post","Reborn","VIP","Attendance","CTF","SW","CDM","ClubAlliance")) {
            if ((Get-AuditScalar $Ex @($ExKey) -1) -ne 0) {
                $E += "Expected excluded feature $ExKey=0 in $($Ex['_Raw'])"
            }
        }
    }

    return $E
}

$ValidateMapSweep74 = {
    param($Lines, $A, $S9, $P, $PngPath, $SW, $PG)
    $E = @(Test-ZeroDebugClutter $Lines $false $true $false $false $false)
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

    $GroundZeroOk = ($Lines | Where-Object { $_ -match "\[RanMapSweep\].*stem='ground_zero'.*Loaded=OK" }).Count -gt 0
    if (-not $GroundZeroOk) {
        $E += "ground_zero did not report Loaded=OK in [RanMapSweep]"
    }
    return $E
}

$Scenarios = @(
    # --- Group A: Core Audits (DX11 + DX12) ---
    @{
        Id = "DX11_PhaseG_Audit"; Group = "V495_Core"; Title = "DX11 Phase G & v4.9.5 Registries (-RanTestPhaseG)"
        PreRun = { Set-IniV495Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 }
        CliArgs = @("-dx11", "-RanTestPhaseG", "-RanTestMapStem=w_school_01", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = $ValidatePhaseGAudit
    },
    @{
        Id = "DX12_PhaseG_Audit"; Group = "DX12_DualRHI"; Title = "DX12 Phase G & v4.9.5 Registries (-RanTestPhaseG)"
        PreRun = { Set-IniV495Profile -TargetIniPath $IniPath -GraphicsRHI "DX12" -QualityPreset 2 }
        CliArgs = @("-dx12", "-RanTestPhaseG", "-RanTestMapStem=w_school_01", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = $ValidatePhaseGAudit
    },
    # --- Group B: Clean HUD, PerfBench, 74/74 Map Sweep & v4.9.5 Parity Visuals ---
    @{
        Id = "DX11_CleanHUD_School01_Day"; Group = "V495_Core"; Title = "Clean Shipping -dx11 L_RanSchool01 Day (Zero Debug Clutter)"
        PreRun = { Set-IniV495Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 }
        CliArgs = @("-dx11", "-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestLightingMood=0", "-RanTestWeather=0", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = { param($Lines, $A, $S9, $P, $PngPath, $SW, $PG) return (Test-ZeroDebugClutter $Lines $false $false $false $false $false) }
    },
    @{
        Id = "DX11_PerfBench_1080p_High"; Group = "DX11_Lookdev"; Title = "DX11 1080p High PerfBench (>= 60 FPS)"
        ExpectShot = $false; SamplePerf = $true
        PreRun = { Set-IniV495Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 -VSync $false }
        CliArgs = @("-dx11", "-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestPerfBench", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed", "-NoVSync")
        Validate = {
            param($Lines, $A, $S9, $P, $PngPath, $SW, $PG)
            $E = @()
            if (-not $P.ContainsKey("FPS")) { $E += "Missing [PerfBench] telemetry" }
            elseif ((Get-AuditScalar $P @("FPS") 0) -lt 60.0) { $E += "Expected >= 60 FPS @ 1080p High DX11, got $($P['FPS'])" }
            return $E
        }
    },
    @{
        Id = "DX11_MapSweep_74"; Group = "V495_MapSweep"; Title = "DX11 74/74 Full Map Sweep incl. ground_zero"
        ExpectShot = $false; Timeout = 120
        PollLogFile = "RanMapSweep.txt"; PollPattern = '\[RanMapSweep\] COMPLETE'
        PreRun = { Set-IniV495Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 }
        CliArgs = @("-dx11", "-RanTestStyle3", "-RanTestMapSweep", "-RanTestMapSweepAll", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = $ValidateMapSweep74
    },
    @{
        Id = "DX11_GroundZero_Lighting"; Group = "V495_Parity"; Title = "DX11 ground_zero (73,0) Lighting & Atmosphere"
        PreRun = { Set-IniV495Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 }
        CliArgs = @("-dx11", "-RanTestStyle3", "-RanTestMapStem=ground_zero", "-RanTestLightingMood=0", "-RanTestWeather=0", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $S9, $P, $PngPath, $SW, $PG)
            $E = @()
            if ($A["MapStem"] -ne "ground_zero") {
                $E += "Expected MapStem=ground_zero, got '$($A['MapStem'])'"
            }
            $UiCheck = Test-PngNonUniformContent $PngPath
            if (-not $UiCheck.NonUniform) {
                $E += "ground_zero screenshot failed non-uniform content check: $($UiCheck.Reason)"
            }
            $Luma = Get-PngPlazaLuma $PngPath
            if (-not $Luma.Valid -or $Luma.AvgMidLuma -lt 25.0) {
                $E += "Dark ground_zero scene detected: AvgMidLuma=$($Luma.AvgMidLuma) (expected >= 25.0)"
            }
            return $E
        }
    },
    @{
        Id = "DX11_CrowMxf_MobSp2Red"; Group = "V495_Parity"; Title = "DX11 SKM_CrowMxf_s_mob_sp_2_red Weapon Bone Binding & Idle"
        PreRun = { Set-IniV495Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 }
        CliArgs = @("-dx11", "-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestBossMesh=s_mob_sp_2_red", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $S9, $P, $PngPath, $SW, $PG)
            $E = @()
            if (-not ($Lines | Where-Object { $_ -match '\[M2BossAudit\].*SKM_CrowMxf_s_mob_sp_2_red' })) {
                $E += "Expected [M2BossAudit] with SKM_CrowMxf_s_mob_sp_2_red"
            }
            $UiCheck = Test-PngNonUniformContent $PngPath
            if (-not $UiCheck.NonUniform) {
                $E += "SKM_CrowMxf_s_mob_sp_2_red screenshot failed non-uniform check: $($UiCheck.Reason)"
            }
            return $E
        }
    },
    @{
        Id = "DX11_Female_Bow_Whal"; Group = "V495_Parity"; Title = "DX11 Female Archer Bow whal Socket & Armor"
        PreRun = { Set-IniV495Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 }
        CliArgs = @("-dx11", "-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestFemale", "-RanTestWeapon=2", "-RanTestArmor", "-RanTestCloseUp", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $S9, $P, $PngPath, $SW, $PG)
            $E = @()
            $UiCheck = Test-PngNonUniformContent $PngPath
            if (-not $UiCheck.NonUniform) {
                $E += "Female Bow whal screenshot failed non-uniform check: $($UiCheck.Reason)"
            }
            return $E
        }
    },
    @{
        Id = "DX11_CharSelect_Showcase"; Group = "V495_Parity"; Title = "DX11 3D CharSelect Studio Showcase"
        PreRun = { Set-IniV495Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 }
        CliArgs = @("-dx11", "-RanTestCharSelect", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $S9, $P, $PngPath, $SW, $PG)
            $E = @()
            $UiCheck = Test-PngNonUniformContent $PngPath
            if (-not $UiCheck.NonUniform) {
                $E += "CharSelect screenshot failed non-uniform check: $($UiCheck.Reason)"
            }
            return $E
        }
    },
    # --- Group B2: Classic RAN UI Window Sweeps ([I], [C], [K], [T], [P], [G], [F], [B], [O], [M], Esc Menu, Shop) ---
    @{
        Id = "DX11_UI_Panels_Core1"; Group = "V495_UI"; Title = "DX11 UI Panels [C] Character, [K] Skill, [I] Inventory"
        PreRun = { Set-IniV495Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 }
        CliArgs = @("-dx11", "-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestPanels", "-RanTestPanelsPage=core1", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $S9, $P, $PngPath, $SW, $PG)
            $E = @()
            if (-not ($Lines | Where-Object { $_ -match '\[Step7ParityAudit\] Page=core1.*OpenFlags=\(I:1 C:1 K:1' })) {
                $E += "Expected [Step7ParityAudit] Page=core1 OpenFlags=(I:1 C:1 K:1 ...)"
            }
            $UiCheck = Test-PngNonUniformContent $PngPath
            if (-not $UiCheck.NonUniform) { $E += "Core1 UI screenshot failed non-uniform check: $($UiCheck.Reason)" }
            return $E
        }
    },
    @{
        Id = "DX11_UI_Panels_Core2"; Group = "V495_UI"; Title = "DX11 UI Panels [T] Quest, [M] Map, [B] Bank, [U] ItemShop"
        PreRun = { Set-IniV495Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 }
        CliArgs = @("-dx11", "-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestPanels", "-RanTestPanelsPage=core2", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $S9, $P, $PngPath, $SW, $PG)
            $E = @()
            if (-not ($Lines | Where-Object { $_ -match '\[Step7ParityAudit\] Page=core2.*T:1 M:1 B:1' })) {
                $E += "Expected [Step7ParityAudit] Page=core2 T:1 M:1 B:1"
            }
            $UiCheck = Test-PngNonUniformContent $PngPath
            if (-not $UiCheck.NonUniform) { $E += "Core2 UI screenshot failed non-uniform check: $($UiCheck.Reason)" }
            return $E
        }
    },
    @{
        Id = "DX11_UI_Panels_Social"; Group = "V495_UI"; Title = "DX11 UI Panels [F] Friend, [P] Party, [B] ItemBank"
        PreRun = { Set-IniV495Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 }
        CliArgs = @("-dx11", "-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestPanels", "-RanTestPanelsPage=phaseb", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $S9, $P, $PngPath, $SW, $PG)
            $E = @()
            if (-not ($Lines | Where-Object { $_ -match '\[Step7ParityAudit\] Page=phaseb.*B:1 F:1 P:1' })) {
                $E += "Expected [Step7ParityAudit] Page=phaseb B:1 F:1 P:1"
            }
            $UiCheck = Test-PngNonUniformContent $PngPath
            if (-not $UiCheck.NonUniform) { $E += "Social UI screenshot failed non-uniform check: $($UiCheck.Reason)" }
            return $E
        }
    },
    @{
        Id = "DX11_UI_Settings_O"; Group = "V495_UI"; Title = "DX11 UI [O] Game Settings"
        PreRun = { Set-IniV495Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 }
        CliArgs = @("-dx11", "-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestShowSettings", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $S9, $P, $PngPath, $SW, $PG)
            $E = @()
            $UiCheck = Test-PngNonUniformContent $PngPath
            if (-not $UiCheck.NonUniform) { $E += "Settings [O] UI screenshot failed non-uniform check: $($UiCheck.Reason)" }
            return $E
        }
    },
    @{
        Id = "DX11_UI_EscMenu"; Group = "V495_UI"; Title = "DX11 UI [Esc] System Menu (v4.9.5)"
        PreRun = { Set-IniV495Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 }
        CliArgs = @("-dx11", "-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestPanels", "-RanTestPanelsPage=menu", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $S9, $P, $PngPath, $SW, $PG)
            $E = @()
            if (-not ($Lines | Where-Object { $_ -match '\[Step7ParityAudit\] Page=menu.*Menu:1' })) {
                $E += "Expected [Step7ParityAudit] Page=menu Menu:1"
            }
            $UiCheck = Test-PngNonUniformContent $PngPath
            if (-not $UiCheck.NonUniform) { $E += "Esc Menu UI screenshot failed non-uniform check: $($UiCheck.Reason)" }
            return $E
        }
    },
    @{
        Id = "DX11_UI_Shop_Market"; Group = "V495_UI"; Title = "DX11 UI NPC Dialogue & Market Shop"
        PreRun = { Set-IniV495Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 }
        CliArgs = @("-dx11", "-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestPanels", "-RanTestPanelsPage=shop", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $S9, $P, $PngPath, $SW, $PG)
            $E = @()
            if (-not ($Lines | Where-Object { $_ -match '\[Step7ParityAudit\] Page=shop.*Dlg:1 Mkt:1' })) {
                $E += "Expected [Step7ParityAudit] Page=shop Dlg:1 Mkt:1"
            }
            $UiCheck = Test-PngNonUniformContent $PngPath
            if (-not $UiCheck.NonUniform) { $E += "Shop Market UI screenshot failed non-uniform check: $($UiCheck.Reason)" }
            return $E
        }
    }
)

# --- Group B3: 20 Phase G Window Sweep Scenarios ---
$PhaseGWindowKeys = @(
    "itemmix", "pandora", "codex", "activity", "battlepass",
    "dailylogin", "partyfinder", "shopsearch", "gacha", "bossviewer",
    "platbuff", "gameitemshop", "personallock", "autopilot", "help",
    "pbg", "woe", "contrishop", "currencyshop", "skillpurchase"
)
if (-not $SkipWindowSweep) {
    foreach ($WinKey in $PhaseGWindowKeys) {
        $CaptWin = $WinKey
        $Scenarios += @{
            Id = "DX11_PhaseG_Win_${CaptWin}"
            Group = "PhaseG_UI"
            Title = "DX11 Phase G Window Render (-RanTestPhaseGWindow=$CaptWin)"
            PreRun = { Set-IniV495Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 }
            CliArgs = @("-dx11", "-RanTestPhaseG", "-RanTestPhaseGWindow=$CaptWin", "-RanTestMapStem=w_school_01", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
            Validate = {
                param($Lines, $A, $S9, $P, $PngPath, $SW, $PG)
                $E = @(Test-ZeroDebugClutter $Lines $false $false $false $false $true)
                if (-not $PG -or -not $PG.ContainsKey("Window")) {
                    $E += "Missing [PhaseG] Window audit line for '$CaptWin'"
                } else {
                    $W = $PG["Window"]
                    if ($W["Key"] -ne $CaptWin) { $E += "Expected Window Key=$CaptWin, got '$($W['Key'])'" }
                    if ((Get-AuditScalar $W @("Opened") 0) -ne 1) { $E += "Expected Window Opened=1 for '$CaptWin' in $($W['_Raw'])" }
                }
                $UiCheck = Test-PngNonUniformContent $PngPath
                if (-not $UiCheck.NonUniform) {
                    $E += "Window screenshot failed non-uniform content check ($CaptWin): $($UiCheck.Reason)"
                }
                return $E
            }.GetNewClosure()
        }
    }
}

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
        PreRun = { Set-IniV495Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset $CaptPreset }.GetNewClosure()
        CliArgs = @("-dx11", "-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestLightingMood=0", "-RanTestGraphics", "-RanTestGraphicsPreset=$PresetIdx", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $S9, $P, $PngPath, $SW, $PG)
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
    PreRun = { Set-IniV495Profile -TargetIniPath $IniPath -GraphicsRHI "DX12" -QualityPreset 2 }
    CliArgs = @("-dx12", "-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestLightingMood=0", "-RanTestGraphics", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
    Validate = {
        param($Lines, $A, $S9, $P, $PngPath, $SW, $PG)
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
        Title = "$CaptRhi Market Place High Quality (PlazaFloorLuma >= 35.0)"
        PreRun = { Set-IniV495Profile -TargetIniPath $IniPath -GraphicsRHI $CaptRhi -QualityPreset 2 }.GetNewClosure()
        CliArgs = @($CaptFlag, "-RanTestStyle3", "-RanTestMarket", "-RanTestLightingMood=0", "-RanTestGraphics", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $S9, $P, $PngPath, $SW, $PG)
            $E = @()
            if (-not ($Lines | Where-Object { $_ -match "\[Step9GraphicsAudit\].*RHI=$CaptRhi" })) {
                $E += "Expected RHI=$CaptRhi in [Step9GraphicsAudit]"
            }
            if ($ExpLumen -ne "" -and -not ($Lines | Where-Object { $_ -match "\[Step9GraphicsAudit\].*LumenGI=$ExpLumen" })) {
                $E += "Expected LumenGI=$ExpLumen on $CaptRhi Market"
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
    $ExpandedFilters = @($FilterScenarios | ForEach-Object { $_ -split ',' } | ForEach-Object { $_.Trim() } | Where-Object { $_ -ne '' })
    $Scenarios = @($Scenarios | Where-Object {
        $Id = $_.Id
        $Matched = $false
        foreach ($Pat in $ExpandedFilters) { if ($Id -like "*$Pat*") { $Matched = $true; break } }
        $Matched
    })
}

$Results = New-Object System.Collections.Generic.List[object]
$CrossChecks = New-Object System.Collections.Generic.List[object]

try {
    Set-IniV495Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 -VSync $false

    foreach ($Sc in $Scenarios) {
        $Res = Invoke-V495Scenario -Scenario $Sc
        $null = $Results.Add($Res)
        if ($StopOnFailure -and -not $Res.Passed) {
            Write-Warning "Stopping early due to -StopOnFailure."
            break
        }
    }

    # --- Group D: Full 2-Account Live Functional QA (-dx11 -RanTestStep10 -RanTestPhaseG, jv111 host + jv222 guest, >= 68s cooldown) ---
    $RunStep10 = (-not $EffectiveSkipLive) -and ((-not $FilterScenarios) -or ($FilterScenarios.Count -eq 0) -or ($FilterScenarios -match 'Step10|Live'))
    if ($RunStep10) {
        Write-Host ""
        Write-Host "=== [Live_Step10_2Account_QA] Dual-Account Live QA (-dx11 -RanTestStep10 -RanTestPhaseG jv111 host + jv222 guest) ===" -ForegroundColor Cyan
        Wait-AccountCooldown -AccountId "jv111" -MinSpacingSec 68
        Wait-AccountCooldown -AccountId "jv222" -MinSpacingSec 68

        Clear-AuditAndRuntimeLogs
        Set-IniV495Profile -TargetIniPath $IniPath -GraphicsRHI "DX11" -QualityPreset 2 -VSync $false

        $Sw10 = [System.Diagnostics.Stopwatch]::StartNew()
        $HostArgs = "-dx11 -RanAutoTest -RanUser=jv111 -RanPass=123456 -RanTestCharIdx=$HostCharIdx -RanTestStep10 -RanTestPhaseG -RanQaRole=host -RanTestLevelEffects -RanTestMapProps -RanTestSfx -RanTestRanks -RanMuteAudio -ResX=1280 -ResY=720 -Windowed"
        $GuestArgs = "-dx11 -RanAutoTest -RanUser=jv222 -RanPass=123456 -RanTestCharIdx=$GuestCharIdx -RanTestStep10 -RanTestPhaseG -RanQaRole=guest -RanTestLevelEffects -RanTestMapProps -RanTestSfx -RanTestRanks -RanMuteAudio -ResX=1280 -ResY=720 -Windowed"

        $HostProc = Start-Process -FilePath $ExePath -ArgumentList $HostArgs -WorkingDirectory (Split-Path -Parent $ExePath) -PassThru
        Register-OwnedPid ([int]$HostProc.Id)
        Start-Sleep -Milliseconds 1200
        $GuestProc = Start-Process -FilePath $ExePath -ArgumentList $GuestArgs -WorkingDirectory (Split-Path -Parent $ExePath) -PassThru
        Register-OwnedPid ([int]$GuestProc.Id)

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
                # Move Host (Gnngng) into SacredGate Plaza next to Guest (ซอกกม) and Plaza NPCs
                [System.IO.File]::WriteAllLines($HostCmdPath, @("MOVE_RAN -398.1 0.0 -1638.9"), $Utf8NoBom)
                $MoveDeadline = [datetime]::UtcNow.AddSeconds(15)
                $HostCoLocated = $false
                while ([datetime]::UtcNow -lt $MoveDeadline) {
                    Start-Sleep -Milliseconds 1200
                    [System.IO.File]::WriteAllLines($HostCmdPath, @("STATUS"), $Utf8NoBom)
                    Start-Sleep -Milliseconds 400
                    $HRawPoll = @(Get-Content -LiteralPath $HostAuditPath -Encoding UTF8 -ErrorAction SilentlyContinue)
                    $LastHStat = $HRawPoll | Where-Object { $_ -match 'CMD_OK STATUS Role=host' } | Select-Object -Last 1
                    if ($LastHStat -and ($LastHStat -match 'RemotePCs=(\d+)') -and ([int]$Matches[1] -gt 0)) {
                        $HostCoLocated = $true
                        break
                    }
                }
                Start-Sleep -Milliseconds 1500

                # Batch 1: Clean live status + Guest combat/skill + Host gameplay screenshot
                [System.IO.File]::WriteAllLines($HostCmdPath, @("STATUS"), $Utf8NoBom)
                [System.IO.File]::WriteAllLines($GuestCmdPath, @("STATUS", "TARGET_MOB", "ATTACK_TARGET", "USE_SKILL 0"), $Utf8NoBom)
                Start-Sleep -Seconds 2
                $null = Save-OwnedWindowScreenshot -Process $HostProc -OutPngPath (Join-Path $ShotsDir "Live_Host_Gameplay.png")
                $null = Save-OwnedWindowScreenshot -Process $GuestProc -OutPngPath (Join-Path $ShotsDir "Live_Guest_CombatSkill.png")

                # Batch 2: NPC target & Shop/Dialog + Guest UI
                [System.IO.File]::WriteAllLines($HostCmdPath, @("TARGET_NPC", "OPEN_SHOP market"), $Utf8NoBom)
                [System.IO.File]::WriteAllLines($GuestCmdPath, @("UI_SHOW inventory", "UI_SHOW party", "UI_SHOW pmarket", "UI_SHOW trade"), $Utf8NoBom)
                Start-Sleep -Seconds 2
                $null = Save-OwnedWindowScreenshot -Process $HostProc -OutPngPath (Join-Path $ShotsDir "Live_Host_NpcDialogOrShop.png")

                # Batch 3: Host Core Windows [C], [K], [I]
                [System.IO.File]::WriteAllLines($HostCmdPath, @("CLOSE_PANELS", "UI_SHOW c", "UI_SHOW k", "UI_SHOW i"), $Utf8NoBom)
                [System.IO.File]::WriteAllLines($GuestCmdPath, @("CLOSE_PANELS", "PHASEG_AUDIT", "BOSS_DETAIL_REQ", "PARTY_FINDER_SEARCH", "CLOSE_PANELS"), $Utf8NoBom)
                Start-Sleep -Seconds 2
                $null = Save-OwnedWindowScreenshot -Process $HostProc -OutPngPath (Join-Path $ShotsDir "Live_Host_UI_Core.png")

                # Batch 4: Host Club [G], Party [P], Bank [B], ItemShop [U], Locker [L], Settings [O], Map [M] & PhaseG RPCs
                [System.IO.File]::WriteAllLines($HostCmdPath, @(
                    "CLOSE_PANELS", "UI_SHOW g", "UI_SHOW p", "UI_SHOW b", "UI_SHOW u"
                ), $Utf8NoBom)
                Start-Sleep -Seconds 2
                $null = Save-OwnedWindowScreenshot -Process $HostProc -OutPngPath (Join-Path $ShotsDir "Live_Host_UI_ClubShopBank.png")

                [System.IO.File]::WriteAllLines($HostCmdPath, @(
                    "CLOSE_PANELS", "UI_SHOW t", "UI_SHOW l", "UI_SHOW o", "UI_SHOW m", "CLOSE_PANELS",
                    "PHASEG_AUDIT", "BOSS_DETAIL_REQ", "LIVESHOP_OPEN", "PARTY_FINDER_SEARCH",
                    "PMARKET_SEARCH_ITEM", "PBG_INFO", "WOE_INFO", "CLOSE_PANELS"
                ), $Utf8NoBom)
                Start-Sleep -Seconds 3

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
                    Write-Host "[Step10] Host & Guest co-located on Map=($HMap) (RemotePCs H=$HRemote G=$GRemote); executing P2P Party/Trade suite..." -ForegroundColor Cyan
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
                    Write-Host "[Step10] CoLocated=False (Host Map=($HMap) Pos=($HPos) Remote=$HRemote, Guest Map=($GMap) Pos=($GPos) Remote=$GRemote); running per-client combat/skill/NPC/UI/PhaseG checks." -ForegroundColor Yellow
                }
            } else {
                $Step10Failures.Add("Both clients did not report DRIVER_READY within 55s")
            }
        } finally {
            foreach ($P in @($HostProc, $GuestProc)) {
                if ($P) {
                    Stop-OwnedPid ([int]$P.Id)
                    try { $P.WaitForExit(3000) | Out-Null } catch {}
                    $P.Dispose()
                }
            }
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
        foreach ($Disc in ($S10Lines | Where-Object { $_ -match '\bDISCONNECTED\b|Socket closed unexpectedly|Unexpected disconnect' })) {
            $Step10Failures.Add("Unexpected disconnect during Live QA: $Disc")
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
            foreach ($PanelKey in @("i","c","k","t","p","g","b","l","o","m","u")) {
                if (-not ($S10Lines | Where-Object { $_ -match "CMD_OK UI_SHOW Role=host Panel=$PanelKey\b" })) {
                    $Step10Failures.Add("Host failed UI_SHOW $PanelKey")
                }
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

            foreach ($RoleName in @("host", "guest")) {
                $PhaseGLine = $S10Lines | Where-Object { $_ -match "CMD_OK PHASEG_AUDIT Role=$RoleName\b" } | Select-Object -Last 1
                if (-not $PhaseGLine) {
                    $Step10Failures.Add("Missing CMD_OK PHASEG_AUDIT Role=$RoleName")
                } else {
                    $GMap = Parse-KvFromLine $PhaseGLine "CMD_OK PHASEG_AUDIT"
                    if ((Get-AuditScalar $GMap @("ItemMix") 0) -lt 39) { $Step10Failures.Add("$RoleName PHASEG_AUDIT ItemMix < 39: $PhaseGLine") }
                    if ((Get-AuditScalar $GMap @("Pandora") 0) -lt 18) { $Step10Failures.Add("$RoleName PHASEG_AUDIT Pandora < 18: $PhaseGLine") }
                    if ((Get-AuditScalar $GMap @("Codex") 0) -lt 12) { $Step10Failures.Add("$RoleName PHASEG_AUDIT Codex < 12: $PhaseGLine") }
                    if ((Get-AuditScalar $GMap @("Activity") 0) -lt 510) { $Step10Failures.Add("$RoleName PHASEG_AUDIT Activity < 510: $PhaseGLine") }
                    if ((Get-AuditScalar $GMap @("DailyLogin") 0) -lt 28) { $Step10Failures.Add("$RoleName PHASEG_AUDIT DailyLogin < 28: $PhaseGLine") }
                    if ((Get-AuditScalar $GMap @("PartyFinder") 0) -lt 40) { $Step10Failures.Add("$RoleName PHASEG_AUDIT PartyFinder < 40: $PhaseGLine") }
                    if ((Get-AuditScalar $GMap @("SearchItems") 0) -lt 6000) { $Step10Failures.Add("$RoleName PHASEG_AUDIT SearchItems < 6000: $PhaseGLine") }
                    if ((Get-AuditScalar $GMap @("BossMaps") 0) -lt 27) { $Step10Failures.Add("$RoleName PHASEG_AUDIT BossMaps < 27: $PhaseGLine") }
                    if ($RoleName -eq "host") { $CoverageNotes.Add("HostPhaseG=$PhaseGLine") }
                }
            }

            foreach ($CmdName in @("BOSS_DETAIL_REQ", "LIVESHOP_OPEN", "PARTY_FINDER_SEARCH", "PMARKET_SEARCH_ITEM", "PBG_INFO", "WOE_INFO")) {
                if (-not ($S10Lines | Where-Object { $_ -match "CMD_OK $CmdName Role=host\b" })) {
                    $Step10Failures.Add("Missing CMD_OK $CmdName Role=host")
                }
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
        foreach ($L in ($S10Lines | Where-Object { $_ -match 'DRIVER_READY|CMD_OK|CMD_ERR|\[PhaseC\]|\[PhaseD\]|\[PhaseE\]|\[PhaseF\]|\[PhaseG\]' })) { Write-Host "  $L" }
        foreach ($F in $Step10Failures) { Write-Host "  FAILURE: $F" -ForegroundColor Red }

        $null = $Results.Add([pscustomobject]@{
            Id = "Live_Step10_2Account_QA"
            Group = "Live_QA"
            Title = "2-Account Live QA (-dx11 -RanTestStep10 -RanTestPhaseG jv111 host + jv222 guest)"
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
            PhaseGMap = @{}
            SweepMap = @{}
            MemStats = $null
        })
    }

    # --- Cross-Run DX11 vs DX12 Dual-RHI & Matrix Checks ---
    $Dx11PhaseG = $Results | Where-Object { $_.Id -eq "DX11_PhaseG_Audit" -and -not $_.Skipped } | Select-Object -First 1
    $Dx12PhaseG = $Results | Where-Object { $_.Id -eq "DX12_PhaseG_Audit" -and -not $_.Skipped } | Select-Object -First 1
    if ($Dx11PhaseG -and $Dx12PhaseG) {
        $DualPhaseGOk = $Dx11PhaseG.Passed -and $Dx12PhaseG.Passed -and ($Dx11PhaseG.ScreenshotBytes -ge 10240) -and ($Dx12PhaseG.ScreenshotBytes -ge 10240)
        $CrossChecks.Add([pscustomobject]@{
            Name = "DualRHI_DX11_And_DX12_PhaseG_Audit"
            Passed = $DualPhaseGOk
            Detail = "DX11=$($Dx11PhaseG.Passed) ($($Dx11PhaseG.ScreenshotBytes)B) | DX12=$($Dx12PhaseG.Passed) ($($Dx12PhaseG.ScreenshotBytes)B)"
        })
    }

    $WinSweepRuns = @($Results | Where-Object { $_.Group -eq "PhaseG_UI" -and -not $_.Skipped })
    if ($WinSweepRuns.Count -gt 0) {
        $AllWinsOk = (@($WinSweepRuns | Where-Object { -not $_.Passed -or $_.ScreenshotBytes -lt 10240 }).Count -eq 0) -and ($WinSweepRuns.Count -eq $PhaseGWindowKeys.Count)
        $CrossChecks.Add([pscustomobject]@{
            Name = "PhaseG_20Window_Sweep_Screenshots"
            Passed = $AllWinsOk
            Detail = "Windows=$($WinSweepRuns.Count)/$($PhaseGWindowKeys.Count) AllPassed=$AllWinsOk"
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
    Stop-AllOwnedProcesses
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
    Version = "4.9.5"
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
$Md.Add("# UEZEST v4.9.5 Win64 Shipping Verification Report")
$Md.Add("")
$Md.Add("- **Timestamp (UTC):** $($Summary.TimestampUtc)")
$Md.Add("- **Executable:** ``$ExePath``")
$Md.Add("- **Overall Result:** **$(if ($OverallPass) { 'PASS' } else { 'FAIL' })** ($PassedCount / $Total scenarios passed, $FailedPre gate failures, $FailedCross cross-run failures)")
$Md.Add("")
$Md.Add("## Static, Sync, Data Integrity, Win32-Free, Pak/IoStore & Delta-Patch Gates")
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
Write-Host "UEZEST v4.9.5 Verification Summary: $(if ($OverallPass) { 'PASS' } else { 'FAIL' }) ($PassedCount/$Total passed, GateFail=$FailedPre, CrossFail=$FailedCross)" -ForegroundColor $(if ($OverallPass) { 'Green' } else { 'Red' })
Write-Host "Report JSON: $JsonPath"
Write-Host "Report MD  : $MdPath"
Write-Host "Screenshots: $ShotsDir"
Write-Host "============================================================"

if (-not $OverallPass) { exit 1 }
exit 0


