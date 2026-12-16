<#
.SYNOPSIS
    UEZEST v4.2.0 ("Style #3" Full AAA Visual Upgrade) Win64 Shipping Verification Suite.

.DESCRIPTION
    Supersedes Tools\verify_v410_shipping.ps1. Executes Packaged Win64 Shipping
    (UEZEST-Win64-Shipping.exe) across all v4.2.0 Milestone 1-5 invariants:
      - Client data sync parity (Tools\sync_client_data.py --check)
      - Bundled PSO Cache presence inside UEZEST-Windows.pak
      - M1: LightingMoods (0=Day, 1=Golden Hour, 2=Night), WeatherRain, Indoor exclusion, Market Day/Night
      - M2: Male & Female close-ups, Hero Weapons (0..6), Auras (+7/+9/+11/+15),
            4 Hero Bosses, 3D CharSelect Studio, Photo Mode (F9), NPC Talk Soft DoF
      - M3: 10 NS_Ran_* Niagara + [M3VfxAudit] (Weapon Trail, Skill Lights <=4, Impact Decals <=16, HitFlash, CritShake)
      - M4: UI Theme 0/1, Panels (core1|core2|shop|menu), 1080p PerfBench (Low..Epic, Low=0% grass), INI Persistence
      - M5: 74/74 MapSweepAll, Live Quickbar Verify (jv222), Live 2-Account Step10 QA (jv111 + jv222, >=68s cooldown)

    Saves deterministic PNGs, audit logs, report.json, and report.md under Saved\Verify_v420\ (or -OutputDir).

.NOTES
    Does NOT modify source files or D:\Juver2010\* read-only references.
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
    [switch]$SkipLiveServer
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
    $OutputDir = Join-Path $ProjectRoot "Saved\Verify_v420"
} else {
    $OutputDir = [System.IO.Path]::GetFullPath($OutputDir)
}

$ShotsDir = Join-Path $OutputDir "Screenshots"
$ScenarioLogsDir = Join-Path $OutputDir "Logs"
$LocalSavedDir = Join-Path $env:LOCALAPPDATA "UEZEST\Saved"
$LocalLogsDir = Join-Path $LocalSavedDir "Logs"
$LocalShotsDir = Join-Path $LocalSavedDir "Screenshots\Windows"
$PackagedSavedLogsDir = Join-Path $ProjectRoot "Packaged_Shipping\Windows\UEZEST\Saved\Logs"
$IniPath = Join-Path $LocalSavedDir "Config\Windows\GameUserSettings.ini"
$Ue5Python = "C:\Users\admin\Epic Games\UE_5.8\Engine\Binaries\ThirdParty\Python3\Win64\python.exe"
$UnrealPakExe = "C:\Users\admin\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealPak.exe"

$Script:LastAccountLoginUtc = @{}

# ---------------------------------------------------------------------------
# Helpers: Process Hygiene, Account Cooldown, INI, Logs, Screenshots, Telemetry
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

function Set-IniV420Profile {
    param(
        [string]$TargetIniPath,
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
        [bool]$VolumetricSun = $true
    )

    Ensure-Directory (Split-Path -Parent $TargetIniPath)
    $ResScale = switch ($QualityPreset) { 0 { 75 } 1 { 85 } 2 { 100 } 3 { 100 } default { 100 } }
    $NightBool = ($LightingMood -eq 2)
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
        "bNightMode=$(if ($NightBool) { 'True' } else { 'False' })",
        "bMuteAudio=True",
        "bGrassFoliageEnabled=$(if ($GrassFoliage) { 'True' } else { 'False' })",
        "bWetRoadPbrEnabled=$(if ($WetRoadPbr) { 'True' } else { 'False' })",
        "bMagicCircleVfxEnabled=$(if ($MagicCircleVfx) { 'True' } else { 'False' })",
        "bVolumetricSunEnabled=$(if ($VolumetricSun) { 'True' } else { 'False' })",
        "LightingMood=$LightingMood",
        "bWeatherRainEnabled=$(if ($WeatherRain) { 'True' } else { 'False' })",
        "bCharRimAndDofEnabled=$(if ($CharRimAndDof) { 'True' } else { 'False' })",
        "bCombatShakeEnabled=$(if ($CombatShake) { 'True' } else { 'False' })",
        "UiThemeMode=$UiTheme",
        "bCloudShadowsEnabled=$(if ($CloudShadows) { 'True' } else { 'False' })"
    )
    [System.IO.File]::WriteAllLines($TargetIniPath, $Lines, (New-Object System.Text.UTF8Encoding($false)))
}

function Clear-AuditLogs {
    $Names = @(
        "RanStyle3Audit.txt",
        "RanPerfBench.txt",
        "RanStep5Audit.txt",
        "RanM3VfxAudit.txt",
        "RanStep6Quickbar.txt",
        "RanStep7Audit.txt",
        "RanStep9Audit.txt",
        "RanMapSweep.txt",
        "RanStep10Audit_host.txt",
        "RanStep10Audit_guest.txt",
        "RanStep10Cmd_host.txt",
        "RanStep10Cmd_guest.txt"
    )
    foreach ($Dir in @($LocalLogsDir, $PackagedSavedLogsDir)) {
        if (-not (Test-Path -LiteralPath $Dir)) { continue }
        foreach ($N in $Names) {
            $P = Join-Path $Dir $N
            if (Test-Path -LiteralPath $P) {
                Remove-Item -LiteralPath $P -Force -ErrorAction SilentlyContinue
            }
        }
    }
}

function Read-AllAuditLines {
    $Lines = New-Object System.Collections.Generic.List[string]
    $Names = @(
        "RanStyle3Audit.txt",
        "RanPerfBench.txt",
        "RanStep5Audit.txt",
        "RanM3VfxAudit.txt",
        "RanStep6Quickbar.txt",
        "RanStep7Audit.txt",
        "RanStep9Audit.txt",
        "RanMapSweep.txt",
        "RanStep10Audit_host.txt",
        "RanStep10Audit_guest.txt"
    )
    foreach ($Dir in @($LocalLogsDir, $PackagedSavedLogsDir)) {
        if (-not (Test-Path -LiteralPath $Dir)) { continue }
        foreach ($N in $Names) {
            $P = Join-Path $Dir $N
            if (Test-Path -LiteralPath $P) {
                $Raw = @(Get-Content -LiteralPath $P -Encoding UTF8 -ErrorAction SilentlyContinue | Where-Object { $null -ne $_ })
                foreach ($R in $Raw) {
                    $Lines.Add("[$N] $R")
                }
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

function Invoke-V420Scenario {
    param([hashtable]$Scenario)

    $Id = $Scenario.Id
    $ExpectShot = if ($Scenario.ContainsKey("ExpectShot")) { [bool]$Scenario.ExpectShot } else { $true }
    $Accounts = if ($Scenario.ContainsKey("Accounts")) { @($Scenario.Accounts) } else { @() }
    $PollForLogFile = if ($Scenario.ContainsKey("PollLogFile")) { [string]$Scenario.PollLogFile } else { "" }
    $PollForPattern = if ($Scenario.ContainsKey("PollPattern")) { [string]$Scenario.PollPattern } else { "" }
    $SamplePerf = if ($Scenario.ContainsKey("SamplePerf")) { [bool]$Scenario.SamplePerf } else { $false }
    $TimeoutSec = if ($Scenario.ContainsKey("Timeout")) { [int]$Scenario.Timeout } else { $TimeoutSeconds }

    if ($SkipLiveServer -and $Accounts.Count -gt 0) {
        Write-Host "[SKIP] $Id (-SkipLiveServer enabled)" -ForegroundColor Yellow
        return [pscustomobject]@{
            Id = $Id; Group = $Scenario.Group; Title = $Scenario.Title; Skipped = $true
            Passed = $true; ExitCode = 0; TimedOut = $false; DurationSec = 0
            ScreenshotPath = ""; ScreenshotBytes = 0; LogPath = ""; SummaryLine = "SKIPPED (-SkipLiveServer)"
            Failures = @(); AuditMap = @{}; PerfMap = @{}; MemStats = $null
        }
    }

    foreach ($Acc in $Accounts) {
        Wait-AccountCooldown -AccountId $Acc -MinSpacingSec 68
    }

    if ($Scenario.ContainsKey("PreRun") -and $Scenario.PreRun) {
        & $Scenario.PreRun
    }

    Stop-LingeringUezest
    Clear-AuditLogs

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
            $PollPath = Join-Path $LocalLogsDir $PollForLogFile
            $MatchedPoll = $false
            while (-not $Proc.HasExited -and $Sw.Elapsed.TotalSeconds -lt $TimeoutSec) {
                Start-Sleep -Milliseconds 700
                if (Test-Path -LiteralPath $PollPath) {
                    $RawPoll = Get-Content -LiteralPath $PollPath -Encoding UTF8 -ErrorAction SilentlyContinue
                    if ($RawPoll -match $PollForPattern) {
                        $MatchedPoll = $true
                        Start-Sleep -Milliseconds 400
                        break
                    }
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

    # Refresh cooldown timestamps at completion of live-login runs
    foreach ($Acc in $Accounts) {
        $Script:LastAccountLoginUtc[$Acc.ToLowerInvariant()] = [datetime]::UtcNow
    }

    $AuditLines = @(Read-AllAuditLines)
    $LogOutPath = Join-Path $ScenarioLogsDir "$Id.log"
    [System.IO.File]::WriteAllLines($LogOutPath, [string[]]$AuditLines, (New-Object System.Text.UTF8Encoding($false)))

    $Style3Map = @{}
    foreach ($L in $AuditLines) {
        if ($L -match '\[Style3Audit\]\s+MapStem=') {
            $Style3Map = Parse-KvFromLine $L '[Style3Audit]'
        }
    }
    $PerfMap = @{}
    foreach ($L in $AuditLines) {
        if ($L -match '\[PerfBench\]') {
            $PerfMap = Parse-KvFromLine $L '[PerfBench]'
        }
    }

    $Failures = New-Object System.Collections.Generic.List[string]
    if ($TimedOut) { $Failures.Add("Timed out after ${TimeoutSec}s") }
    if ($ExitCode -ne 0) { $Failures.Add("Non-zero exit code: $ExitCode") }

    $ShotBytes = 0
    if ($ExpectShot) {
        $Png = Test-ValidPng $ShotPath
        $ShotBytes = $Png.Bytes
        if (-not $Png.Valid) {
            $Failures.Add("Invalid screenshot ($ShotPath): $($Png.Reason)")
        }
    }

    if ($Scenario.ContainsKey("Validate") -and $Scenario.Validate) {
        $CustomErrs = & $Scenario.Validate $AuditLines $Style3Map $PerfMap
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
    if ($Style3Map.ContainsKey("_Raw")) { Write-Host "  $($Style3Map['_Raw'])" }
    if ($PerfMap.ContainsKey("_Raw"))  { Write-Host "  $($PerfMap['_Raw'])" }
    if (-not $Passed) {
        foreach ($F in $Failures) { Write-Host "  FAILURE: $F" -ForegroundColor Red }
    }

    $SummaryLine = if ($PerfMap.ContainsKey("_Raw")) { $PerfMap["_Raw"] } elseif ($Style3Map.ContainsKey("_Raw")) { $Style3Map["_Raw"] } else { ($AuditLines | Select-Object -First 1) }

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
        PerfMap = $PerfMap
        MemStats = [pscustomobject]@{ WorkingSetMB = $MaxWs; PrivateMemMB = $MaxPriv; DedicatedVRAM_MB = $MaxDedVram }
    }
}

# ---------------------------------------------------------------------------
# Preflight Checks: Executable, Client Data Sync, Bundled PSO Cache
# ---------------------------------------------------------------------------

if (-not (Test-Path -LiteralPath $ExePath)) {
    throw "Packaged Win64 Shipping executable not found: $ExePath"
}

Ensure-Directory $OutputDir
Ensure-Directory $ShotsDir
Ensure-Directory $ScenarioLogsDir

$PreflightChecks = New-Object System.Collections.Generic.List[object]

# 1. sync_client_data.py --check
Write-Host "=== [Preflight 1] Client Data Sync Check ===" -ForegroundColor Cyan
$SyncOut = & $Ue5Python (Join-Path $ProjectRoot "Tools\sync_client_data.py") --check 2>&1
$SyncExit = $LASTEXITCODE
Write-Host ($SyncOut -join "`n")
$PreflightChecks.Add([pscustomobject]@{
    Name = "ClientDataSync_Check"
    Passed = ($SyncExit -eq 0)
    Detail = ($SyncOut -join " | ")
})

# 2. Bundled PSO Cache inside UEZEST-Windows.pak
Write-Host "=== [Preflight 2] Bundled PSO Cache in UEZEST-Windows.pak ===" -ForegroundColor Cyan
$PakPath = Join-Path $ProjectRoot "Packaged_Shipping\Windows\UEZEST\Content\Paks\UEZEST-Windows.pak"
$PsoOk = $false
$PsoDetail = "UnrealPak.exe or pak missing"
if ((Test-Path -LiteralPath $UnrealPakExe) -and (Test-Path -LiteralPath $PakPath)) {
    $PakList = & $UnrealPakExe $PakPath -List 2>&1
    $PsoLines = @($PakList | Select-String -Pattern "stable\.upipelinecache" | ForEach-Object { $_.ToString().Trim() })
    if ($PsoLines.Count -gt 0) {
        $PsoOk = $true
        $PsoDetail = $PsoLines -join "; "
    } else {
        $PsoDetail = "No *.stable.upipelinecache found inside UEZEST-Windows.pak"
    }
}
Write-Host "BundledPSO: $PsoOk | $PsoDetail"
$PreflightChecks.Add([pscustomobject]@{
    Name = "BundledPSOCache_InPak"
    Passed = $PsoOk
    Detail = $PsoDetail
})

# Backup GameUserSettings.ini
$IniExistedBefore = Test-Path -LiteralPath $IniPath
$IniBackupBytes = if (-not $SkipIniBackup -and $IniExistedBefore) { [System.IO.File]::ReadAllBytes($IniPath) } else { $null }

# ---------------------------------------------------------------------------
# Scenario Matrix (v4.2.0 M1-M5)
# ---------------------------------------------------------------------------

$Scenarios = @(
    # --- Group A: M1 Moods, Rain, Indoor Exclusion, Market ---
    @{
        Id = "M1_School01_Day"; Group = "M1_Env"; Title = "L_RanSchool01 Day (Mood=0, SkyAtmosphere+VolClouds, Grass+Flowers+Decals)"
        CliArgs = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestLightingMood=0", "-RanTestWeather=0", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $P)
            $E = @()
            if ((Get-AuditScalar $A @("IsIndoor") -1) -ne 0) { $E += "Expected IsIndoor=0" }
            if ((Get-AuditScalar $A @("LightingMood") -1) -ne 0) { $E += "Expected LightingMood=0" }
            if ((Get-AuditScalar $A @("Night") -1) -ne 0) { $E += "Expected Night=0" }
            if ((Get-AuditScalar $A @("GrassInstances") 0) -le 0) { $E += "Expected GrassInstances > 0" }
            if ((Get-AuditScalar $A @("FlowerInstances") 0) -le 0) { $E += "Expected FlowerInstances > 0" }
            if ((Get-AuditScalar $A @("VolClouds") 0) -ne 1) { $E += "Expected VolClouds=1" }
            if ((Get-AuditScalar $A @("VolSunShafts") 0) -ne 1) { $E += "Expected VolSunShafts=1" }
            if ((Get-AuditScalar $A @("Decals") 0) -le 0) { $E += "Expected Decals > 0" }
            if ((Get-AuditScalar $A @("WaterLumen") 0) -ne 1) { $E += "Expected WaterLumen=1" }
            return $E
        }
    },
    @{
        Id = "M1_School01_GoldenHour"; Group = "M1_Env"; Title = "L_RanSchool01 Golden Hour (Mood=1)"
        CliArgs = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestLightingMood=1", "-RanTestWeather=0", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $P)
            $E = @()
            if ((Get-AuditScalar $A @("LightingMood") -1) -ne 1) { $E += "Expected LightingMood=1" }
            if ((Get-AuditScalar $A @("Night") -1) -ne 0) { $E += "Expected Night=0" }
            if ((Get-AuditScalar $A @("VolSunShafts") 0) -ne 1) { $E += "Expected VolSunShafts=1" }
            return $E
        }
    },
    @{
        Id = "M1_School01_Night"; Group = "M1_Env"; Title = "L_RanSchool01 Night (Mood=2, WetRoad+NightEmissive+Lamps)"
        CliArgs = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestLightingMood=2", "-RanTestWeather=0", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $P)
            $E = @()
            if ((Get-AuditScalar $A @("LightingMood") -1) -ne 2) { $E += "Expected LightingMood=2" }
            if ((Get-AuditScalar $A @("Night") -1) -ne 1) { $E += "Expected Night=1" }
            if ((Get-AuditScalar $A @("WetRoadEnabled") 0) -ne 1) { $E += "Expected WetRoadEnabled=1" }
            if ((Get-AuditScalar $A @("VolSunShafts") -1) -ne 0) { $E += "Expected VolSunShafts=0 at night" }
            return $E
        }
    },
    @{
        Id = "M1_School01_Rain"; Group = "M1_Env"; Title = "L_RanSchool01 Weather Rain (-RanTestWeather=1)"
        CliArgs = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestLightingMood=0", "-RanTestWeather=1", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $P)
            $E = @()
            if ((Get-AuditScalar $A @("WeatherRain") -1) -ne 1) { $E += "Expected WeatherRain=1" }
            if ((Get-AuditScalar $A @("WetRoadEnabled") 0) -ne 1) { $E += "Expected WetRoadEnabled=1" }
            return $E
        }
    },
    @{
        Id = "M1_Indoor_innerzone_01"; Group = "M1_Env"; Title = "Indoor Exclusion Guard (innerzone_01, -RanTestWeather=1 forced OFF indoors)"
        CliArgs = @("-RanTestStyle3", "-RanTestMapStem=innerzone_01", "-RanTestLightingMood=0", "-RanTestWeather=1", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $P)
            $E = @()
            if ((Get-AuditScalar $A @("IsIndoor") -1) -ne 1) { $E += "Expected IsIndoor=1" }
            if ((Get-AuditScalar $A @("GrassInstances") -1) -ne 0) { $E += "Expected GrassInstances=0 indoors" }
            if ((Get-AuditScalar $A @("FlowerInstances") -1) -ne 0) { $E += "Expected FlowerInstances=0 indoors" }
            if ((Get-AuditScalar $A @("WetRoadEnabled") -1) -ne 0) { $E += "Expected WetRoadEnabled=0 indoors" }
            if ((Get-AuditScalar $A @("VolClouds") -1) -ne 0) { $E += "Expected VolClouds=0 indoors" }
            if ((Get-AuditScalar $A @("WeatherRain") -1) -ne 0) { $E += "Expected WeatherRain=0 indoors" }
            if ((Get-AuditScalar $A @("Decals") -1) -ne 0) { $E += "Expected Decals=0 indoors" }
            return $E
        }
    },
    @{
        Id = "M1_Market_Day"; Group = "M1_Env"; Title = "L_RanMarket Day (-RanTestMarket)"
        CliArgs = @("-RanTestMarket", "-RanTestLightingMood=0", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $P)
            $E = @()
            if ($A["MapStem"] -ne "mrm_tradezone_new") { $E += "Expected MapStem=mrm_tradezone_new, got '$($A['MapStem'])'" }
            if ((Get-AuditScalar $A @("LightingMood") -1) -ne 0) { $E += "Expected LightingMood=0" }
            return $E
        }
    },
    @{
        Id = "M1_Market_Night"; Group = "M1_Env"; Title = "L_RanMarket Night (-RanTestMarket -RanTestLightingMood=2)"
        CliArgs = @("-RanTestMarket", "-RanTestLightingMood=2", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $P)
            $E = @()
            if ($A["MapStem"] -ne "mrm_tradezone_new") { $E += "Expected MapStem=mrm_tradezone_new, got '$($A['MapStem'])'" }
            if ((Get-AuditScalar $A @("Night") -1) -ne 1) { $E += "Expected Night=1" }
            return $E
        }
    },

    # --- Group B: M2 Character Beauty, 7 Weapons, Auras, 4 Bosses, CharSelect, PhotoMode, NPC DoF ---
    @{
        Id = "M2_CharSelect_Studio"; Group = "M2_Hero"; Title = "3D CharSelect Studio Showcase (-RanTestCharSelect)"
        CliArgs = @("-RanTestCharSelect", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = { param($Lines, $A, $P) return @() }
    },
    @{
        Id = "M2_Male_Sword_Plus9"; Group = "M2_Hero"; Title = "Male CloseUp + Hero Sword + +9 Gold Aura"
        CliArgs = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestCloseUp", "-RanTestArmor", "-RanTestWeapon=1", "-RanTestGrade=9", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $P)
            $E = @()
            if ((Get-AuditScalar $A @("CharRim") 0) -ne 1) { $E += "Expected CharRim=1" }
            return $E
        }
    },
    @{
        Id = "M2_Male_Glove_Plus7"; Group = "M2_Hero"; Title = "Male CloseUp + Hero Glove (Weapon=0) + +7 Cyan Aura"
        CliArgs = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestCloseUp", "-RanTestArmor", "-RanTestWeapon=0", "-RanTestGrade=7", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = { param($Lines, $A, $P) return @() }
    },
    @{
        Id = "M2_Male_Bow_Plus9"; Group = "M2_Hero"; Title = "Male CloseUp + Hero Bow (Weapon=2) + +9 Gold Aura"
        CliArgs = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestCloseUp", "-RanTestArmor", "-RanTestWeapon=2", "-RanTestGrade=9", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = { param($Lines, $A, $P) return @() }
    },
    @{
        Id = "M2_Male_Staff_Plus11"; Group = "M2_Hero"; Title = "Male CloseUp + Hero Staff (Weapon=3) + +11 Crimson Aura"
        CliArgs = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestCloseUp", "-RanTestArmor", "-RanTestWeapon=3", "-RanTestGrade=11", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = { param($Lines, $A, $P) return @() }
    },
    @{
        Id = "M2_Male_Gun_Plus7"; Group = "M2_Hero"; Title = "Male CloseUp + Hero Gun (Weapon=4) + +7 Cyan Aura"
        CliArgs = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestCloseUp", "-RanTestArmor", "-RanTestWeapon=4", "-RanTestGrade=7", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = { param($Lines, $A, $P) return @() }
    },
    @{
        Id = "M2_Male_Scythe_Plus11"; Group = "M2_Hero"; Title = "Male CloseUp + Hero Scythe (Weapon=5) + +11 Crimson Aura"
        CliArgs = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestCloseUp", "-RanTestArmor", "-RanTestWeapon=5", "-RanTestGrade=11", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = { param($Lines, $A, $P) return @() }
    },
    @{
        Id = "M2_Male_Dagger_Plus15"; Group = "M2_Hero"; Title = "Male CloseUp + Hero Dagger (Weapon=6) + +15 Solar Aura"
        CliArgs = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestCloseUp", "-RanTestArmor", "-RanTestWeapon=6", "-RanTestGrade=15", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = { param($Lines, $A, $P) return @() }
    },
    @{
        Id = "M2_Female_CharIdx0_Plus15"; Group = "M2_Hero"; Title = "Female CloseUp (jv111 CharIdx=0 Gnngng) + Hair + +15 Solar Aura"
        Accounts = @("jv111")
        CliArgs = @("-RanAutoTest", "-RanUser=jv111", "-RanPass=123456", "-RanTestCharIdx=0", "-RanTestCloseUp", "-RanTestArmor", "-RanTestWeapon=1", "-RanTestGrade=15", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $P)
            $E = @()
            if ((Get-AuditScalar $A @("CharRim") 0) -ne 1) { $E += "Expected CharRim=1 on Female live close-up" }
            return $E
        }
    },
    @{
        Id = "M2_Boss_s_gum_boss01"; Group = "M2_Boss"; Title = "Hero Boss s_gum_boss01"
        CliArgs = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestBossMesh=s_gum_boss01", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = { param($Lines, $A, $P) return @() }
    },
    @{
        Id = "M2_Boss_s_mob_boss_goldloaner"; Group = "M2_Boss"; Title = "Hero Boss s_mob_boss_goldloaner"
        CliArgs = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestBossMesh=s_mob_boss_goldloaner", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = { param($Lines, $A, $P) return @() }
    },
    @{
        Id = "M2_Boss_s_mob_event_jokerboss"; Group = "M2_Boss"; Title = "Hero Boss s_mob_event_jokerboss"
        CliArgs = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestBossMesh=s_mob_event_jokerboss", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = { param($Lines, $A, $P) return @() }
    },
    @{
        Id = "M2_Boss_mob_boss_scarface"; Group = "M2_Boss"; Title = "Hero Boss mob_boss_scarface"
        CliArgs = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestBossMesh=mob_boss_scarface", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = { param($Lines, $A, $P) return @() }
    },
    @{
        Id = "M2_PhotoMode_F9"; Group = "M2_Hero"; Title = "Photo Mode F9 (-RanTestPhotoMode)"
        CliArgs = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestCloseUp", "-RanTestArmor", "-RanTestWeapon=1", "-RanTestGrade=9", "-RanTestPhotoMode", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = { param($Lines, $A, $P) return @() }
    },
    @{
        Id = "M2_NpcTalk_SoftDoF"; Group = "M2_Hero"; Title = "NPC Talk + Soft DoF (-RanTestNpcTalk -RanTestCloseUp)"
        CliArgs = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestNpcParity", "-RanTestNpcTalk", "-RanTestCloseUp", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $P)
            $E = @()
            if ((Get-AuditScalar $A @("NpcDof") 0) -ne 1) { $E += "Expected NpcDof=1" }
            $ParityLines = @($Lines | Where-Object { $_ -match '\[NpcParityAudit\]' })
            if ($ParityLines.Count -lt 4) { $E += "Expected >= 4 [NpcParityAudit] lines, got $($ParityLines.Count)" }
            return $E
        }
    },

    # --- Group C: M3 Combat VFX, M4 UI Themes & Panels ---
    @{
        Id = "M3_Vfx_CombatFeel"; Group = "M3_Combat"; Title = "10 Niagara VFX + Weapon Trail + Lights<=4 + Decals<=16 + HitFlash + CritShake"
        CliArgs = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestVfx", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $P)
            $E = @()
            $S5 = $Lines | Where-Object { $_ -match '\[Step5VfxAudit\]' } | Select-Object -First 1
            if (-not $S5) { $E += "Missing [Step5VfxAudit]" }
            else {
                if ($S5 -notmatch 'NiagaraLoaded=10/10') { $E += "Expected NiagaraLoaded=10/10 in $S5" }
                if ($S5 -notmatch 'UserParamOverrideOK=1') { $E += "Expected UserParamOverrideOK=1 in $S5" }
            }
            $M3 = $Lines | Where-Object { $_ -match '\[M3VfxAudit\]' } | Select-Object -First 1
            if (-not $M3) { $E += "Missing [M3VfxAudit]" }
            else {
                if ($M3 -notmatch 'TrailActive=1') { $E += "Expected TrailActive=1 in $M3" }
                if ($M3 -notmatch 'SkillLights=([1-4])/4') { $E += "Expected SkillLights=1..4/4 in $M3" }
                if ($M3 -notmatch 'ImpactDecals=([1-9]|1[0-6])/16') { $E += "Expected ImpactDecals=1..16/16 in $M3" }
                if ($M3 -notmatch 'HitFlashApplied=1') { $E += "Expected HitFlashApplied=1 in $M3" }
                if ($M3 -notmatch 'CritShakeTriggered=1') { $E += "Expected CritShakeTriggered=1 in $M3" }
            }
            return $E
        }
    },
    @{
        Id = "M4_UiTheme_0_Classic"; Group = "M4_UI"; Title = "UI Theme 0 (Classic RAN) + Settings [O]"
        CliArgs = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestUiTheme=0", "-RanTestShowSettings", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $P)
            if ((Get-AuditScalar $A @("UiTheme") -1) -ne 0) { return @("Expected UiTheme=0") }
            return @()
        }
    },
    @{
        Id = "M4_UiTheme_1_Soft"; Group = "M4_UI"; Title = "UI Theme 1 (Soft/Modern Translucent) + Settings [O]"
        CliArgs = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestUiTheme=1", "-RanTestShowSettings", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $P)
            if ((Get-AuditScalar $A @("UiTheme") -1) -ne 1) { return @("Expected UiTheme=1") }
            return @()
        }
    },
    @{
        Id = "M4_Panels_core1"; Group = "M4_UI"; Title = "Parity Panels Page=core1 ([I] [C] [K])"
        CliArgs = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestPanels", "-RanTestPanelsPage=core1", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $P)
            if (-not ($Lines | Where-Object { $_ -match '\[Step7ParityAudit\]' })) { return @("Missing [Step7ParityAudit] for core1") }
            return @()
        }
    },
    @{
        Id = "M4_Panels_core2"; Group = "M4_UI"; Title = "Parity Panels Page=core2 ([T] [M] [B])"
        CliArgs = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestPanels", "-RanTestPanelsPage=core2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $P)
            if (-not ($Lines | Where-Object { $_ -match '\[Step7ParityAudit\]' })) { return @("Missing [Step7ParityAudit] for core2") }
            return @()
        }
    },
    @{
        Id = "M4_Panels_shop"; Group = "M4_UI"; Title = "Parity Panels Page=shop (CrowSale/NPC Shop)"
        CliArgs = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestPanels", "-RanTestPanelsPage=shop", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $P)
            if (-not ($Lines | Where-Object { $_ -match '\[Step7ParityAudit\]' })) { return @("Missing [Step7ParityAudit] for shop") }
            return @()
        }
    },
    @{
        Id = "M4_Panels_menu"; Group = "M4_UI"; Title = "Parity Panels Page=menu ([G] Guild / [P] Party / [L] Friend)"
        CliArgs = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestPanels", "-RanTestPanelsPage=menu", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $P)
            if (-not ($Lines | Where-Object { $_ -match '\[Step7ParityAudit\]' })) { return @("Missing [Step7ParityAudit] for menu") }
            return @()
        }
    },

    # --- Group D: M4 1080p PerfBench (Low..Epic) + Grass=0 at Low + INI Persistence ---
    @{
        Id = "M4_PerfBench_0_Low"; Group = "M4_PerfBench"; Title = "1080p PerfBench Preset 0 (Low: Grass=0, VolClouds=0, VolSun=0)"
        ExpectShot = $false; SamplePerf = $true
        PreRun = { Set-IniV420Profile -TargetIniPath $IniPath -QualityPreset 0 -VSync $false }
        CliArgs = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestPerfBench", "-RanTestGraphicsPreset=0", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed", "-NoVSync")
        Validate = {
            param($Lines, $A, $P)
            $E = @()
            if ((Get-AuditScalar $A @("Preset") -1) -ne 0) { $E += "Expected Preset=0" }
            if ((Get-AuditScalar $A @("GrassInstances") -1) -ne 0) { $E += "Expected GrassInstances=0 at Low Preset" }
            if ((Get-AuditScalar $A @("VolClouds") -1) -ne 0) { $E += "Expected VolClouds=0 at Low Preset" }
            if ((Get-AuditScalar $A @("VolSunShafts") -1) -ne 0) { $E += "Expected VolSunShafts=0 at Low Preset" }
            if (-not $P.ContainsKey("FPS")) { $E += "Missing [PerfBench] telemetry" }
            return $E
        }
    },
    @{
        Id = "M4_PerfBench_1_Medium"; Group = "M4_PerfBench"; Title = "1080p PerfBench Preset 1 (Medium)"
        ExpectShot = $false; SamplePerf = $true
        PreRun = { Set-IniV420Profile -TargetIniPath $IniPath -QualityPreset 1 -VSync $false }
        CliArgs = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestPerfBench", "-RanTestGraphicsPreset=1", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed", "-NoVSync")
        Validate = {
            param($Lines, $A, $P)
            $E = @()
            if ((Get-AuditScalar $A @("Preset") -1) -ne 1) { $E += "Expected Preset=1" }
            if ((Get-AuditScalar $A @("GrassInstances") 0) -le 0) { $E += "Expected GrassInstances > 0 at Medium" }
            if (-not $P.ContainsKey("FPS")) { $E += "Missing [PerfBench] telemetry" }
            return $E
        }
    },
    @{
        Id = "M4_PerfBench_2_High"; Group = "M4_PerfBench"; Title = "1080p PerfBench Preset 2 (High)"
        ExpectShot = $false; SamplePerf = $true
        PreRun = { Set-IniV420Profile -TargetIniPath $IniPath -QualityPreset 2 -VSync $false }
        CliArgs = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestPerfBench", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed", "-NoVSync")
        Validate = {
            param($Lines, $A, $P)
            $E = @()
            if ((Get-AuditScalar $A @("Preset") -1) -ne 2) { $E += "Expected Preset=2" }
            if ((Get-AuditScalar $A @("GrassInstances") 0) -le 0) { $E += "Expected GrassInstances > 0 at High" }
            if (-not $P.ContainsKey("FPS")) { $E += "Missing [PerfBench] telemetry" }
            elseif ((Get-AuditScalar $P @("FPS") 0) -lt 60.0) { $E += "Expected >= 60 FPS @ 1080p High, got $($P['FPS'])" }
            return $E
        }
    },
    @{
        Id = "M4_PerfBench_3_Epic"; Group = "M4_PerfBench"; Title = "1080p PerfBench Preset 3 (Epic)"
        ExpectShot = $false; SamplePerf = $true
        PreRun = { Set-IniV420Profile -TargetIniPath $IniPath -QualityPreset 3 -VSync $false }
        CliArgs = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestPerfBench", "-RanTestGraphicsPreset=3", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed", "-NoVSync")
        Validate = {
            param($Lines, $A, $P)
            $E = @()
            if ((Get-AuditScalar $A @("Preset") -1) -ne 3) { $E += "Expected Preset=3" }
            if ((Get-AuditScalar $A @("GrassInstances") 0) -le 0) { $E += "Expected GrassInstances > 0 at Epic" }
            if (-not $P.ContainsKey("FPS")) { $E += "Missing [PerfBench] telemetry" }
            return $E
        }
    },
    @{
        Id = "M4_INI_Persistence_Pass1"; Group = "M4_INI"; Title = "INI Persistence Pass 1 (Mood=1, Rain=1, UiTheme=1, Grass=0, Preset=1)"
        PreRun = {
            Set-IniV420Profile -TargetIniPath $IniPath -QualityPreset 1 -LightingMood 1 -WeatherRain $true -CloudShadows $false -CharRimAndDof $false -CombatShake $false -UiTheme 1 -GrassFoliage $false -WetRoadPbr $true -MagicCircleVfx $true -VolumetricSun $false
        }
        CliArgs = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $P)
            $E = @()
            if ((Get-AuditScalar $A @("Preset") -1) -ne 1) { $E += "Expected INI Preset=1" }
            if ((Get-AuditScalar $A @("LightingMood") -1) -ne 1) { $E += "Expected INI LightingMood=1" }
            if ((Get-AuditScalar $A @("WeatherRain") -1) -ne 1) { $E += "Expected INI WeatherRain=1" }
            if ((Get-AuditScalar $A @("UiTheme") -1) -ne 1) { $E += "Expected INI UiTheme=1" }
            if ((Get-AuditScalar $A @("GrassInstances") -1) -ne 0) { $E += "Expected INI GrassInstances=0" }
            if ((Get-AuditScalar $A @("VolClouds") -1) -ne 0) { $E += "Expected INI VolClouds=0" }
            if ((Get-AuditScalar $A @("CharRim") -1) -ne 0) { $E += "Expected INI CharRim=0" }
            if ((Get-AuditScalar $A @("CombatShake") -1) -ne 0) { $E += "Expected INI CombatShake=0" }
            return $E
        }
    },
    @{
        Id = "M4_INI_Persistence_Pass2_Reload"; Group = "M4_INI"; Title = "INI Persistence Pass 2 (Restart Reload)"
        CliArgs = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestStyle3Audit", "-RanMuteAudio", "-ResX=1920", "-ResY=1080", "-Windowed")
        Validate = {
            param($Lines, $A, $P)
            $E = @()
            if ((Get-AuditScalar $A @("Preset") -1) -ne 1) { $E += "Expected reloaded INI Preset=1" }
            if ((Get-AuditScalar $A @("LightingMood") -1) -ne 1) { $E += "Expected reloaded INI LightingMood=1" }
            if ((Get-AuditScalar $A @("WeatherRain") -1) -ne 1) { $E += "Expected reloaded INI WeatherRain=1" }
            if ((Get-AuditScalar $A @("UiTheme") -1) -ne 1) { $E += "Expected reloaded INI UiTheme=1" }
            if ((Get-AuditScalar $A @("GrassInstances") -1) -ne 0) { $E += "Expected reloaded INI GrassInstances=0" }
            return $E
        }
    },

    # --- Group E: M5 74/74 Map Sweep & Live QA ---
    @{
        Id = "M5_MapSweepAll_74"; Group = "M5_Gate"; Title = "74/74 MapSweepAll (Fallback=0, IndoorGrassViolations=0, IndoorPoleViolations=0)"
        ExpectShot = $false; PollLogFile = "RanMapSweep.txt"; PollPattern = '\[RanMapSweep\] COMPLETE'; Timeout = 180
        PreRun = { Set-IniV420Profile -TargetIniPath $IniPath -QualityPreset 2 }
        CliArgs = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestMapSweep", "-RanTestMapSweepAll", "-RanTestLightingMood=2", "-RanTestGraphicsPreset=2", "-RanMuteAudio", "-ResX=1280", "-ResY=720", "-Windowed")
        Validate = {
            param($Lines, $A, $P)
            $E = @()
            $Comp = $Lines | Where-Object { $_ -match '\[RanMapSweep\] COMPLETE' } | Select-Object -First 1
            if (-not $Comp) { return @("Missing [RanMapSweep] COMPLETE") }
            if ($Comp -notmatch 'LoadedOK=74') { $E += "Expected LoadedOK=74 in $Comp" }
            if ($Comp -notmatch 'FallbackCount=0') { $E += "Expected FallbackCount=0 in $Comp" }
            if ($Comp -notmatch 'IndoorPoleViolations=0') { $E += "Expected IndoorPoleViolations=0 in $Comp" }
            if ($Comp -notmatch 'IndoorGrassViolations=0') { $E += "Expected IndoorGrassViolations=0 in $Comp" }
            return $E
        }
    },
    @{
        Id = "M5_Live_Quickbar_Verify"; Group = "M5_Live"; Title = "Live Quickbar Sync Verify (jv111 CharIdx=1)"
        Accounts = @("jv111"); ExpectShot = $false; PollLogFile = "RanStep6Quickbar.txt"; PollPattern = '\[Step6QuickbarVerify\]'; Timeout = 75
        CliArgs = @("-RanAutoTest", "-RanUser=jv111", "-RanPass=123456", "-RanTestCharIdx=1", "-RanTestQuickbar", "-RanTestQuickbarMode=verify", "-RanMuteAudio", "-ResX=1280", "-ResY=720", "-Windowed")
        Validate = {
            param($Lines, $A, $P)
            $Line = $Lines | Where-Object { $_ -match '\[Step6QuickbarVerify\]' } | Select-Object -First 1
            if (-not $Line) { return @("Missing [Step6QuickbarVerify] line") }
            if ($Line -notmatch 'Mode=verify PASS') { return @("Quickbar verify failed: $Line") }
            return @()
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
    Set-IniV420Profile -TargetIniPath $IniPath -QualityPreset 2 -VSync $false

    foreach ($Sc in $Scenarios) {
        $Res = Invoke-V420Scenario -Scenario $Sc
        $null = $Results.Add($Res)
        if ($StopOnFailure -and -not $Res.Passed) {
            Write-Warning "Stopping early due to -StopOnFailure."
            break
        }
    }

    # --- M5_Live_Step10_2Account_QA (jv111 host + jv222 guest, simultaneous dual client) ---
    $RunStep10 = (-not $SkipLiveServer) -and ((-not $FilterScenarios) -or ($FilterScenarios.Count -eq 0) -or ($FilterScenarios -match 'Step10|M5_Live'))
    if ($RunStep10) {
        Write-Host ""
        Write-Host "=== [M5_Live_Step10_2Account_QA] Dual-Account Live QA (jv111 host + jv222 guest) ===" -ForegroundColor Cyan
        Wait-AccountCooldown -AccountId "jv111" -MinSpacingSec 68
        Wait-AccountCooldown -AccountId "jv222" -MinSpacingSec 68

        Stop-LingeringUezest
        Clear-AuditLogs
        Set-IniV420Profile -TargetIniPath $IniPath -QualityPreset 2 -VSync $false

        $Sw10 = [System.Diagnostics.Stopwatch]::StartNew()
        $HostArgs = "-RanAutoTest -RanUser=jv111 -RanPass=123456 -RanTestCharIdx=1 -RanTestStep10 -RanQaRole=host -RanMuteAudio -ResX=1280 -ResY=720 -Windowed"
        $GuestArgs = "-RanAutoTest -RanUser=jv222 -RanPass=123456 -RanTestCharIdx=0 -RanTestStep10 -RanQaRole=guest -RanMuteAudio -ResX=1280 -ResY=720 -Windowed"

        $HostProc = Start-Process -FilePath $ExePath -ArgumentList $HostArgs -WorkingDirectory (Split-Path -Parent $ExePath) -PassThru
        Start-Sleep -Milliseconds 1200
        $GuestProc = Start-Process -FilePath $ExePath -ArgumentList $GuestArgs -WorkingDirectory (Split-Path -Parent $ExePath) -PassThru

        $HostAuditPath = Join-Path $LocalLogsDir "RanStep10Audit_host.txt"
        $GuestAuditPath = Join-Path $LocalLogsDir "RanStep10Audit_guest.txt"
        $HostCmdPath = Join-Path $LocalLogsDir "RanStep10Cmd_host.txt"
        $GuestCmdPath = Join-Path $LocalLogsDir "RanStep10Cmd_guest.txt"

        $BothReady = $false
        $Step10Failures = New-Object System.Collections.Generic.List[string]
        try {
            while ($Sw10.Elapsed.TotalSeconds -lt 45) {
                Start-Sleep -Milliseconds 700
                $HReady = (Test-Path -LiteralPath $HostAuditPath) -and ((Get-Content -LiteralPath $HostAuditPath -ErrorAction SilentlyContinue) -match 'DRIVER_READY')
                $GReady = (Test-Path -LiteralPath $GuestAuditPath) -and ((Get-Content -LiteralPath $GuestAuditPath -ErrorAction SilentlyContinue) -match 'DRIVER_READY')
                if ($HReady -and $GReady) { $BothReady = $true; break }
            }

            if ($BothReady) {
                [System.IO.File]::WriteAllLines($HostCmdPath, @("STATUS", "TARGET_NPC", "OPEN_SHOP market", "CLOSE_PANELS"), (New-Object System.Text.UTF8Encoding($false)))
                [System.IO.File]::WriteAllLines($GuestCmdPath, @("STATUS", "UI_SHOW inventory", "CLOSE_PANELS"), (New-Object System.Text.UTF8Encoding($false)))
                Start-Sleep -Seconds 4
            } else {
                $Step10Failures.Add("Both clients did not report DRIVER_READY within 45s")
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

        $S10Lines = @(Read-AllAuditLines)
        $S10LogOut = Join-Path $ScenarioLogsDir "M5_Live_Step10_2Account_QA.log"
        [System.IO.File]::WriteAllLines($S10LogOut, [string[]]$S10Lines, (New-Object System.Text.UTF8Encoding($false)))

        $HStatusOk = @($S10Lines | Where-Object { $_ -match 'CMD_OK STATUS Role=host' }).Count -ge 1
        $GStatusOk = @($S10Lines | Where-Object { $_ -match 'CMD_OK STATUS Role=guest' }).Count -ge 1
        if (-not $HStatusOk) { $Step10Failures.Add("Missing CMD_OK STATUS Role=host") }
        if (-not $GStatusOk) { $Step10Failures.Add("Missing CMD_OK STATUS Role=guest") }

        $S10Pass = ($Step10Failures.Count -eq 0)
        Write-Host "[$(if ($S10Pass) { 'PASS' } else { 'FAIL' })] M5_Live_Step10_2Account_QA | Time=$([math]::Round($Sw10.Elapsed.TotalSeconds,2))s" -ForegroundColor $(if ($S10Pass) { 'Green' } else { 'Red' })
        foreach ($L in ($S10Lines | Where-Object { $_ -match 'DRIVER_READY|CMD_OK' })) { Write-Host "  $L" }
        foreach ($F in $Step10Failures) { Write-Host "  FAILURE: $F" -ForegroundColor Red }

        $null = $Results.Add([pscustomobject]@{
            Id = "M5_Live_Step10_2Account_QA"
            Group = "M5_Live"
            Title = "2-Account Live QA (jv111 host + jv222 guest)"
            Skipped = $false
            Passed = $S10Pass
            ExitCode = if ($S10Pass) { 0 } else { 1 }
            TimedOut = $false
            DurationSec = [math]::Round($Sw10.Elapsed.TotalSeconds, 2)
            ScreenshotPath = ""
            ScreenshotBytes = 0
            LogPath = $S10LogOut
            SummaryLine = ($S10Lines | Where-Object { $_ -match 'DRIVER_READY' } | Select-Object -First 2) -join " | "
            Failures = $Step10Failures.ToArray()
            AuditMap = @{}
            PerfMap = @{}
            MemStats = $null
        })
    }

    # --- Cross-Run Grass & PerfBench Matrix Assertions ---
    $PerfIds = @("M4_PerfBench_0_Low", "M4_PerfBench_1_Medium", "M4_PerfBench_2_High", "M4_PerfBench_3_Epic")
    $PMap = @{}
    foreach ($PerfId in $PerfIds) {
        $Found = $Results | Where-Object { $_.Id -eq $PerfId } | Select-Object -First 1
        if ($Found) { $PMap[$PerfId] = $Found }
    }
    if ($PMap.Count -eq 4) {
        $G = @($PerfIds | ForEach-Object { Get-AuditScalar $PMap[$_].AuditMap @("GrassInstances") -1 })
        $GrassMatrixOk = ($G[0] -eq 0) -and ($G[0] -lt $G[1]) -and ($G[1] -lt $G[2]) -and ($G[2] -lt $G[3])
        $CrossChecks.Add([pscustomobject]@{
            Name = "GrassInstances_ZeroLow_StrictlyIncreasing"
            Passed = $GrassMatrixOk
            Detail = "Low=$($G[0]) == 0 < Med=$($G[1]) < High=$($G[2]) < Epic=$($G[3])"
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
    Version = "4.2.0"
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
$Md.Add("# UEZEST v4.2.0 Win64 Shipping Verification Report")
$Md.Add("")
$Md.Add("- **Timestamp (UTC):** $($Summary.TimestampUtc)")
$Md.Add("- **Executable:** ``$ExePath``")
$Md.Add("- **Overall Result:** **$(if ($OverallPass) { 'PASS' } else { 'FAIL' })** ($PassedCount / $Total scenarios passed, $FailedPre preflight failures, $FailedCross cross-run failures)")
$Md.Add("")
$Md.Add("## Preflight Checks")
$Md.Add("")
$Md.Add("| Check | Result | Detail |")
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
Write-Host "UEZEST v4.2.0 Verification Summary: $(if ($OverallPass) { 'PASS' } else { 'FAIL' }) ($PassedCount/$Total passed, PreFail=$FailedPre, CrossFail=$FailedCross)" -ForegroundColor $(if ($OverallPass) { 'Green' } else { 'Red' })
Write-Host "Report JSON: $JsonPath"
Write-Host "Report MD  : $MdPath"
Write-Host "Screenshots: $ShotsDir"
Write-Host "============================================================"

if (-not $OverallPass) { exit 1 }
exit 0
