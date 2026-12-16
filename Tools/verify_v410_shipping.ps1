<#
.SYNOPSIS
    UEZEST v4.1.0 Automated Win64 Shipping Black-Box Verification Harness (R1-R5).

.DESCRIPTION
    Executes Packaged Win64 Shipping (UEZEST-Win64-Shipping.exe) across deterministic
    R1 visual parity, R2 3D grass/foliage + indoor exclusion, R3 wet road PBR,
    R4 glowing magic circle + 3D sparks + volumetric sun, and R5 [O] toggles,
    Low-Epic preset matrix, and INI persistence scenarios.

    Saves deterministic PNG screenshots, extracted audit logs, report.json, and
    report.md under Saved\Verify_v410\ (or -OutputDir).

.NOTES
    Does NOT modify any source files or D:\Juver2010\* read-only references.
    Backs up and restores %LOCALAPPDATA%\UEZEST\Saved\Config\Windows\GameUserSettings.ini.
#>

[CmdletBinding()]
param(
    [string]$ProjectRoot = "",
    [string]$ExePath = "",
    [string]$OutputDir = "",
    [int]$TimeoutSeconds = 90,
    [string[]]$FilterScenarios = @(),
    [switch]$SkipIniBackup,
    [switch]$StopOnFailure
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
    $OutputDir = Join-Path $ProjectRoot "Saved\Verify_v410"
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

# ---------------------------------------------------------------------------
# Helpers: Process Hygiene, INI Backup/Restore, Log & Screenshot Collection
# ---------------------------------------------------------------------------

function Stop-LingeringUezest {
    $Names = @("UEZEST-Win64-Shipping", "UEZEST")
    foreach ($Name in $Names) {
        $Procs = Get-Process -Name $Name -ErrorAction SilentlyContinue
        foreach ($P in $Procs) {
            try {
                Write-Host "[Hygiene] Stopping lingering process $($P.ProcessName) (PID $($P.Id))..."
                Stop-Process -Id $P.Id -Force -ErrorAction SilentlyContinue
            } catch {
                # Ignore already exited
            }
        }
    }
    Start-Sleep -Milliseconds 300
}

function Ensure-CleanDirectory([string]$DirPath) {
    if (-not (Test-Path -LiteralPath $DirPath)) {
        New-Item -ItemType Directory -Path $DirPath -Force | Out-Null
    }
}

function Get-CandidateLogFiles {
    $Candidates = New-Object System.Collections.Generic.List[string]
    foreach ($Dir in @($LocalLogsDir, $PackagedSavedLogsDir)) {
        if (Test-Path -LiteralPath $Dir) {
            foreach ($FileName in @("UEZEST.log", "RanStyle3Audit.txt", "RanStep9Audit.txt")) {
                $Full = Join-Path $Dir $FileName
                $Candidates.Add($Full)
            }
        } else {
            foreach ($FileName in @("UEZEST.log", "RanStyle3Audit.txt")) {
                $Candidates.Add((Join-Path $Dir $FileName))
            }
        }
    }
    return ($Candidates | Select-Object -Unique)
}

function Get-FileOffsetSnapshot([string[]]$Paths) {
    $Map = @{}
    foreach ($P in $Paths) {
        if (Test-Path -LiteralPath $P) {
            $Item = Get-Item -LiteralPath $P -ErrorAction SilentlyContinue
            if ($Item) {
                $Map[$P] = @{
                    Length = [int64]$Item.Length
                    LastWriteUtc = $Item.LastWriteTimeUtc
                }
                continue
            }
        }
        $Map[$P] = @{
            Length = [int64]0
            LastWriteUtc = [datetime]::MinValue
        }
    }
    return $Map
}

function Read-NewLogLines([string[]]$Paths, [hashtable]$BeforeSnapshot) {
    $Lines = New-Object System.Collections.Generic.List[string]
    foreach ($P in $Paths) {
        if (-not (Test-Path -LiteralPath $P)) {
            continue
        }
        $Item = Get-Item -LiteralPath $P -ErrorAction SilentlyContinue
        if (-not $Item -or $Item.Length -le 0) {
            continue
        }

        $Prev = $BeforeSnapshot[$P]
        $StartOffset = [int64]0
        if ($Item.Name -ne "RanStyle3Audit.txt" -and $Prev -and $Item.Length -ge $Prev.Length -and $Prev.Length -gt 0) {
            # For append-only logs (UEZEST.log), read only newly appended slice; RanStyle3Audit.txt is overwritten per run.
            $StartOffset = $Prev.Length
        }

        try {
            $Fs = [System.IO.File]::Open($P, [System.IO.FileMode]::Open, [System.IO.FileAccess]::Read, [System.IO.FileShare]::ReadWrite)
            try {
                if ($StartOffset -gt 0 -and $StartOffset -lt $Fs.Length) {
                    $null = $Fs.Seek($StartOffset, [System.IO.SeekOrigin]::Begin)
                } elseif ($StartOffset -ge $Fs.Length -and $Item.LastWriteTimeUtc -eq $Prev.LastWriteUtc) {
                    continue
                }
                $Reader = New-Object System.IO.StreamReader($Fs, [System.Text.Encoding]::UTF8, $true)
                try {
                    while (-not $Reader.EndOfStream) {
                        $Line = $Reader.ReadLine()
                        if ($null -ne $Line) {
                            $Lines.Add("[$($Item.Name)] $Line")
                        }
                    }
                } finally {
                    $Reader.Dispose()
                }
            } finally {
                $Fs.Dispose()
            }
        } catch {
            Write-Warning "Failed to read log file '$P': $_"
        }
    }
    return $Lines.ToArray()
}

function Parse-Style3AuditLines([string[]]$LogLines) {
    $Matched = New-Object System.Collections.Generic.List[hashtable]
    foreach ($RawLine in $LogLines) {
        if ($RawLine -notmatch '\[Style3Audit\]') {
            continue
        }
        $Idx = $RawLine.IndexOf('[Style3Audit]')
        $Payload = $RawLine.Substring($Idx + '[Style3Audit]'.Length).Trim()
        $Parsed = @{
            _Raw = $RawLine
        }

        # Parse Key=Value tokens (supports values like VolFog=1(4500) or MapStem=w_school_01)
        $KvMatches = [regex]::Matches($Payload, '([A-Za-z0-9_]+)=([^\s]+)')
        foreach ($M in $KvMatches) {
            $Key = $M.Groups[1].Value
            $Val = $M.Groups[2].Value
            $Parsed[$Key] = $Val
        }
        if ($Parsed.ContainsKey("MapStem")) {
            $Matched.Add($Parsed)
        }
    }
    return $Matched.ToArray()
}

function Assert-NpcParityAudit([string[]]$LogLines, [int]$MinNpcCount = 4) {
    $Errs = @()
    $NpcLines = @($LogLines | Where-Object { $_ -match '\[NpcParityAudit\]' })
    if ($NpcLines.Count -lt $MinNpcCount) {
        $Errs += "Expected >= $MinNpcCount [NpcParityAudit] lines, found $($NpcLines.Count)"
        return $Errs
    }
    foreach ($Line in $NpcLines) {
        $Stem = if ($Line -match 'Stem=([^\s]+)') { $Matches[1] } else { "unknown" }
        if ($Line -match 'SpineUpZ=([+-]?\d+(?:\.\d+)?)') {
            $SpineUpZ = [double]$Matches[1]
            if ($SpineUpZ -lt 0.70) {
                $Errs += "NPC '$Stem' not upright: SpineUpZ=$SpineUpZ < 0.70"
            }
        } else {
            $Errs += "NPC '$Stem' missing SpineUpZ in [NpcParityAudit]"
        }
        if ($Line -match 'HeightUE=([+-]?\d+(?:\.\d+)?)') {
            $HeightUE = [double]$Matches[1]
            if ($HeightUE -lt 60.0 -or $HeightUE -gt 145.0) {
                $Errs += "NPC '$Stem' HeightUE=$HeightUE out of humanoid bounds [60, 145]"
            }
        } else {
            $Errs += "NPC '$Stem' missing HeightUE in [NpcParityAudit]"
        }
    }
    return $Errs
}

function Get-AuditScalar([hashtable]$Audit, [string[]]$Keys, [double]$DefaultValue = [double]::NaN) {
    if (-not $Audit) { return $DefaultValue }
    foreach ($K in $Keys) {
        if ($Audit.ContainsKey($K)) {
            $Raw = [string]$Audit[$K]
            # Handle composite values like 1(4500) -> extract parenthesized distance if checking VolFogDist, or leading int
            if ($Raw -match '^([+-]?\d+(?:\.\d+)?)\(([+-]?\d+(?:\.\d+)?)\)$') {
                return [double]$Matches[2]
            }
            if ($Raw -match '^([+-]?\d+(?:\.\d+)?)') {
                return [double]$Matches[1]
            }
            if ($Raw -match '^(true|yes|on)$') { return 1.0 }
            if ($Raw -match '^(false|no|off)$') { return 0.0 }
        }
    }
    return $DefaultValue
}

function Get-AuditString([hashtable]$Audit, [string[]]$Keys, [string]$DefaultValue = "") {
    if (-not $Audit) { return $DefaultValue }
    foreach ($K in $Keys) {
        if ($Audit.ContainsKey($K)) {
            return [string]$Audit[$K]
        }
    }
    return $DefaultValue
}

function Test-ValidPng([string]$PngPath) {
    if (-not (Test-Path -LiteralPath $PngPath)) {
        return @{ Valid = $false; Reason = "File not found"; Bytes = 0 }
    }
    $Info = Get-Item -LiteralPath $PngPath
    if ($Info.Length -lt 10240) {
        return @{ Valid = $false; Reason = "File too small ($($Info.Length) bytes < 10240)"; Bytes = $Info.Length }
    }
    $Header = New-Object byte[] 8
    $Fs = [System.IO.File]::OpenRead($PngPath)
    try {
        $Read = $Fs.Read($Header, 0, 8)
        if ($Read -lt 8) {
            return @{ Valid = $false; Reason = "Short header read"; Bytes = $Info.Length }
        }
    } finally {
        $Fs.Dispose()
    }
    $Expected = [byte[]](0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A)
    for ($i = 0; $i -lt 8; $i++) {
        if ($Header[$i] -ne $Expected[$i]) {
            return @{ Valid = $false; Reason = "Invalid PNG magic header"; Bytes = $Info.Length }
        }
    }
    return @{ Valid = $true; Reason = "OK"; Bytes = $Info.Length }
}

function Get-DirectoryPngSnapshot([string]$DirPath) {
    $Map = @{}
    if (Test-Path -LiteralPath $DirPath) {
        Get-ChildItem -LiteralPath $DirPath -Filter "*.png" -File -ErrorAction SilentlyContinue | ForEach-Object {
            $Map[$_.FullName] = $_.LastWriteTimeUtc
        }
    }
    return $Map
}

function Resolve-CapturedScreenshot([string]$ExpectedPath, [string]$ScenarioId, [hashtable]$BeforeLocalShots, [datetime]$RunStartUtc) {
    if (Test-Path -LiteralPath $ExpectedPath) {
        $Check = Test-ValidPng $ExpectedPath
        if ($Check.Valid) { return $ExpectedPath }
    }

    # Check if UE saved the PNG under LocalShotsDir or ShotsDir with a suffix/timestamp
    foreach ($SearchDir in @($ShotsDir, $LocalShotsDir)) {
        if (-not (Test-Path -LiteralPath $SearchDir)) { continue }
        $MatchByName = Get-ChildItem -LiteralPath $SearchDir -Filter "*$ScenarioId*.png" -File -ErrorAction SilentlyContinue |
            Where-Object { $_.LastWriteTimeUtc -ge $RunStartUtc.AddSeconds(-2) } |
            Sort-Object LastWriteTimeUtc -Descending |
            Select-Object -First 1
        if ($MatchByName) {
            if ($MatchByName.FullName -ne $ExpectedPath) {
                Copy-Item -LiteralPath $MatchByName.FullName -Destination $ExpectedPath -Force
            }
            return $ExpectedPath
        }
    }

    if (Test-Path -LiteralPath $LocalShotsDir) {
        $NewLocal = Get-ChildItem -LiteralPath $LocalShotsDir -Filter "*.png" -File -ErrorAction SilentlyContinue |
            Where-Object {
                (-not $BeforeLocalShots.ContainsKey($_.FullName)) -or ($_.LastWriteTimeUtc -gt $BeforeLocalShots[$_.FullName])
            } |
            Sort-Object LastWriteTimeUtc -Descending |
            Select-Object -First 1
        if ($NewLocal) {
            Copy-Item -LiteralPath $NewLocal.FullName -Destination $ExpectedPath -Force
            return $ExpectedPath
        }
    }

    return $ExpectedPath
}

function Set-IniTestProfile {
    param(
        [string]$TargetIniPath,
        [int]$QualityPreset = 1,
        [bool]$GrassFoliage = $false,
        [bool]$WetRoadPbr = $false,
        [bool]$MagicCircleVfx = $true,
        [bool]$VolumetricSun = $false,
        [bool]$NightMode = $false
    )

    $Dir = Split-Path -Parent $TargetIniPath
    Ensure-CleanDirectory $Dir

    $ResScale = switch ($QualityPreset) {
        0 { 75 }
        1 { 85 }
        2 { 100 }
        3 { 100 }
        default { 100 }
    }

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
        "bUseVSync=True",
        "bUseDynamicResolution=False",
        "ResolutionSizeX=1280",
        "ResolutionSizeY=720",
        "LastUserConfirmedResolutionSizeX=1280",
        "LastUserConfirmedResolutionSizeY=720",
        "FullscreenMode=2",
        "LastConfirmedFullscreenMode=2",
        "PreferredFullscreenMode=2",
        "Version=5",
        "",
        "[/Script/RanNetBridge.RanLauncherSettings]",
        "bNightMode=$(if ($NightMode) { 'True' } else { 'False' })",
        "bMuteAudio=True",
        "bGrassFoliageEnabled=$(if ($GrassFoliage) { 'True' } else { 'False' })",
        "bWetRoadPbrEnabled=$(if ($WetRoadPbr) { 'True' } else { 'False' })",
        "bMagicCircleVfxEnabled=$(if ($MagicCircleVfx) { 'True' } else { 'False' })",
        "bVolumetricSunEnabled=$(if ($VolumetricSun) { 'True' } else { 'False' })"
    )
    [System.IO.File]::WriteAllLines($TargetIniPath, $Lines, (New-Object System.Text.UTF8Encoding($false)))
}

function Invoke-VerifyScenario {
    param(
        [hashtable]$Scenario
    )

    $Id = $Scenario.Id
    $ArgsList = New-Object System.Collections.Generic.List[string]
    foreach ($A in $Scenario.Args) {
        $ArgsList.Add($A)
    }

    $ShotPath = Join-Path $ShotsDir "$Id.png"
    if (Test-Path -LiteralPath $ShotPath) {
        Remove-Item -LiteralPath $ShotPath -Force -ErrorAction SilentlyContinue
    }
    $ArgsList.Add("-RanTestShot=$ShotPath")
    $ArgsList.Add("-RanTestShotDir=$ShotsDir")

    if ($Scenario.ContainsKey("PreRunAction") -and $Scenario.PreRunAction) {
        & $Scenario.PreRunAction
    }

    Stop-LingeringUezest

    foreach ($AuditDir in @($LocalLogsDir, $PackagedSavedLogsDir)) {
        $StaleAudit = Join-Path $AuditDir "RanStyle3Audit.txt"
        if (Test-Path -LiteralPath $StaleAudit) {
            Remove-Item -LiteralPath $StaleAudit -Force -ErrorAction SilentlyContinue
        }
    }

    $CandidateLogs = Get-CandidateLogFiles
    $BeforeLogSnapshot = Get-FileOffsetSnapshot $CandidateLogs
    $BeforeLocalShots = Get-DirectoryPngSnapshot $LocalShotsDir

    $ArgString = ($ArgsList | ForEach-Object {
        if ($_ -match '\s') { '"' + $_ + '"' } else { $_ }
    }) -join ' '

    Write-Host ""
    Write-Host "=== [$Id] $($Scenario.Title) ===" -ForegroundColor Cyan
    Write-Host "Args: $ArgString"

    $RunStartUtc = [datetime]::UtcNow
    $Sw = [System.Diagnostics.Stopwatch]::StartNew()
    $TimedOut = $false
    $ExitCode = -1

    $Psi = New-Object System.Diagnostics.ProcessStartInfo
    $Psi.FileName = $ExePath
    $Psi.Arguments = $ArgString
    $Psi.WorkingDirectory = Split-Path -Parent $ExePath
    $Psi.UseShellExecute = $false

    $Proc = [System.Diagnostics.Process]::Start($Psi)
    try {
        if (-not $Proc.WaitForExit($TimeoutSeconds * 1000)) {
            $TimedOut = $true
            Write-Warning "[$Id] Timed out after ${TimeoutSeconds}s; terminating process."
            try { $Proc.Kill() } catch {}
            $Proc.WaitForExit(5000) | Out-Null
        }
        $ExitCode = $Proc.ExitCode
    } finally {
        $Proc.Dispose()
    }
    $Sw.Stop()

    Stop-LingeringUezest

    $NewLines = @(Read-NewLogLines -Paths $CandidateLogs -BeforeSnapshot $BeforeLogSnapshot)
    $LogOutPath = Join-Path $ScenarioLogsDir "$Id.log"
    [System.IO.File]::WriteAllLines($LogOutPath, $NewLines, (New-Object System.Text.UTF8Encoding($false)))

    $AuditList = @(Parse-Style3AuditLines $NewLines)
    $Audit = $null
    if ($AuditList.Count -gt 0) {
        # Prefer the last [Style3Audit] line emitted by this scenario run
        $Audit = $AuditList[$AuditList.Count - 1]
    }

    $ResolvedShot = Resolve-CapturedScreenshot -ExpectedPath $ShotPath -ScenarioId $Id -BeforeLocalShots $BeforeLocalShots -RunStartUtc $RunStartUtc
    $PngCheck = Test-ValidPng $ResolvedShot

    $Failures = New-Object System.Collections.Generic.List[string]
    if ($TimedOut) {
        $Failures.Add("Process timed out after ${TimeoutSeconds}s")
    }
    if ($ExitCode -ne 0) {
        $Failures.Add("Non-zero exit code: $ExitCode")
    }
    if (-not $PngCheck.Valid) {
        $Failures.Add("Invalid screenshot ($ResolvedShot): $($PngCheck.Reason)")
    }
    if (-not $Audit) {
        $Failures.Add("Missing [Style3Audit] telemetry line in logs")
    } elseif ($Scenario.ContainsKey("Validate") -and $Scenario.Validate) {
        $CustomFailures = & $Scenario.Validate $Audit $NewLines
        if ($CustomFailures) {
            foreach ($CF in $CustomFailures) {
                if (-not [string]::IsNullOrWhiteSpace($CF)) {
                    $Failures.Add($CF)
                }
            }
        }
    }

    $Passed = ($Failures.Count -eq 0)
    $StatusLabel = if ($Passed) { "PASS" } else { "FAIL" }
    $Color = if ($Passed) { "Green" } else { "Red" }
    Write-Host "[$StatusLabel] $Id | Exit=$ExitCode | Time=$([math]::Round($Sw.Elapsed.TotalSeconds, 2))s | PNG=$($PngCheck.Bytes)B" -ForegroundColor $Color
    if ($Audit) {
        Write-Host "  Telemetry: $($Audit._Raw)"
    }
    if (-not $Passed) {
        foreach ($F in $Failures) {
            Write-Host "  FAILURE: $F" -ForegroundColor Red
        }
    }

    $TelemetryClean = @{}
    if ($Audit) {
        foreach ($K in $Audit.Keys) {
            if ($K -ne "_Raw") {
                $TelemetryClean[$K] = $Audit[$K]
            }
        }
    }

    return @{
        Id = $Id
        Group = $Scenario.Group
        Title = $Scenario.Title
        Passed = $Passed
        ExitCode = $ExitCode
        TimedOut = $TimedOut
        DurationSec = [math]::Round($Sw.Elapsed.TotalSeconds, 2)
        ScreenshotPath = $ResolvedShot
        ScreenshotBytes = $PngCheck.Bytes
        ScreenshotValid = $PngCheck.Valid
        LogPath = $LogOutPath
        Telemetry = $TelemetryClean
        TelemetryRaw = if ($Audit) { $Audit._Raw } else { "" }
        Failures = $Failures.ToArray()
    }
}

# ---------------------------------------------------------------------------
# Preflight Validation
# ---------------------------------------------------------------------------

if (-not (Test-Path -LiteralPath $ExePath)) {
    throw "Packaged Win64 Shipping executable not found: $ExePath. Package Win64 Shipping first before running verify_v410_shipping.ps1."
}

Ensure-CleanDirectory $OutputDir
Ensure-CleanDirectory $ShotsDir
Ensure-CleanDirectory $ScenarioLogsDir

$IniExistedBefore = Test-Path -LiteralPath $IniPath
$IniBackupBytes = $null
if (-not $SkipIniBackup -and $IniExistedBefore) {
    $IniBackupBytes = [System.IO.File]::ReadAllBytes($IniPath)
    Write-Host "[Init] Backed up GameUserSettings.ini ($($IniBackupBytes.Length) bytes)."
}

# Initialize a clean daytime baseline INI before running verification scenarios so host bNightMode=True does not leak into daytime checks
Set-IniTestProfile -TargetIniPath $IniPath -QualityPreset 2 -GrassFoliage $true -WetRoadPbr $true -MagicCircleVfx $true -VolumetricSun $true -NightMode $false
Write-Host "[Init] Applied clean daytime baseline GameUserSettings.ini (Preset=2, NightMode=False, Style3=AllOn)."

# ---------------------------------------------------------------------------
# Scenario Matrix (R1-R5)
# ---------------------------------------------------------------------------

$Scenarios = @(
    # --- Group A: R1 Visual Parity Shots ---
    @{
        Id = "R1_Parity_Campus_w_school_01"
        Group = "R1_Parity"
        Title = "Campus (w_school_01) upright NPCs + smooth terrain + Style #3"
        Args = @("-RanTestStyle3", "-RanTestNpcParity", "-RanTestMapStem=w_school_01", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit")
        Validate = {
            param($A, $Lines)
            $Errs = @()
            $Stem = Get-AuditString $A @("MapStem")
            if ($Stem -and $Stem -ne "w_school_01") { $Errs += "Expected MapStem=w_school_01, got '$Stem'" }
            if ((Get-AuditScalar $A @("IsIndoor", "Indoor") -1) -ne 0) { $Errs += "Expected IsIndoor=0 on w_school_01" }
            if ((Get-AuditScalar $A @("Night") -1) -ne 0) { $Errs += "Expected Night=0 on daytime R1_Parity_Campus_w_school_01" }
            if ((Get-AuditScalar $A @("GrassInstances") 0) -le 0) { $Errs += "Expected GrassInstances > 0 on w_school_01" }
            if ((Get-AuditScalar $A @("WetRoadEnabled") 0) -le 0) { $Errs += "Expected WetRoadEnabled > 0 on w_school_01" }
            if ((Get-AuditScalar $A @("MagicCircleActive") 0) -ne 1) { $Errs += "Expected MagicCircleActive=1" }
            if ((Get-AuditScalar $A @("VolSunShafts", "LightShafts") 0) -ne 1) { $Errs += "Expected VolSunShafts=1 in daytime" }
            $Errs += Assert-NpcParityAudit $Lines 4
            return $Errs
        }
    },
    @{
        Id = "R1_Parity_Field_w_city_01"
        Group = "R1_Parity"
        Title = "Field/City (w_city_01) upright NPCs (npc_cleaner) + smooth hills + Style #3"
        Args = @("-RanTestStyle3", "-RanTestNpcParity", "-RanTestMapStem=w_city_01", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit")
        Validate = {
            param($A, $Lines)
            $Errs = @()
            $Stem = Get-AuditString $A @("MapStem")
            if ($Stem -and $Stem -ne "w_city_01") { $Errs += "Expected MapStem=w_city_01, got '$Stem'" }
            if ((Get-AuditScalar $A @("IsIndoor", "Indoor") -1) -ne 0) { $Errs += "Expected IsIndoor=0 on w_city_01" }
            if ((Get-AuditScalar $A @("Night") -1) -ne 0) { $Errs += "Expected Night=0 on daytime R1_Parity_Field_w_city_01" }
            if ((Get-AuditScalar $A @("GrassInstances") 0) -le 0) { $Errs += "Expected GrassInstances > 0 on w_city_01" }
            if ((Get-AuditScalar $A @("WetRoadEnabled") 0) -le 0) { $Errs += "Expected WetRoadEnabled > 0 on w_city_01" }
            $Errs += Assert-NpcParityAudit $Lines 4
            return $Errs
        }
    },
    @{
        Id = "R1_Parity_Market_mrm_tradezone_new"
        Group = "R1_Parity"
        Title = "Market Place (mrm_tradezone_new) upright NPCs (npc_ce_01) + wet stone plaza PBR"
        Args = @("-RanTestStyle3", "-RanTestNpcParity", "-RanTestMapStem=mrm_tradezone_new", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit")
        Validate = {
            param($A, $Lines)
            $Errs = @()
            $Stem = Get-AuditString $A @("MapStem")
            if ($Stem -and $Stem -ne "mrm_tradezone_new") { $Errs += "Expected MapStem=mrm_tradezone_new, got '$Stem'" }
            if ((Get-AuditScalar $A @("IsIndoor", "Indoor") -1) -ne 0) { $Errs += "Expected IsIndoor=0 on mrm_tradezone_new" }
            if ((Get-AuditScalar $A @("Night") -1) -ne 0) { $Errs += "Expected Night=0 on daytime R1_Parity_Market_mrm_tradezone_new" }
            if ((Get-AuditScalar $A @("WetRoadEnabled") 0) -le 0) { $Errs += "Expected WetRoadEnabled > 0 on mrm_tradezone_new" }
            $Errs += Assert-NpcParityAudit $Lines 4
            return $Errs
        }
    },
    @{
        Id = "R1_Parity_Face_CloseUp"
        Group = "R1_Parity"
        Title = "Character face close-up (-RanTestCloseUp -RanTestFace=0) smooth facial contours"
        Args = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestCloseUp", "-RanTestFace=0", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit")
        Validate = {
            param($A, $Lines)
            $Errs = @()
            if ((Get-AuditScalar $A @("IsIndoor", "Indoor") -1) -ne 0) { $Errs += "Expected IsIndoor=0" }
            if ((Get-AuditScalar $A @("Night") -1) -ne 0) { $Errs += "Expected Night=0 on Settings menu screenshot" }
            if ((Get-AuditScalar $A @("Night") -1) -ne 0) { $Errs += "Expected Night=0 on daytime face close-up" }
            return $Errs
        }
    },

    # --- Group B: R2, R3, R4 Showcase Shots (Daytime, Nighttime, Indoor Exclusion) ---
    @{
        Id = "R2R4_Campus_Day_w_school_01"
        Group = "R2R4_Showcase"
        Title = "Campus Daytime (w_school_01) Style #3 showcase vs Image #3"
        Args = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit")
        Validate = {
            param($A, $Lines)
            $Errs = @()
            if ((Get-AuditScalar $A @("IsIndoor", "Indoor") -1) -ne 0) { $Errs += "Expected IsIndoor=0" }
            if ((Get-AuditScalar $A @("Night") -1) -ne 0) { $Errs += "Expected Night=0 on Settings menu screenshot" }
            if ((Get-AuditScalar $A @("Night") -1) -ne 0) { $Errs += "Expected Night=0 on Campus Daytime" }
            if ((Get-AuditScalar $A @("GrassInstances") 0) -le 0) { $Errs += "Expected GrassInstances > 0" }
            if ((Get-AuditScalar $A @("WetRoadEnabled") 0) -le 0) { $Errs += "Expected WetRoadEnabled > 0" }
            if ((Get-AuditScalar $A @("MagicCircleActive") 0) -ne 1) { $Errs += "Expected MagicCircleActive=1" }
            if ((Get-AuditScalar $A @("SparksRate", "SparksSpawnRateScale") 0) -le 0) { $Errs += "Expected SparksRate > 0" }
            if ((Get-AuditScalar $A @("VolSunShafts", "LightShafts") 0) -ne 1) { $Errs += "Expected VolSunShafts=1" }
            return $Errs
        }
    },
    @{
        Id = "R2R4_Field_Day_w_school_04"
        Group = "R2R4_Showcase"
        Title = "Field/Hills Daytime (w_school_04) smooth hills + 3D grass/shrubs + wet road PBR"
        Args = @("-RanTestStyle3", "-RanTestMapStem=w_school_04", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit")
        Validate = {
            param($A, $Lines)
            $Errs = @()
            $Stem = Get-AuditString $A @("MapStem")
            if ($Stem -and $Stem -ne "w_school_04") { $Errs += "Expected MapStem=w_school_04, got '$Stem'" }
            if ((Get-AuditScalar $A @("IsIndoor", "Indoor") -1) -ne 0) { $Errs += "Expected IsIndoor=0" }
            if ((Get-AuditScalar $A @("Night") -1) -ne 0) { $Errs += "Expected Night=0 on Settings menu screenshot" }
            if ((Get-AuditScalar $A @("Night") -1) -ne 0) { $Errs += "Expected Night=0 on Field Daytime" }
            if ((Get-AuditScalar $A @("GrassInstances") 0) -le 0) { $Errs += "Expected GrassInstances > 0 on w_school_04" }
            if ((Get-AuditScalar $A @("WetRoadEnabled") 0) -le 0) { $Errs += "Expected WetRoadEnabled > 0" }
            if ((Get-AuditScalar $A @("VolSunShafts", "LightShafts") 0) -ne 1) { $Errs += "Expected VolSunShafts=1" }
            return $Errs
        }
    },
    @{
        Id = "R2R4_Campus_Night_w_school_01"
        Group = "R2R4_Showcase"
        Title = "Campus Nighttime (-RanNight w_school_01) magic circle + sparks + streetlamps + wet reflections"
        Args = @("-RanTestStyle3", "-RanNight", "-RanTestMapStem=w_school_01", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit")
        Validate = {
            param($A, $Lines)
            $Errs = @()
            if ((Get-AuditScalar $A @("IsIndoor", "Indoor") -1) -ne 0) { $Errs += "Expected IsIndoor=0" }
            if ((Get-AuditScalar $A @("Night") -1) -ne 1) { $Errs += "Expected Night=1 on Campus Nighttime" }
            if ((Get-AuditScalar $A @("MagicCircleActive") 0) -ne 1) { $Errs += "Expected MagicCircleActive=1 at night" }
            if ((Get-AuditScalar $A @("SparksRate", "SparksSpawnRateScale") 0) -le 0) { $Errs += "Expected SparksRate > 0 at night" }
            if ((Get-AuditScalar $A @("WetRoadEnabled") 0) -le 0) { $Errs += "Expected WetRoadEnabled > 0 at night" }
            if ((Get-AuditScalar $A @("VolSunShafts", "LightShafts") -1) -ne 0) { $Errs += "Expected VolSunShafts=0 at night" }
            return $Errs
        }
    },
    @{
        Id = "R2R4_Market_Night_mrm_tradezone_new"
        Group = "R2R4_Showcase"
        Title = "Market Nighttime (-RanNight mrm_tradezone_new) magic circle + sparks + night lamps + wet plaza"
        Args = @("-RanTestStyle3", "-RanNight", "-RanTestMapStem=mrm_tradezone_new", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit")
        Validate = {
            param($A, $Lines)
            $Errs = @()
            if ((Get-AuditScalar $A @("IsIndoor", "Indoor") -1) -ne 0) { $Errs += "Expected IsIndoor=0" }
            if ((Get-AuditScalar $A @("Night") -1) -ne 1) { $Errs += "Expected Night=1 on Market Nighttime" }
            if ((Get-AuditScalar $A @("MagicCircleActive") 0) -ne 1) { $Errs += "Expected MagicCircleActive=1 at night" }
            if ((Get-AuditScalar $A @("VolSunShafts", "LightShafts") -1) -ne 0) { $Errs += "Expected VolSunShafts=0 at night" }
            return $Errs
        }
    },
    @{
        Id = "R2R3_Indoor_Exclusion_innerzone_01"
        Group = "R2R3_IndoorExclusion"
        Title = "Indoor Map Exclusion (innerzone_01): IsIndoor=1, Grass=0, WetRoad=0, VolSun=0"
        Args = @("-RanTestStyle3", "-RanTestMapStem=innerzone_01", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit")
        Validate = {
            param($A, $Lines)
            $Errs = @()
            if ((Get-AuditScalar $A @("IsIndoor", "Indoor") -1) -ne 1) { $Errs += "Expected IsIndoor=1 on innerzone_01" }
            if ((Get-AuditScalar $A @("GrassInstances") -1) -ne 0) { $Errs += "Expected GrassInstances=0 indoors" }
            if ((Get-AuditScalar $A @("WetRoadEnabled") -1) -ne 0) { $Errs += "Expected WetRoadEnabled=0 indoors" }
            if ((Get-AuditScalar $A @("VolSunShafts", "LightShafts") -1) -ne 0) { $Errs += "Expected VolSunShafts=0 indoors" }
            return $Errs
        }
    },
    @{
        Id = "R2R3_Indoor_Exclusion_w_1school_bilding_inner01"
        Group = "R2R3_IndoorExclusion"
        Title = "Indoor Map Exclusion (w_1school_bilding_inner01): IsIndoor=1, Grass=0, WetRoad=0, VolSun=0"
        Args = @("-RanTestStyle3", "-RanTestMapStem=w_1school_bilding_inner01", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit")
        Validate = {
            param($A, $Lines)
            $Errs = @()
            if ((Get-AuditScalar $A @("IsIndoor", "Indoor") -1) -ne 1) { $Errs += "Expected IsIndoor=1 on w_1school_bilding_inner01" }
            if ((Get-AuditScalar $A @("GrassInstances") -1) -ne 0) { $Errs += "Expected GrassInstances=0 indoors" }
            if ((Get-AuditScalar $A @("WetRoadEnabled") -1) -ne 0) { $Errs += "Expected WetRoadEnabled=0 indoors" }
            if ((Get-AuditScalar $A @("VolSunShafts", "LightShafts") -1) -ne 0) { $Errs += "Expected VolSunShafts=0 indoors" }
            return $Errs
        }
    },

    # --- Group C: R5 Low-Epic Preset Matrix ---
    @{
        Id = "R5_Preset_0_Low"
        Group = "R5_Presets"
        Title = "Preset 0 (Low) on w_school_01"
        Args = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestGraphicsPreset=0", "-RanTestStyle3Audit")
        Validate = {
            param($A, $Lines)
            $Errs = @()
            if ((Get-AuditScalar $A @("Preset") -1) -ne 0) { $Errs += "Expected Preset=0" }
            if ((Get-AuditScalar $A @("Night") -1) -ne 0) { $Errs += "Expected Night=0 on daytime Preset 0" }
            if ((Get-AuditScalar $A @("GrassInstances") 0) -le 0) { $Errs += "Expected GrassInstances > 0 at Low" }
            if ((Get-AuditScalar $A @("VolSunShafts", "LightShafts") -1) -ne 0) { $Errs += "Expected VolSunShafts=0 at Low preset" }
            return $Errs
        }
    },
    @{
        Id = "R5_Preset_1_Medium"
        Group = "R5_Presets"
        Title = "Preset 1 (Medium) on w_school_01"
        Args = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestGraphicsPreset=1", "-RanTestStyle3Audit")
        Validate = {
            param($A, $Lines)
            $Errs = @()
            if ((Get-AuditScalar $A @("Preset") -1) -ne 1) { $Errs += "Expected Preset=1" }
            if ((Get-AuditScalar $A @("Night") -1) -ne 0) { $Errs += "Expected Night=0 on daytime Preset 1" }
            if ((Get-AuditScalar $A @("GrassInstances") 0) -le 0) { $Errs += "Expected GrassInstances > 0 at Medium" }
            if ((Get-AuditScalar $A @("VolSunShafts", "LightShafts") 0) -ne 1) { $Errs += "Expected VolSunShafts=1 at Medium" }
            return $Errs
        }
    },
    @{
        Id = "R5_Preset_2_High"
        Group = "R5_Presets"
        Title = "Preset 2 (High) on w_school_01"
        Args = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestGraphicsPreset=2", "-RanTestStyle3Audit")
        Validate = {
            param($A, $Lines)
            $Errs = @()
            if ((Get-AuditScalar $A @("Preset") -1) -ne 2) { $Errs += "Expected Preset=2" }
            if ((Get-AuditScalar $A @("Night") -1) -ne 0) { $Errs += "Expected Night=0 on daytime Preset 2" }
            if ((Get-AuditScalar $A @("GrassInstances") 0) -le 0) { $Errs += "Expected GrassInstances > 0 at High" }
            if ((Get-AuditScalar $A @("VolSunShafts", "LightShafts") 0) -ne 1) { $Errs += "Expected VolSunShafts=1 at High" }
            return $Errs
        }
    },
    @{
        Id = "R5_Preset_3_Epic"
        Group = "R5_Presets"
        Title = "Preset 3 (Epic) on w_school_01"
        Args = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestGraphicsPreset=3", "-RanTestStyle3Audit")
        Validate = {
            param($A, $Lines)
            $Errs = @()
            if ((Get-AuditScalar $A @("Preset") -1) -ne 3) { $Errs += "Expected Preset=3" }
            if ((Get-AuditScalar $A @("Night") -1) -ne 0) { $Errs += "Expected Night=0 on daytime Preset 3" }
            if ((Get-AuditScalar $A @("GrassInstances") 0) -le 0) { $Errs += "Expected GrassInstances > 0 at Epic" }
            if ((Get-AuditScalar $A @("VolSunShafts", "LightShafts") 0) -ne 1) { $Errs += "Expected VolSunShafts=1 at Epic" }
            return $Errs
        }
    },

    # --- Group D: R5 [O] Toggles (OFF States), Menu UI & INI Persistence ---
    @{
        Id = "R5_Toggle_Grass_Off"
        Group = "R5_Toggles"
        Title = "[O] Toggle Grass OFF (-RanTestGrass=0)"
        Args = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestGraphicsPreset=2", "-RanTestGrass=0", "-RanTestStyle3Audit")
        Validate = {
            param($A, $Lines)
            $Errs = @()
            if ((Get-AuditScalar $A @("GrassInstances") -1) -ne 0) { $Errs += "Expected GrassInstances=0 when -RanTestGrass=0" }
            if ((Get-AuditScalar $A @("Night") -1) -ne 0) { $Errs += "Expected Night=0 on Grass toggle test" }
            if ((Get-AuditScalar $A @("WetRoadEnabled") 0) -le 0) { $Errs += "Expected WetRoadEnabled > 0" }
            if ((Get-AuditScalar $A @("MagicCircleActive") 0) -ne 1) { $Errs += "Expected MagicCircleActive=1" }
            if ((Get-AuditScalar $A @("VolSunShafts", "LightShafts") 0) -ne 1) { $Errs += "Expected VolSunShafts=1" }
            return $Errs
        }
    },
    @{
        Id = "R5_Toggle_WetRoad_Off"
        Group = "R5_Toggles"
        Title = "[O] Toggle WetRoad PBR OFF (-RanTestWetRoad=0)"
        Args = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestGraphicsPreset=2", "-RanTestWetRoad=0", "-RanTestStyle3Audit")
        Validate = {
            param($A, $Lines)
            $Errs = @()
            if ((Get-AuditScalar $A @("WetRoadEnabled") -1) -ne 0) { $Errs += "Expected WetRoadEnabled=0 when -RanTestWetRoad=0" }
            if ((Get-AuditScalar $A @("Night") -1) -ne 0) { $Errs += "Expected Night=0 on WetRoad toggle test" }
            if ((Get-AuditScalar $A @("GrassInstances") 0) -le 0) { $Errs += "Expected GrassInstances > 0" }
            if ((Get-AuditScalar $A @("MagicCircleActive") 0) -ne 1) { $Errs += "Expected MagicCircleActive=1" }
            return $Errs
        }
    },
    @{
        Id = "R5_Toggle_MagicCircle_Off"
        Group = "R5_Toggles"
        Title = "[O] Toggle MagicCircle VFX OFF (-RanTestMagicCircle=0)"
        Args = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestGraphicsPreset=2", "-RanTestMagicCircle=0", "-RanTestStyle3Audit")
        Validate = {
            param($A, $Lines)
            $Errs = @()
            if ((Get-AuditScalar $A @("MagicCircleActive") -1) -ne 0) { $Errs += "Expected MagicCircleActive=0 when -RanTestMagicCircle=0" }
            if ((Get-AuditScalar $A @("Night") -1) -ne 0) { $Errs += "Expected Night=0 on MagicCircle toggle test" }
            if ((Get-AuditScalar $A @("Glow", "MagicCircleGlowIntensity") 0) -ne 0) { $Errs += "Expected MagicCircleGlow=0 when -RanTestMagicCircle=0" }
            if ((Get-AuditScalar $A @("GrassInstances") 0) -le 0) { $Errs += "Expected GrassInstances > 0" }
            if ((Get-AuditScalar $A @("WetRoadEnabled") 0) -le 0) { $Errs += "Expected WetRoadEnabled > 0" }
            return $Errs
        }
    },
    @{
        Id = "R5_Toggle_VolSun_Off"
        Group = "R5_Toggles"
        Title = "[O] Toggle Volumetric Sun OFF (-RanTestVolSun=0)"
        Args = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestGraphicsPreset=2", "-RanTestVolSun=0", "-RanTestStyle3Audit")
        Validate = {
            param($A, $Lines)
            $Errs = @()
            if ((Get-AuditScalar $A @("VolSunShafts", "LightShafts") -1) -ne 0) { $Errs += "Expected VolSunShafts=0 when -RanTestVolSun=0" }
            if ((Get-AuditScalar $A @("Night") -1) -ne 0) { $Errs += "Expected Night=0 on VolSun toggle test" }
            if ((Get-AuditScalar $A @("GrassInstances") 0) -le 0) { $Errs += "Expected GrassInstances > 0" }
            if ((Get-AuditScalar $A @("WetRoadEnabled") 0) -le 0) { $Errs += "Expected WetRoadEnabled > 0" }
            if ((Get-AuditScalar $A @("MagicCircleActive") 0) -ne 1) { $Errs += "Expected MagicCircleActive=1" }
            return $Errs
        }
    },
    @{
        Id = "R5_Settings_Menu_UI"
        Group = "R5_Toggles"
        Title = "[O] Graphics Settings UI screenshot (-RanTestPanels -RanTestPanelsPage=menu)"
        Args = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestGraphicsPreset=2", "-RanTestPanels", "-RanTestPanelsPage=menu", "-RanTestStyle3Audit")
        Validate = {
            param($A, $Lines)
            $Errs = @()
            if ((Get-AuditScalar $A @("IsIndoor", "Indoor") -1) -ne 0) { $Errs += "Expected IsIndoor=0" }
            if ((Get-AuditScalar $A @("Night") -1) -ne 0) { $Errs += "Expected Night=0 on Settings menu screenshot" }
            return $Errs
        }
    },
    @{
        Id = "R5_INI_Persistence_Pass1"
        Group = "R5_INI_Persistence"
        Title = "INI Persistence Pass 1: Load Preset=1, Grass=0, WetRoad=0, MagicCircle=1, VolSun=0 from GameUserSettings.ini"
        PreRunAction = {
            Set-IniTestProfile -TargetIniPath $IniPath -QualityPreset 1 -GrassFoliage $false -WetRoadPbr $false -MagicCircleVfx $true -VolumetricSun $false -NightMode $false
        }
        Args = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestStyle3Audit")
        Validate = {
            param($A, $Lines)
            $Errs = @()
            if ((Get-AuditScalar $A @("Preset") -1) -ne 1) { $Errs += "Expected INI Preset=1, got $(Get-AuditScalar $A @('Preset') -1)" }
            if ((Get-AuditScalar $A @("GrassInstances") -1) -ne 0) { $Errs += "Expected INI GrassInstances=0" }
            if ((Get-AuditScalar $A @("WetRoadEnabled") -1) -ne 0) { $Errs += "Expected INI WetRoadEnabled=0" }
            if ((Get-AuditScalar $A @("MagicCircleActive") -1) -ne 1) { $Errs += "Expected INI MagicCircleActive=1" }
            if ((Get-AuditScalar $A @("VolSunShafts", "LightShafts") -1) -ne 0) { $Errs += "Expected INI VolSunShafts=0" }
            if ((Get-AuditScalar $A @("Night") -1) -ne 0) { $Errs += "Expected INI Night=0" }
            return $Errs
        }
    },
    @{
        Id = "R5_INI_Persistence_Pass2_Reload"
        Group = "R5_INI_Persistence"
        Title = "INI Persistence Pass 2 (Restart Reload): Verify settings survived process restart"
        Args = @("-RanTestStyle3", "-RanTestMapStem=w_school_01", "-RanTestStyle3Audit")
        Validate = {
            param($A, $Lines)
            $Errs = @()
            if ((Get-AuditScalar $A @("Preset") -1) -ne 1) { $Errs += "Expected reloaded INI Preset=1, got $(Get-AuditScalar $A @('Preset') -1)" }
            if ((Get-AuditScalar $A @("GrassInstances") -1) -ne 0) { $Errs += "Expected reloaded INI GrassInstances=0" }
            if ((Get-AuditScalar $A @("WetRoadEnabled") -1) -ne 0) { $Errs += "Expected reloaded INI WetRoadEnabled=0" }
            if ((Get-AuditScalar $A @("MagicCircleActive") -1) -ne 1) { $Errs += "Expected reloaded INI MagicCircleActive=1" }
            if ((Get-AuditScalar $A @("VolSunShafts", "LightShafts") -1) -ne 0) { $Errs += "Expected reloaded INI VolSunShafts=0" }
            if ((Get-AuditScalar $A @("Night") -1) -ne 0) { $Errs += "Expected reloaded INI Night=0" }
            return $Errs
        }
    }
)

if ($FilterScenarios -and $FilterScenarios.Count -gt 0) {
    $Scenarios = @($Scenarios | Where-Object {
        $Id = $_.Id
        $Matched = $false
        foreach ($Pat in $FilterScenarios) {
            if ($Id -like "*$Pat*") { $Matched = $true; break }
        }
        $Matched
    })
}

# ---------------------------------------------------------------------------
# Execution & Cleanup Guard
# ---------------------------------------------------------------------------

$Results = New-Object System.Collections.Generic.List[hashtable]
$CrossRunChecks = New-Object System.Collections.Generic.List[hashtable]

try {
    Stop-LingeringUezest

    foreach ($Scenario in $Scenarios) {
        $Res = Invoke-VerifyScenario -Scenario $Scenario
        $Results.Add($Res)
        if ($StopOnFailure -and -not $Res.Passed) {
            Write-Warning "Stopping early due to -StopOnFailure."
            break
        }
    }

    # --- Cross-Run Low -> Epic Scaling Matrix Assertions ---
    $PresetIds = @("R5_Preset_0_Low", "R5_Preset_1_Medium", "R5_Preset_2_High", "R5_Preset_3_Epic")
    $PresetResults = @{}
    foreach ($PresetId in $PresetIds) {
        $Found = $Results | Where-Object { $_.Id -eq $PresetId } | Select-Object -First 1
        if ($Found) { $PresetResults[$PresetId] = $Found }
    }

    if ($PresetResults.Count -eq 4) {
        $GrassVals = @($PresetIds | ForEach-Object { Get-AuditScalar $PresetResults[$_].Telemetry @("GrassInstances") -1 })
        $GlowVals  = @($PresetIds | ForEach-Object { Get-AuditScalar $PresetResults[$_].Telemetry @("MagicCircleGlowIntensity", "Glow") -1 })
        $SparkVals = @($PresetIds | ForEach-Object { Get-AuditScalar $PresetResults[$_].Telemetry @("SparksRate", "SparksSpawnRateScale") -1 })
        $FogVals   = @($PresetIds | ForEach-Object { Get-AuditScalar $PresetResults[$_].Telemetry @("VolFog", "VolumetricFogDistance") -1 })

        $GrassStrict = ($GrassVals[0] -lt $GrassVals[1]) -and ($GrassVals[1] -lt $GrassVals[2]) -and ($GrassVals[2] -lt $GrassVals[3])
        $GlowStrict  = ($GlowVals[0] -lt $GlowVals[1]) -and ($GlowVals[1] -lt $GlowVals[2]) -and ($GlowVals[2] -lt $GlowVals[3])
        $SparkStrict = ($SparkVals[0] -lt $SparkVals[1]) -and ($SparkVals[1] -lt $SparkVals[2]) -and ($SparkVals[2] -lt $SparkVals[3])
        $FogScaling  = ($FogVals[0] -le $FogVals[1]) -and ($FogVals[1] -lt $FogVals[2]) -and ($FogVals[2] -lt $FogVals[3])

        $CrossRunChecks.Add(@{
            Name = "PresetMatrix_GrassInstances_StrictlyIncreasing"
            Passed = $GrassStrict
            Detail = "Low=$($GrassVals[0]) < Med=$($GrassVals[1]) < High=$($GrassVals[2]) < Epic=$($GrassVals[3])"
        })
        $CrossRunChecks.Add(@{
            Name = "PresetMatrix_MagicCircleGlow_StrictlyIncreasing"
            Passed = $GlowStrict
            Detail = "Low=$($GlowVals[0]) < Med=$($GlowVals[1]) < High=$($GlowVals[2]) < Epic=$($GlowVals[3])"
        })
        $CrossRunChecks.Add(@{
            Name = "PresetMatrix_SparksRate_StrictlyIncreasing"
            Passed = $SparkStrict
            Detail = "Low=$($SparkVals[0]) < Med=$($SparkVals[1]) < High=$($SparkVals[2]) < Epic=$($SparkVals[3])"
        })
        $CrossRunChecks.Add(@{
            Name = "PresetMatrix_VolFog_Scaling"
            Passed = $FogScaling
            Detail = "Low=$($FogVals[0]) <= Med=$($FogVals[1]) < High=$($FogVals[2]) < Epic=$($FogVals[3])"
        })
    }
} finally {
    Stop-LingeringUezest
    if (-not $SkipIniBackup) {
        if ($IniExistedBefore -and $null -ne $IniBackupBytes) {
            Ensure-CleanDirectory (Split-Path -Parent $IniPath)
            [System.IO.File]::WriteAllBytes($IniPath, $IniBackupBytes)
            Write-Host "[Cleanup] Restored original GameUserSettings.ini."
        } elseif (-not $IniExistedBefore -and (Test-Path -LiteralPath $IniPath)) {
            Remove-Item -LiteralPath $IniPath -Force -ErrorAction SilentlyContinue
            Write-Host "[Cleanup] Removed temporary GameUserSettings.ini (did not exist pre-run)."
        }
    }
}

# ---------------------------------------------------------------------------
# Report Generation (report.json & report.md)
# ---------------------------------------------------------------------------

$TotalScenarios = $Results.Count
$PassedScenarios = @($Results | Where-Object { $_.Passed }).Count
$FailedScenarios = $TotalScenarios - $PassedScenarios
$FailedCross = @($CrossRunChecks | Where-Object { -not $_.Passed }).Count
$OverallPass = ($TotalScenarios -gt 0) -and ($FailedScenarios -eq 0) -and ($FailedCross -eq 0)

$SummaryObj = [ordered]@{
    Version = "4.1.0"
    TimestampUtc = [datetime]::UtcNow.ToString("o")
    ExePath = $ExePath
    OutputDir = $OutputDir
    OverallPass = $OverallPass
    TotalScenarios = $TotalScenarios
    PassedScenarios = $PassedScenarios
    FailedScenarios = $FailedScenarios
    CrossRunChecks = $CrossRunChecks.ToArray()
    Scenarios = $Results.ToArray()
}

$ReportJsonPath = Join-Path $OutputDir "report.json"
$SummaryObj | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $ReportJsonPath -Encoding UTF8

$Md = New-Object System.Collections.Generic.List[string]
$Md.Add("# UEZEST v4.1.0 Win64 Shipping Verification Report")
$Md.Add("")
$Md.Add("- **Timestamp (UTC):** $($SummaryObj.TimestampUtc)")
$Md.Add("- **Executable:** ``$ExePath``")
$Md.Add("- **Overall Result:** **$(if ($OverallPass) { 'PASS' } else { 'FAIL' })** ($PassedScenarios / $TotalScenarios scenarios passed, $FailedCross cross-run failures)")
$Md.Add("")
$Md.Add("## Scenario Results")
$Md.Add("")
$Md.Add("| Scenario | Group | Result | Exit | Time(s) | PNG Bytes | Notes / Failures |")
$Md.Add("|---|---|---|---:|---:|---:|---|")
foreach ($R in $Results) {
    $Note = if ($R.Passed) { $R.TelemetryRaw } else { ($R.Failures -join "; ") }
    $Note = $Note.Replace("|", "\|")
    $Md.Add("| $($R.Id) | $($R.Group) | $(if ($R.Passed) { 'PASS' } else { 'FAIL' }) | $($R.ExitCode) | $($R.DurationSec) | $($R.ScreenshotBytes) | $Note |")
}

if ($CrossRunChecks.Count -gt 0) {
    $Md.Add("")
    $Md.Add("## Low -> Epic Cross-Run Matrix Checks")
    $Md.Add("")
    $Md.Add("| Check | Result | Detail |")
    $Md.Add("|---|---|---|")
    foreach ($C in $CrossRunChecks) {
        $Md.Add("| $($C.Name) | $(if ($C.Passed) { 'PASS' } else { 'FAIL' }) | $($C.Detail) |")
    }
}

$ReportMdPath = Join-Path $OutputDir "report.md"
[System.IO.File]::WriteAllLines($ReportMdPath, $Md.ToArray(), (New-Object System.Text.UTF8Encoding($false)))

Write-Host ""
Write-Host "============================================================"
Write-Host "UEZEST v4.1.0 Verification Summary: $(if ($OverallPass) { 'PASS' } else { 'FAIL' }) ($PassedScenarios/$TotalScenarios passed, $FailedCross matrix failures)" -ForegroundColor $(if ($OverallPass) { 'Green' } else { 'Red' })
Write-Host "Report JSON: $ReportJsonPath"
Write-Host "Report MD  : $ReportMdPath"
Write-Host "Screenshots: $ShotsDir"
Write-Host "============================================================"

if (-not $OverallPass) {
    exit 1
}
exit 0
