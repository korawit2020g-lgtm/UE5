# UEZEST - RAN Online UE 5.8.4 Authentic Auto-Patching Launcher (v4.6.0)
param(
    [switch]$NoGui,
    [switch]$CheckOnly,
    [string]$GameRoot = "",
    [string]$PatchManifestUrl = "",
    [string]$PatchBaseUrl = "",
    [string]$ReleaseManifestUrl = "",
    [string]$ConfigPath = "",
    [switch]$SkipLaunch,
    [switch]$ApplyPatch,
    [string]$GraphicsRHI = "",
    [string]$Resolution = "",
    [string]$WindowMode = "",
    [int]$QualityPreset = -1,
    [string]$NightMode = "",
    [string]$MuteAudio = "",
    [int]$LightingMood = -1,
    [string]$WeatherRain = "",
    [string]$CloudShadows = "",
    [string]$CharRimAndDof = "",
    [string]$CombatShake = "",
    [int]$UiTheme = -1,
    [string]$GrassFoliage = "",
    [string]$WetRoadPbr = "",
    [string]$MagicCircleVfx = "",
    [string]$VolumetricSun = "",
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$ExtraArgs
)

$ErrorActionPreference = "Stop"
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$ServerHost = "140.99.98.179"
$DefaultVersion = "4.6.0"
$DefaultPatchVer = 83
$DefaultGameVer = 1051
$DefaultReleaseManifestUrl = "https://raw.githubusercontent.com/korawit2020g-lgtm/UE5/main/Release/release_manifest.json"
$DefaultPatchManifestUrl = "https://raw.githubusercontent.com/korawit2020g-lgtm/UE5/main/Release/patch_manifest.json"
$DefaultReleasesPageUrl = "https://github.com/korawit2020g-lgtm/UE5/releases"

$ValidResolutions = @("1280x720", "1600x900", "1920x1080", "2560x1440")
$ScalabilityKeys = @(
    "sg.ViewDistanceQuality",
    "sg.AntiAliasingQuality",
    "sg.ShadowQuality",
    "sg.GlobalIlluminationQuality",
    "sg.ReflectionQuality",
    "sg.PostProcessQuality",
    "sg.TextureQuality",
    "sg.EffectsQuality",
    "sg.FoliageQuality",
    "sg.ShadingQuality"
)

# ---------------------------------------------------------------------------
# Path, Version & Metadata Helpers
# ---------------------------------------------------------------------------

function Resolve-GameRootPath([string]$RequestedRoot, [string]$BaseScriptDir) {
    if (-not [string]::IsNullOrWhiteSpace($RequestedRoot)) {
        return [System.IO.Path]::GetFullPath($RequestedRoot)
    }
    $DirectShipping = Join-Path $BaseScriptDir "Windows\UEZEST\Binaries\Win64\UEZEST-Win64-Shipping.exe"
    $DirectBootstrap = Join-Path $BaseScriptDir "Windows\UEZEST.exe"
    if ((Test-Path -LiteralPath $DirectShipping) -or (Test-Path -LiteralPath $DirectBootstrap)) {
        return [System.IO.Path]::GetFullPath($BaseScriptDir)
    }
    $PackagedSub = Join-Path $BaseScriptDir "Packaged_Shipping"
    $PackagedShipping = Join-Path $PackagedSub "Windows\UEZEST\Binaries\Win64\UEZEST-Win64-Shipping.exe"
    if (Test-Path -LiteralPath $PackagedShipping) {
        return [System.IO.Path]::GetFullPath($PackagedSub)
    }
    return [System.IO.Path]::GetFullPath($BaseScriptDir)
}

function Find-GameExecutable([string]$RootDir) {
    $Candidates = @(
        (Join-Path $RootDir "Windows\UEZEST\Binaries\Win64\UEZEST-Win64-Shipping.exe"),
        (Join-Path $RootDir "Windows\UEZEST.exe")
    )
    foreach ($C in $Candidates) {
        if (Test-Path -LiteralPath $C) {
            return $C
        }
    }
    return $null
}

function Read-JsonFileSafe([string]$Path) {
    if (-not (Test-Path -LiteralPath $Path)) {
        return $null
    }
    try {
        $Raw = [System.IO.File]::ReadAllText($Path, [System.Text.Encoding]::UTF8)
        return ($Raw | ConvertFrom-Json)
    } catch {
        return $null
    }
}

function Resolve-BaseDirectoryUrl([string]$UrlOrPath) {
    if ([string]::IsNullOrWhiteSpace($UrlOrPath)) {
        return ""
    }
    if ($UrlOrPath -match '^https?://') {
        $Uri = New-Object System.Uri($UrlOrPath)
        $Builder = New-Object System.UriBuilder($Uri)
        $PathStr = $Builder.Path
        $Idx = $PathStr.LastIndexOf('/')
        if ($Idx -ge 0) {
            $Builder.Path = $PathStr.Substring(0, $Idx + 1)
        } else {
            $Builder.Path = "/"
        }
        $Builder.Query = ""
        $Builder.Fragment = ""
        return $Builder.Uri.AbsoluteUri
    }
    if ($UrlOrPath -match '^file://') {
        $LocalP = ([System.Uri]$UrlOrPath).LocalPath
        return ((Split-Path -Parent $LocalP).TrimEnd('\') + '\')
    }
    return ((Split-Path -Parent ([System.IO.Path]::GetFullPath($UrlOrPath))).TrimEnd('\') + '\')
}

function Normalize-BaseUrl([string]$BaseUrl) {
    if ([string]::IsNullOrWhiteSpace($BaseUrl)) {
        return ""
    }
    $Trimmed = $BaseUrl.Trim()
    if ($Trimmed -match '^(https?|file)://') {
        if (-not $Trimmed.EndsWith("/")) {
            $Trimmed += "/"
        }
        return $Trimmed
    }
    $Full = [System.IO.Path]::GetFullPath($Trimmed).TrimEnd('\') + '\'
    return $Full
}

function Fetch-JsonResource([string]$UriOrPath, [int]$TimeoutMs = 8000) {
    if ([string]::IsNullOrWhiteSpace($UriOrPath)) {
        throw "Empty manifest URI or path."
    }
    if ($UriOrPath -match '^https?://') {
        $Req = [System.Net.HttpWebRequest]::Create($UriOrPath)
        $Req.Method = "GET"
        $Req.Timeout = $TimeoutMs
        $Req.ReadWriteTimeout = $TimeoutMs
        $Req.UserAgent = "UEZEST-Launcher/4.6.0"
        $Resp = $null
        try {
            $Resp = $Req.GetResponse()
            $Stream = $Resp.GetResponseStream()
            $Reader = New-Object System.IO.StreamReader($Stream, [System.Text.Encoding]::UTF8)
            try {
                $Body = $Reader.ReadToEnd()
            } finally {
                $Reader.Close()
            }
            return ($Body | ConvertFrom-Json)
        } finally {
            if ($Resp) { $Resp.Close() }
        }
    }
    $LocalPath = $UriOrPath
    if ($UriOrPath -match '^file://') {
        $LocalPath = ([System.Uri]$UriOrPath).LocalPath
    }
    if (-not (Test-Path -LiteralPath $LocalPath)) {
        throw "Local JSON resource not found: $LocalPath"
    }
    $Text = [System.IO.File]::ReadAllText($LocalPath, [System.Text.Encoding]::UTF8)
    return ($Text | ConvertFrom-Json)
}

function Test-ServerPortsParallel([string]$HostName, [int[]]$Ports, [int]$TimeoutMs = 1200) {
    $Results = @{}
    $Sockets = @()
    foreach ($P in $Ports) {
        $Results[$P] = $false
        try {
            $Tcp = New-Object System.Net.Sockets.TcpClient
            $Async = $Tcp.BeginConnect($HostName, $P, $null, $null)
            $Sockets += [pscustomobject]@{
                Port = $P
                Client = $Tcp
                Async = $Async
            }
        } catch {
            $Results[$P] = $false
        }
    }

    $Sw = [System.Diagnostics.Stopwatch]::StartNew()
    while ($Sw.ElapsedMilliseconds -lt $TimeoutMs) {
        $AllDone = $true
        foreach ($S in $Sockets) {
            if (-not $S.Async.IsCompleted) {
                $AllDone = $false
                break
            }
        }
        if ($AllDone) { break }
        Start-Sleep -Milliseconds 25
    }

    foreach ($S in $Sockets) {
        try {
            if ($S.Async.IsCompleted -and $S.Client.Connected) {
                $S.Client.EndConnect($S.Async)
                $Results[$S.Port] = $true
            }
        } catch {
            $Results[$S.Port] = $false
        } finally {
            try { $S.Client.Close() } catch {}
            try { $S.Client.Dispose() } catch {}
        }
    }
    return $Results
}

# ---------------------------------------------------------------------------
# Path Traversal, SHA-256 & Delta Checking
# ---------------------------------------------------------------------------

function Resolve-SafeTargetPath([string]$RootDir, [string]$RelPath) {
    if ([string]::IsNullOrWhiteSpace($RelPath)) {
        throw "Manifest entry has empty relative path."
    }
    if ($RelPath.IndexOf([char]0) -ge 0) {
        throw "Invalid null byte in manifest path: $RelPath"
    }
    if ($RelPath.StartsWith("/") -or $RelPath.StartsWith("\") -or $RelPath.Contains(":")) {
        throw "Path traversal rejected (rooted or drive-qualified path): $RelPath"
    }
    $Segments = $RelPath -split '[/\\]'
    foreach ($Seg in $Segments) {
        if ([string]::IsNullOrEmpty($Seg) -or $Seg -eq "." -or $Seg -eq "..") {
            throw "Path traversal rejected (invalid segment '$Seg'): $RelPath"
        }
    }
    $FullRoot = [System.IO.Path]::GetFullPath($RootDir).TrimEnd('\') + '\'
    $Joined = Join-Path $RootDir ($RelPath -replace '/', '\')
    $Candidate = [System.IO.Path]::GetFullPath($Joined)
    if (-not $Candidate.StartsWith($FullRoot, [System.StringComparison]::OrdinalIgnoreCase)) {
        throw "Path traversal rejected (escapes GameRoot): $RelPath"
    }
    return $Candidate
}

function Resolve-PatchEntryUrl([string]$BaseUrl, [string]$EntryUrlOrPath) {
    if ([string]::IsNullOrWhiteSpace($EntryUrlOrPath)) {
        throw "Manifest entry has empty url."
    }
    $Clean = $EntryUrlOrPath.Trim()
    if ($Clean.StartsWith("/") -or $Clean.StartsWith("\") -or $Clean.Contains(":")) {
        throw "Invalid relative patch entry URL: $EntryUrlOrPath"
    }
    $Segments = $Clean -split '[/\\]'
    foreach ($Seg in $Segments) {
        if ([string]::IsNullOrEmpty($Seg) -or $Seg -eq "." -or $Seg -eq "..") {
            throw "Path traversal rejected in entry URL '$EntryUrlOrPath'"
        }
    }
    if ($BaseUrl -match '^https?://') {
        $EscapedSegments = @()
        foreach ($Seg in $Segments) {
            $EscapedSegments += [System.Uri]::EscapeDataString($Seg)
        }
        $RelUri = $EscapedSegments -join "/"
        $BaseUri = New-Object System.Uri($BaseUrl)
        $FullUri = New-Object System.Uri($BaseUri, $RelUri)
        return $FullUri.AbsoluteUri
    }
    $LocalBase = $BaseUrl
    if ($BaseUrl -match '^file://') {
        $LocalBase = ([System.Uri]$BaseUrl).LocalPath
    }
    return (Join-Path $LocalBase ($Segments -join '\'))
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
        $Fs.Close()
        $Sha.Dispose()
    }
}

function Test-IsRemoteVersionNewer([string]$RemoteVer, [string]$LocalVer) {
    if ([string]::IsNullOrWhiteSpace($RemoteVer) -or [string]::IsNullOrWhiteSpace($LocalVer)) {
        return $false
    }
    $RClean = ($RemoteVer.Trim().TrimStart('v', 'V') -split '[^0-9\.]')[0]
    $LClean = ($LocalVer.Trim().TrimStart('v', 'V') -split '[^0-9\.]')[0]
    try {
        $RV = [System.Version]$RClean
        $LV = [System.Version]$LClean
        return ($RV -gt $LV)
    } catch {
        return ($RemoteVer.Trim() -ne $LocalVer.Trim())
    }
}

function Invoke-PatchDeltaCheck {
    param(
        [string]$RootDir,
        [object]$PatchManifest,
        [string]$ResolvedPatchBaseUrl,
        [string]$LocalVer,
        [object]$ReleaseManifest
    )

    if (-not $PatchManifest -or $null -eq $PatchManifest.files) {
        throw "Invalid patch_manifest.json: missing 'files' array."
    }

    $DeltaItems = New-Object System.Collections.Generic.List[object]
    $MissingCount = 0
    $MismatchCount = 0
    [int64]$PendingBytes = 0
    $TotalFiles = 0

    foreach ($Entry in $PatchManifest.files) {
        $TotalFiles++
        $RelPath = [string]$Entry.path
        $TargetPath = Resolve-SafeTargetPath -RootDir $RootDir -RelPath $RelPath
        $EntryUrlField = if ($Entry.url) { [string]$Entry.url } else { $RelPath }
        $SourceUrl = Resolve-PatchEntryUrl -BaseUrl $ResolvedPatchBaseUrl -EntryUrlOrPath $EntryUrlField
        [int64]$ExpectedSize = [int64]$Entry.sizeBytes
        $ExpectedSha = ([string]$Entry.sha256).Trim().ToLowerInvariant()
        if ($ExpectedSha -notmatch '^[0-9a-f]{64}$') {
            throw "Invalid SHA-256 hash in manifest for '$RelPath': '$($Entry.sha256)'"
        }

        $NeedsDownload = $false
        $Reason = ""
        if (-not [System.IO.File]::Exists($TargetPath)) {
            $MissingCount++
            $NeedsDownload = $true
            $Reason = "Missing"
        } else {
            $Fi = New-Object System.IO.FileInfo($TargetPath)
            if ($Fi.Length -ne $ExpectedSize) {
                $MismatchCount++
                $NeedsDownload = $true
                $Reason = "SizeMismatch"
            } else {
                $ActualSha = Get-FileSha256Lower -FilePath $TargetPath
                if ($ActualSha -ne $ExpectedSha) {
                    $MismatchCount++
                    $NeedsDownload = $true
                    $Reason = "HashMismatch"
                }
            }
        }

        if ($NeedsDownload) {
            $PendingBytes += $ExpectedSize
            $DeltaItems.Add([pscustomobject]@{
                RelPath    = $RelPath
                TargetPath = $TargetPath
                SourceUrl  = $SourceUrl
                SizeBytes  = $ExpectedSize
                Sha256     = $ExpectedSha
                Reason     = $Reason
            })
        }
    }

    $State = "UpToDate"
    if ($DeltaItems.Count -gt 0) {
        $State = "DeltaNeeded"
    } elseif ($ReleaseManifest -and $ReleaseManifest.version -and (Test-IsRemoteVersionNewer -RemoteVer ([string]$ReleaseManifest.version) -LocalVer $LocalVer)) {
        $State = "UpdateAvailable"
    }

    return [pscustomobject]@{
        State         = $State
        TotalFiles    = $TotalFiles
        MissingCount  = $MissingCount
        MismatchCount = $MismatchCount
        PendingBytes  = $PendingBytes
        DeltaItems    = $DeltaItems
    }
}

# ---------------------------------------------------------------------------
# Incremental Downloader (.tmp + Retry + HTTP Range 206 + Pre-Replace Verify)
# ---------------------------------------------------------------------------

function Download-SinglePatchItem {
    param(
        [object]$Item,
        [int]$Index,
        [int]$TotalCount,
        [int64]$CompletedBytesBefore,
        [int64]$TotalPendingBytes,
        [scriptblock]$ProgressCallback
    )

    $TargetDir = Split-Path -Parent $Item.TargetPath
    if (-not (Test-Path -LiteralPath $TargetDir)) {
        [void](New-Item -ItemType Directory -Path $TargetDir -Force)
    }

    $TmpPath = $Item.TargetPath + ".tmp"
    $MaxRetries = 3
    $BackoffSeconds = @(1, 2, 4)

    # Pre-check existing .tmp if an interrupted download left a complete valid file
    if (Test-Path -LiteralPath $TmpPath) {
        $TmpInfo = New-Object System.IO.FileInfo($TmpPath)
        if ($TmpInfo.Length -eq $Item.SizeBytes) {
            $TmpSha = Get-FileSha256Lower -FilePath $TmpPath
            if ($TmpSha -eq $Item.Sha256) {
                if ($ProgressCallback) {
                    & $ProgressCallback $Index $TotalCount $Item.RelPath $Item.SizeBytes $Item.SizeBytes ($CompletedBytesBefore + $Item.SizeBytes) $TotalPendingBytes
                }
                Move-Item -LiteralPath $TmpPath -Destination $Item.TargetPath -Force
                return
            }
            Remove-Item -LiteralPath $TmpPath -Force -ErrorAction SilentlyContinue
        } elseif ($TmpInfo.Length -gt $Item.SizeBytes) {
            Remove-Item -LiteralPath $TmpPath -Force -ErrorAction SilentlyContinue
        }
    }

    $LastError = $null
    for ($Attempt = 0; $Attempt -le $MaxRetries; $Attempt++) {
        if ($Attempt -gt 0) {
            $WaitSec = $BackoffSeconds[$Attempt - 1]
            $EndWait = [DateTime]::UtcNow.AddSeconds($WaitSec)
            while ([DateTime]::UtcNow -lt $EndWait) {
                if (-not $NoGui) {
                    $AppType = 'System.Windows.Forms.Application' -as [type]
                    if ($AppType) { $AppType::DoEvents() }
                }
                Start-Sleep -Milliseconds 50
            }
        }

        try {
            if ($Item.SourceUrl -notmatch '^https?://') {
                $SrcLocal = $Item.SourceUrl
                if ($Item.SourceUrl -match '^file://') {
                    $SrcLocal = ([System.Uri]$Item.SourceUrl).LocalPath
                }
                if (-not (Test-Path -LiteralPath $SrcLocal)) {
                    throw "Source patch file not found: $SrcLocal"
                }
                [System.IO.File]::Copy($SrcLocal, $TmpPath, $true)
                if ($ProgressCallback) {
                    & $ProgressCallback $Index $TotalCount $Item.RelPath $Item.SizeBytes $Item.SizeBytes ($CompletedBytesBefore + $Item.SizeBytes) $TotalPendingBytes
                }
            } else {
                [int64]$ResumeOffset = 0
                if (Test-Path -LiteralPath $TmpPath) {
                    $ResumeInfo = New-Object System.IO.FileInfo($TmpPath)
                    if ($ResumeInfo.Length -gt 0 -and $ResumeInfo.Length -lt $Item.SizeBytes) {
                        $ResumeOffset = $ResumeInfo.Length
                    } else {
                        Remove-Item -LiteralPath $TmpPath -Force -ErrorAction SilentlyContinue
                    }
                }

                $Resp = $null
                $IsRange206 = $false
                try {
                    $Req = [System.Net.HttpWebRequest]::Create($Item.SourceUrl)
                    $Req.Method = "GET"
                    $Req.Timeout = 15000
                    $Req.ReadWriteTimeout = 30000
                    $Req.UserAgent = "UEZEST-Launcher/4.6.0"
                    if ($ResumeOffset -gt 0) {
                        $Req.AddRange($ResumeOffset)
                    }
                    $Resp = $Req.GetResponse()
                    $IsRange206 = ([int]$Resp.StatusCode -eq 206)
                } catch [System.Net.WebException] {
                    $ExResp = $_.Exception.Response
                    if ($ExResp -and ([int]$ExResp.StatusCode -eq 416) -and ($ResumeOffset -gt 0)) {
                        try { $ExResp.Close() } catch {}
                        Remove-Item -LiteralPath $TmpPath -Force -ErrorAction SilentlyContinue
                        $ResumeOffset = 0
                        $Req2 = [System.Net.HttpWebRequest]::Create($Item.SourceUrl)
                        $Req2.Method = "GET"
                        $Req2.Timeout = 15000
                        $Req2.ReadWriteTimeout = 30000
                        $Req2.UserAgent = "UEZEST-Launcher/4.6.0"
                        $Resp = $Req2.GetResponse()
                        $IsRange206 = $false
                    } else {
                        if ($ExResp) { try { $ExResp.Close() } catch {} }
                        throw
                    }
                }

                try {
                    $FileMode = if ($IsRange206 -and $ResumeOffset -gt 0) { [System.IO.FileMode]::Append } else { [System.IO.FileMode]::Create }
                    [int64]$CurrentFileBytes = if ($IsRange206 -and $ResumeOffset -gt 0) { $ResumeOffset } else { 0 }

                    $RespStream = $Resp.GetResponseStream()
                    $OutStream = [System.IO.File]::Open($TmpPath, $FileMode, [System.IO.FileAccess]::Write, [System.IO.FileShare]::None)
                    try {
                        $Buffer = New-Object byte[] 65536
                        $LastPumpMs = [Environment]::TickCount
                        while ($true) {
                            $Read = $RespStream.Read($Buffer, 0, $Buffer.Length)
                            if ($Read -le 0) { break }
                            $OutStream.Write($Buffer, 0, $Read)
                            $CurrentFileBytes += $Read
                            if ($ProgressCallback) {
                                $NowMs = [Environment]::TickCount
                                if (($NowMs - $LastPumpMs) -ge 40 -or $CurrentFileBytes -ge $Item.SizeBytes) {
                                    $LastPumpMs = $NowMs
                                    & $ProgressCallback $Index $TotalCount $Item.RelPath $CurrentFileBytes $Item.SizeBytes ($CompletedBytesBefore + $CurrentFileBytes) $TotalPendingBytes
                                }
                            }
                        }
                        $OutStream.Flush()
                    } finally {
                        $OutStream.Close()
                        $RespStream.Close()
                    }
                } finally {
                    if ($Resp) { $Resp.Close() }
                }
            }

            # Mandatory pre-replace size & SHA-256 verification
            if (-not (Test-Path -LiteralPath $TmpPath)) {
                throw "Temp download file missing after write: $TmpPath"
            }
            $FinalInfo = New-Object System.IO.FileInfo($TmpPath)
            if ($FinalInfo.Length -ne $Item.SizeBytes) {
                Remove-Item -LiteralPath $TmpPath -Force -ErrorAction SilentlyContinue
                throw "Downloaded size mismatch for $($Item.RelPath): got $($FinalInfo.Length), expected $($Item.SizeBytes)"
            }
            $ActualSha = Get-FileSha256Lower -FilePath $TmpPath
            if ($ActualSha -ne $Item.Sha256) {
                Remove-Item -LiteralPath $TmpPath -Force -ErrorAction SilentlyContinue
                throw "Downloaded SHA-256 mismatch for $($Item.RelPath): got $ActualSha, expected $($Item.Sha256)"
            }

            Move-Item -LiteralPath $TmpPath -Destination $Item.TargetPath -Force
            return
        } catch {
            $LastError = $_
        }
    }

    throw "Failed to patch '$($Item.RelPath)' after $($MaxRetries + 1) attempts: $($LastError.Exception.Message)"
}

function Invoke-ApplyPatchDelta {
    param(
        [object]$DeltaResult,
        [scriptblock]$ProgressCallback
    )
    $Items = $DeltaResult.DeltaItems
    $TotalCount = $Items.Count
    [int64]$TotalPending = [int64]$DeltaResult.PendingBytes
    [int64]$CompletedBytes = 0

    for ($i = 0; $i -lt $TotalCount; $i++) {
        $Item = $Items[$i]
        Download-SinglePatchItem `
            -Item $Item `
            -Index ($i + 1) `
            -TotalCount $TotalCount `
            -CompletedBytesBefore $CompletedBytes `
            -TotalPendingBytes $TotalPending `
            -ProgressCallback $ProgressCallback
        $CompletedBytes += [int64]$Item.SizeBytes
    }
}

# ---------------------------------------------------------------------------
# GameUserSettings.ini Load / Save (Preserving Unrelated Sections & Keys)
# ---------------------------------------------------------------------------

function Normalize-ResolutionString([string]$Val) {
    if ([string]::IsNullOrWhiteSpace($Val)) { return "" }
    $Norm = $Val.Trim().ToLowerInvariant()
    if ($ValidResolutions -contains $Norm) {
        return $Norm
    }
    throw "Unsupported -Resolution '$Val'. Allowed: $($ValidResolutions -join ', ')"
}

function Normalize-WindowModeString([string]$Val) {
    if ([string]::IsNullOrWhiteSpace($Val)) { return "" }
    switch ($Val.Trim().ToLowerInvariant()) {
        "windowed" { return "Windowed" }
        "borderless" { return "Borderless" }
        "borderless windowed" { return "Borderless" }
        "fullscreen" { return "Fullscreen" }
        default { throw "Unsupported -WindowMode '$Val'. Allowed: Windowed, Borderless, Fullscreen" }
    }
}

function Normalize-GraphicsRHIString([string]$Val) {
    if ([string]::IsNullOrWhiteSpace($Val)) { return "" }
    switch ($Val.Trim().ToUpperInvariant()) {
        "DX11" { return "DX11" }
        "DX12" { return "DX12" }
        default { throw "Unsupported -GraphicsRHI '$Val'. Allowed: DX11, DX12" }
    }
}

function Parse-OptionalBoolString([string]$Val, [string]$ParamName) {
    if ([string]::IsNullOrWhiteSpace($Val)) { return $null }
    switch ($Val.Trim().ToLowerInvariant()) {
        "true" { return $true }
        "1"    { return $true }
        "yes"  { return $true }
        "false" { return $false }
        "0"     { return $false }
        "no"    { return $false }
        default { throw "Unsupported $ParamName '$Val'. Allowed: true or false" }
    }
}

function Read-IniSections([string]$IniPath) {
    $Map = @{}
    if (-not (Test-Path -LiteralPath $IniPath)) {
        return $Map
    }
    $CurrentSection = ""
    $Lines = [System.IO.File]::ReadAllLines($IniPath, [System.Text.Encoding]::UTF8)
    foreach ($Line in $Lines) {
        $Trim = $Line.Trim()
        if ($Trim.StartsWith("[") -and $Trim.EndsWith("]")) {
            $CurrentSection = $Trim.Substring(1, $Trim.Length - 2)
            if (-not $Map.ContainsKey($CurrentSection)) {
                $Map[$CurrentSection] = @{}
            }
        } elseif ($Trim.Length -gt 0 -and (-not $Trim.StartsWith(";")) -and (-not $Trim.StartsWith("#"))) {
            $EqIdx = $Trim.IndexOf("=")
            if ($EqIdx -gt 0) {
                $Key = $Trim.Substring(0, $EqIdx).Trim()
                $Val = $Trim.Substring($EqIdx + 1).Trim()
                if (-not $Map.ContainsKey($CurrentSection)) {
                    $Map[$CurrentSection] = @{}
                }
                $Map[$CurrentSection][$Key] = $Val
            }
        }
    }
    return $Map
}

function Get-IniValueIgnoreCase([hashtable]$SectionMap, [string]$SectionName, [string]$KeyName) {
    foreach ($SecKey in $SectionMap.Keys) {
        if ($SecKey.Equals($SectionName, [System.StringComparison]::OrdinalIgnoreCase)) {
            $Inner = $SectionMap[$SecKey]
            foreach ($K in $Inner.Keys) {
                if ($K.Equals($KeyName, [System.StringComparison]::OrdinalIgnoreCase)) {
                    return $Inner[$K]
                }
            }
        }
    }
    return $null
}

function Load-LauncherSettings([string]$IniPath) {
    $Settings = [ordered]@{
        GraphicsRHI    = "DX11"
        Resolution     = "1280x720"
        WindowMode     = "Windowed"
        QualityPreset  = 2
        LightingMood   = 0
        NightMode      = $false
        MuteAudio      = $false
        GrassFoliage   = $true
        WetRoadPbr     = $true
        MagicCircleVfx = $true
        VolumetricSun  = $true
        WeatherRain    = $false
        CharRimAndDof  = $true
        CombatShake    = $true
        UiTheme        = 0
        CloudShadows   = $true
    }

    $ParseIniBool = {
        param($RawVal, [bool]$DefaultVal)
        if ($null -eq $RawVal) { return $DefaultVal }
        $T = ([string]$RawVal).Trim()
        if ($T.Equals("True", [System.StringComparison]::OrdinalIgnoreCase) -or $T -eq "1") { return $true }
        if ($T.Equals("False", [System.StringComparison]::OrdinalIgnoreCase) -or $T -eq "0") { return $false }
        return $DefaultVal
    }

    $Ini = Read-IniSections -IniPath $IniPath
    $SecGUS = "/Script/Engine.GameUserSettings"
    $SecScal = "ScalabilityGroups"
    $SecRan = "/Script/RanNetBridge.RanLauncherSettings"

    $ResX = Get-IniValueIgnoreCase $Ini $SecGUS "ResolutionSizeX"
    $ResY = Get-IniValueIgnoreCase $Ini $SecGUS "ResolutionSizeY"
    if ($ResX -and $ResY) {
        $Candidate = "$ResX" + "x" + "$ResY"
        if ($ValidResolutions -contains $Candidate) {
            $Settings.Resolution = $Candidate
        }
    }

    $FsRaw = Get-IniValueIgnoreCase $Ini $SecGUS "FullscreenMode"
    if ($null -ne $FsRaw) {
        switch ([string]$FsRaw) {
            "0" { $Settings.WindowMode = "Fullscreen" }
            "1" { $Settings.WindowMode = "Borderless" }
            "2" { $Settings.WindowMode = "Windowed" }
        }
    }

    # Match FRanGraphicsOptimizer::ResolveSavedGraphicsPreset
    $OverallRaw = Get-IniValueIgnoreCase $Ini $SecGUS "OverallScalabilityLevel"
    $ResolvedTier = -1
    if ($null -ne $OverallRaw) {
        [int]$ParsedOverall = -1
        if ([int]::TryParse([string]$OverallRaw, [ref]$ParsedOverall) -and $ParsedOverall -ge 0) {
            $ResolvedTier = [Math]::Max(0, [Math]::Min(3, $ParsedOverall))
        }
    }
    if ($ResolvedTier -lt 0) {
        $Vd = Get-IniValueIgnoreCase $Ini $SecScal "sg.ViewDistanceQuality"
        $Tx = Get-IniValueIgnoreCase $Ini $SecScal "sg.TextureQuality"
        $Sh = Get-IniValueIgnoreCase $Ini $SecScal "sg.ShadowQuality"
        [int]$VdI = -1; [int]$TxI = -1; [int]$ShI = -1
        if (([int]::TryParse([string]$Vd, [ref]$VdI)) -and ([int]::TryParse([string]$Tx, [ref]$TxI)) -and ([int]::TryParse([string]$Sh, [ref]$ShI))) {
            if ($VdI -eq $TxI -and $TxI -eq $ShI -and $VdI -ge 0 -and $VdI -le 3) {
                $ResolvedTier = $VdI
            }
        }
    }
    if ($ResolvedTier -ge 0) {
        $Settings.QualityPreset = $ResolvedTier
    }

    $NightVal = & $ParseIniBool (Get-IniValueIgnoreCase $Ini $SecRan "bNightMode") $false
    $MoodRaw = Get-IniValueIgnoreCase $Ini $SecRan "LightingMood"
    [int]$ParsedMood = -1
    if ($null -ne $MoodRaw -and [int]::TryParse([string]$MoodRaw, [ref]$ParsedMood) -and $ParsedMood -ge 0 -and $ParsedMood -le 2) {
        $Settings.LightingMood = $ParsedMood
    } else {
        $Settings.LightingMood = if ($NightVal) { 2 } else { 0 }
    }
    $Settings.NightMode = ($Settings.LightingMood -eq 2)

    $Settings.MuteAudio      = & $ParseIniBool (Get-IniValueIgnoreCase $Ini $SecRan "bMuteAudio") $false
    $Settings.GrassFoliage   = & $ParseIniBool (Get-IniValueIgnoreCase $Ini $SecRan "bGrassFoliageEnabled") $true
    $Settings.WetRoadPbr     = & $ParseIniBool (Get-IniValueIgnoreCase $Ini $SecRan "bWetRoadPbrEnabled") $true
    $Settings.MagicCircleVfx = & $ParseIniBool (Get-IniValueIgnoreCase $Ini $SecRan "bMagicCircleVfxEnabled") $true
    $Settings.VolumetricSun  = & $ParseIniBool (Get-IniValueIgnoreCase $Ini $SecRan "bVolumetricSunEnabled") $true
    $Settings.WeatherRain    = & $ParseIniBool (Get-IniValueIgnoreCase $Ini $SecRan "bWeatherRainEnabled") $false
    $Settings.CharRimAndDof  = & $ParseIniBool (Get-IniValueIgnoreCase $Ini $SecRan "bCharRimAndDofEnabled") $true
    $Settings.CombatShake    = & $ParseIniBool (Get-IniValueIgnoreCase $Ini $SecRan "bCombatShakeEnabled") $true
    $Settings.CloudShadows   = & $ParseIniBool (Get-IniValueIgnoreCase $Ini $SecRan "bCloudShadowsEnabled") $true

    $ThemeRaw = Get-IniValueIgnoreCase $Ini $SecRan "UiThemeMode"
    [int]$ParsedTheme = 0
    if ($null -ne $ThemeRaw -and [int]::TryParse([string]$ThemeRaw, [ref]$ParsedTheme)) {
        $Settings.UiTheme = [Math]::Max(0, [Math]::Min(1, $ParsedTheme))
    }

    $RhiRaw = Get-IniValueIgnoreCase $Ini $SecRan "GraphicsRHI"
    if ($null -ne $RhiRaw) {
        $RhiTrim = ([string]$RhiRaw).Trim().ToUpperInvariant()
        if ($RhiTrim -eq "DX12") {
            $Settings.GraphicsRHI = "DX12"
        } else {
            $Settings.GraphicsRHI = "DX11"
        }
    }

    return $Settings
}

function Save-LauncherSettings([string]$IniPath, [hashtable]$Settings) {
    $Parts = $Settings.Resolution -split 'x'
    $ResW = [int]$Parts[0]
    $ResH = [int]$Parts[1]
    $FsMode = switch ($Settings.WindowMode) {
        "Fullscreen" { 0 }
        "Borderless" { 1 }
        default      { 2 }
    }
    $Tier = [Math]::Max(0, [Math]::Min(3, [int]$Settings.QualityPreset))
    $ResQuality = switch ($Tier) {
        0 { 75 }
        1 { 85 }
        default { 100 }
    }
    $Mood = [Math]::Max(0, [Math]::Min(2, [int]$Settings.LightingMood))
    $Theme = [Math]::Max(0, [Math]::Min(1, [int]$Settings.UiTheme))
    $RhiVal = if ($Settings.GraphicsRHI -and ([string]$Settings.GraphicsRHI).Trim().ToUpperInvariant() -eq "DX12") { "DX12" } else { "DX11" }
    $BoolToIni = { param([bool]$V) if ($V) { "True" } else { "False" } }

    $Updates = [ordered]@{
        "/Script/Engine.GameUserSettings" = [ordered]@{
            "ResolutionSizeX"                  = "$ResW"
            "ResolutionSizeY"                  = "$ResH"
            "LastUserConfirmedResolutionSizeX" = "$ResW"
            "LastUserConfirmedResolutionSizeY" = "$ResH"
            "FullscreenMode"                   = "$FsMode"
            "LastConfirmedFullscreenMode"      = "$FsMode"
        }
        "ScalabilityGroups" = [ordered]@{
            "sg.ResolutionQuality" = "$ResQuality"
        }
        "/Script/RanNetBridge.RanLauncherSettings" = [ordered]@{
            "GraphicsRHI"            = "$RhiVal"
            "bNightMode"             = (& $BoolToIni ($Mood -eq 2))
            "bMuteAudio"             = (& $BoolToIni ([bool]$Settings.MuteAudio))
            "bGrassFoliageEnabled"   = (& $BoolToIni ([bool]$Settings.GrassFoliage))
            "bWetRoadPbrEnabled"     = (& $BoolToIni ([bool]$Settings.WetRoadPbr))
            "bMagicCircleVfxEnabled" = (& $BoolToIni ([bool]$Settings.MagicCircleVfx))
            "bVolumetricSunEnabled"  = (& $BoolToIni ([bool]$Settings.VolumetricSun))
            "LightingMood"           = "$Mood"
            "bWeatherRainEnabled"    = (& $BoolToIni ([bool]$Settings.WeatherRain))
            "bCharRimAndDofEnabled"  = (& $BoolToIni ([bool]$Settings.CharRimAndDof))
            "bCombatShakeEnabled"    = (& $BoolToIni ([bool]$Settings.CombatShake))
            "UiThemeMode"            = "$Theme"
            "bCloudShadowsEnabled"   = (& $BoolToIni ([bool]$Settings.CloudShadows))
        }
    }
    foreach ($Sk in $ScalabilityKeys) {
        $Updates["ScalabilityGroups"][$Sk] = "$Tier"
    }

    $ExistingLines = @()
    if (Test-Path -LiteralPath $IniPath) {
        $ExistingLines = [System.IO.File]::ReadAllLines($IniPath, [System.Text.Encoding]::UTF8)
    }

    $OutputLines = New-Object System.Collections.Generic.List[string]
    $SeenSections = New-Object 'System.Collections.Generic.HashSet[string]' ([System.StringComparer]::OrdinalIgnoreCase)
    $CurrentSection = $null
    $CurrentKeysWritten = $null

    $FlushMissingInSection = {
        param($SecName, $WrittenSet, $OutList)
        if ([string]::IsNullOrEmpty($SecName)) { return }
        foreach ($TargetSec in $Updates.Keys) {
            if ($TargetSec.Equals($SecName, [System.StringComparison]::OrdinalIgnoreCase)) {
                $Desired = $Updates[$TargetSec]
                foreach ($K in $Desired.Keys) {
                    if (-not $WrittenSet.Contains($K)) {
                        $OutList.Add("$K=$($Desired[$K])")
                        [void]$WrittenSet.Add($K)
                    }
                }
            }
        }
    }

    foreach ($Line in $ExistingLines) {
        $Trim = $Line.Trim()
        if ($Trim.StartsWith("[") -and $Trim.EndsWith("]")) {
            & $FlushMissingInSection $CurrentSection $CurrentKeysWritten $OutputLines
            $CurrentSection = $Trim.Substring(1, $Trim.Length - 2)
            [void]$SeenSections.Add($CurrentSection)
            $CurrentKeysWritten = New-Object 'System.Collections.Generic.HashSet[string]' ([System.StringComparer]::OrdinalIgnoreCase)
            $OutputLines.Add($Line)
            continue
        }

        $Replaced = $false
        if ($CurrentSection -and $Trim.Length -gt 0 -and (-not $Trim.StartsWith(";")) -and (-not $Trim.StartsWith("#"))) {
            $EqIdx = $Trim.IndexOf("=")
            if ($EqIdx -gt 0) {
                $Key = $Trim.Substring(0, $EqIdx).Trim()
                foreach ($TargetSec in $Updates.Keys) {
                    if ($TargetSec.Equals($CurrentSection, [System.StringComparison]::OrdinalIgnoreCase)) {
                        $Desired = $Updates[$TargetSec]
                        foreach ($DesiredKey in $Desired.Keys) {
                            if ($DesiredKey.Equals($Key, [System.StringComparison]::OrdinalIgnoreCase)) {
                                $OutputLines.Add("$DesiredKey=$($Desired[$DesiredKey])")
                                [void]$CurrentKeysWritten.Add($DesiredKey)
                                $Replaced = $true
                                break
                            }
                        }
                        break
                    }
                }
            }
        }

        if (-not $Replaced) {
            $OutputLines.Add($Line)
        }
    }

    & $FlushMissingInSection $CurrentSection $CurrentKeysWritten $OutputLines

    foreach ($TargetSec in $Updates.Keys) {
        if (-not $SeenSections.Contains($TargetSec)) {
            if ($OutputLines.Count -gt 0 -and $OutputLines[$OutputLines.Count - 1] -ne "") {
                $OutputLines.Add("")
            }
            $OutputLines.Add("[$TargetSec]")
            $Desired = $Updates[$TargetSec]
            foreach ($K in $Desired.Keys) {
                $OutputLines.Add("$K=$($Desired[$K])")
            }
        }
    }

    $ParentDir = Split-Path -Parent $IniPath
    if (-not [string]::IsNullOrWhiteSpace($ParentDir) -and (-not (Test-Path -LiteralPath $ParentDir))) {
        [void](New-Item -ItemType Directory -Path $ParentDir -Force)
    }

    $TmpIni = $IniPath + ".tmp"
    $Utf8NoBom = New-Object System.Text.UTF8Encoding($false)
    $ContentText = ($OutputLines -join "`r`n") + "`r`n"
    [System.IO.File]::WriteAllText($TmpIni, $ContentText, $Utf8NoBom)
    Move-Item -LiteralPath $TmpIni -Destination $IniPath -Force
}

function Build-GameLaunchArgs([hashtable]$Settings, [string[]]$Extra) {
    $Parts = $Settings.Resolution -split 'x'
    $ArgsList = New-Object System.Collections.Generic.List[string]
    if ($Settings.GraphicsRHI -and ([string]$Settings.GraphicsRHI).Trim().ToUpperInvariant() -eq "DX12") {
        $ArgsList.Add("-dx12")
    } else {
        $ArgsList.Add("-dx11")
    }
    $ArgsList.Add("-ResX=$($Parts[0])")
    $ArgsList.Add("-ResY=$($Parts[1])")
    switch ($Settings.WindowMode) {
        "Fullscreen" {
            $ArgsList.Add("-fullscreen")
        }
        "Borderless" {
            $ArgsList.Add("-windowed")
            $ArgsList.Add("-noborder")
        }
        default {
            $ArgsList.Add("-windowed")
        }
    }
    $Mood = [Math]::Max(0, [Math]::Min(2, [int]$Settings.LightingMood))
    $Theme = [Math]::Max(0, [Math]::Min(1, [int]$Settings.UiTheme))
    $ArgsList.Add("-RanTestLightingMood=$Mood")
    if ($Mood -eq 2) {
        $ArgsList.Add("-RanNightMode")
    }
    if ($Settings.MuteAudio) {
        $ArgsList.Add("-RanMuteAudio")
    }
    $ArgsList.Add("-RanWeatherRain=$(if ($Settings.WeatherRain) { 1 } else { 0 })")
    $ArgsList.Add("-RanCloudShadows=$(if ($Settings.CloudShadows) { 1 } else { 0 })")
    $ArgsList.Add("-RanCharRim=$(if ($Settings.CharRimAndDof) { 1 } else { 0 })")
    $ArgsList.Add("-RanCombatShake=$(if ($Settings.CombatShake) { 1 } else { 0 })")
    $ArgsList.Add("-RanTestGrass=$(if ($Settings.GrassFoliage) { 1 } else { 0 })")
    $ArgsList.Add("-RanTestWetRoad=$(if ($Settings.WetRoadPbr) { 1 } else { 0 })")
    $ArgsList.Add("-RanTestMagicCircle=$(if ($Settings.MagicCircleVfx) { 1 } else { 0 })")
    $ArgsList.Add("-RanTestVolSun=$(if ($Settings.VolumetricSun) { 1 } else { 0 })")
    $ArgsList.Add("-RanUiTheme=$Theme")
    if ($Extra) {
        foreach ($E in $Extra) {
            if (-not [string]::IsNullOrWhiteSpace($E)) {
                $ArgsList.Add($E)
            }
        }
    }
    return $ArgsList.ToArray()
}

# ---------------------------------------------------------------------------
# Initialization: Resolve Root, Version, Sync Meta, Config & Overrides
# ---------------------------------------------------------------------------

$ResolvedGameRoot = Resolve-GameRootPath -RequestedRoot $GameRoot -BaseScriptDir $ScriptDir
$ExePath = Find-GameExecutable -RootDir $ResolvedGameRoot
$ResolvedConfigPath = if ([string]::IsNullOrWhiteSpace($ConfigPath)) {
    Join-Path $env:LOCALAPPDATA "UEZEST\Saved\Config\Windows\GameUserSettings.ini"
} else {
    [System.IO.Path]::GetFullPath($ConfigPath)
}

$LocalVer = $DefaultVersion
$PatchVer = $DefaultPatchVer
$GameVer = $DefaultGameVer
$LocalNotes = ""
$VersionRemoteUrl = $DefaultReleaseManifestUrl
$VersionPatchManifestUrl = $DefaultPatchManifestUrl

$VerFileCandidates = @(
    (Join-Path $ResolvedGameRoot "version.json"),
    (Join-Path $ScriptDir "version.json")
)
foreach ($Vf in $VerFileCandidates) {
    $VObj = Read-JsonFileSafe -Path $Vf
    if ($VObj) {
        if ($VObj.version) { $LocalVer = [string]$VObj.version }
        if ($null -ne $VObj.patchVer) { $PatchVer = [int]$VObj.patchVer }
        if ($null -ne $VObj.gameVer) { $GameVer = [int]$VObj.gameVer }
        if ($VObj.remoteVersionUrl) { $VersionRemoteUrl = [string]$VObj.remoteVersionUrl }
        if ($VObj.patchManifestUrl) { $VersionPatchManifestUrl = [string]$VObj.patchManifestUrl }
        if ($VObj.notes) { $LocalNotes = [string]$VObj.notes }
        break
    }
}

$SyncMetaCandidates = @(
    (Join-Path $ResolvedGameRoot "Windows\UEZEST\Content\RanData\client_sync_meta.json"),
    (Join-Path $ScriptDir "Content\RanData\client_sync_meta.json")
)
foreach ($Sm in $SyncMetaCandidates) {
    $SmObj = Read-JsonFileSafe -Path $Sm
    if ($SmObj) {
        if ($null -ne $SmObj.patchVer) { $PatchVer = [int]$SmObj.patchVer }
        if ($null -ne $SmObj.gameVer) { $GameVer = [int]$SmObj.gameVer }
        break
    }
}

$ResolvedReleaseManifestUrl = if (-not [string]::IsNullOrWhiteSpace($ReleaseManifestUrl)) {
    $ReleaseManifestUrl.Trim()
} else {
    $VersionRemoteUrl
}

# Load INI settings and apply CLI overrides
$Settings = Load-LauncherSettings -IniPath $ResolvedConfigPath
$HasCliSettingsOverride = $false

$NormRes = Normalize-ResolutionString $Resolution
if ($NormRes) {
    $Settings.Resolution = $NormRes
    $HasCliSettingsOverride = $true
}
$NormRhi = Normalize-GraphicsRHIString $GraphicsRHI
if ($NormRhi) {
    $Settings.GraphicsRHI = $NormRhi
    $HasCliSettingsOverride = $true
}
$NormWin = Normalize-WindowModeString $WindowMode
if ($NormWin) {
    $Settings.WindowMode = $NormWin
    $HasCliSettingsOverride = $true
}
if ($QualityPreset -ge 0) {
    if ($QualityPreset -gt 3) {
        throw "Unsupported -QualityPreset '$QualityPreset'. Allowed: 0..3"
    }
    $Settings.QualityPreset = $QualityPreset
    $HasCliSettingsOverride = $true
}
if ($LightingMood -ge 0) {
    if ($LightingMood -gt 2) {
        throw "Unsupported -LightingMood '$LightingMood'. Allowed: 0..2"
    }
    $Settings.LightingMood = $LightingMood
    $Settings.NightMode = ($LightingMood -eq 2)
    $HasCliSettingsOverride = $true
} else {
    $NormNight = Parse-OptionalBoolString $NightMode "-NightMode"
    if ($null -ne $NormNight) {
        $Settings.NightMode = $NormNight
        $Settings.LightingMood = if ($NormNight) { 2 } else { 0 }
        $HasCliSettingsOverride = $true
    }
}
$NormMute = Parse-OptionalBoolString $MuteAudio "-MuteAudio"
if ($null -ne $NormMute) {
    $Settings.MuteAudio = $NormMute
    $HasCliSettingsOverride = $true
}
$NormRain = Parse-OptionalBoolString $WeatherRain "-WeatherRain"
if ($null -ne $NormRain) {
    $Settings.WeatherRain = $NormRain
    $HasCliSettingsOverride = $true
}
$NormClouds = Parse-OptionalBoolString $CloudShadows "-CloudShadows"
if ($null -ne $NormClouds) {
    $Settings.CloudShadows = $NormClouds
    $HasCliSettingsOverride = $true
}
$NormCharRim = Parse-OptionalBoolString $CharRimAndDof "-CharRimAndDof"
if ($null -ne $NormCharRim) {
    $Settings.CharRimAndDof = $NormCharRim
    $HasCliSettingsOverride = $true
}
$NormShake = Parse-OptionalBoolString $CombatShake "-CombatShake"
if ($null -ne $NormShake) {
    $Settings.CombatShake = $NormShake
    $HasCliSettingsOverride = $true
}
if ($UiTheme -ge 0) {
    if ($UiTheme -gt 1) {
        throw "Unsupported -UiTheme '$UiTheme'. Allowed: 0..1"
    }
    $Settings.UiTheme = $UiTheme
    $HasCliSettingsOverride = $true
}
$NormGrass = Parse-OptionalBoolString $GrassFoliage "-GrassFoliage"
if ($null -ne $NormGrass) {
    $Settings.GrassFoliage = $NormGrass
    $HasCliSettingsOverride = $true
}
$NormWet = Parse-OptionalBoolString $WetRoadPbr "-WetRoadPbr"
if ($null -ne $NormWet) {
    $Settings.WetRoadPbr = $NormWet
    $HasCliSettingsOverride = $true
}
$NormCircle = Parse-OptionalBoolString $MagicCircleVfx "-MagicCircleVfx"
if ($null -ne $NormCircle) {
    $Settings.MagicCircleVfx = $NormCircle
    $HasCliSettingsOverride = $true
}
$NormSun = Parse-OptionalBoolString $VolumetricSun "-VolumetricSun"
if ($null -ne $NormSun) {
    $Settings.VolumetricSun = $NormSun
    $HasCliSettingsOverride = $true
}

# Helper to resolve manifests & base URL cleanly
function Resolve-ManifestBundle {
    $RelManifest = $null
    $RelError = $null
    try {
        $RelManifest = Fetch-JsonResource -UriOrPath $ResolvedReleaseManifestUrl -TimeoutMs 6000
    } catch {
        $RelError = $_.Exception.Message
    }

    $FinalPatchManifestUrl = if (-not [string]::IsNullOrWhiteSpace($PatchManifestUrl)) {
        $PatchManifestUrl.Trim()
    } elseif ($RelManifest -and $RelManifest.patchManifestUrl) {
        [string]$RelManifest.patchManifestUrl
    } elseif (-not [string]::IsNullOrWhiteSpace($VersionPatchManifestUrl)) {
        $VersionPatchManifestUrl
    } else {
        $DefaultPatchManifestUrl
    }

    $PatchManifest = $null
    $PatchError = $null
    try {
        $PatchManifest = Fetch-JsonResource -UriOrPath $FinalPatchManifestUrl -TimeoutMs 8000
    } catch {
        $PatchError = $_.Exception.Message
    }

    $FinalPatchBaseUrl = ""
    if (-not [string]::IsNullOrWhiteSpace($PatchBaseUrl)) {
        $FinalPatchBaseUrl = Normalize-BaseUrl $PatchBaseUrl
    } elseif ($PatchManifest -and $PatchManifest.patchBaseUrl) {
        $FinalPatchBaseUrl = Normalize-BaseUrl ([string]$PatchManifest.patchBaseUrl)
    } elseif ($RelManifest -and $RelManifest.patchBaseUrl) {
        $FinalPatchBaseUrl = Normalize-BaseUrl ([string]$RelManifest.patchBaseUrl)
    } else {
        $FinalPatchBaseUrl = Normalize-BaseUrl (Resolve-BaseDirectoryUrl $FinalPatchManifestUrl)
    }

    $DownloadUrl = if ($RelManifest -and $RelManifest.downloadUrl) {
        [string]$RelManifest.downloadUrl
    } else {
        $DefaultReleasesPageUrl
    }

    return [pscustomobject]@{
        ReleaseManifest  = $RelManifest
        ReleaseError     = $RelError
        PatchManifestUrl = $FinalPatchManifestUrl
        PatchManifest    = $PatchManifest
        PatchError       = $PatchError
        PatchBaseUrl     = $FinalPatchBaseUrl
        DownloadUrl      = $DownloadUrl
    }
}

# ---------------------------------------------------------------------------
# Headless / Automation Mode (-NoGui)
# ---------------------------------------------------------------------------

if ($NoGui) {
    $Probes = Test-ServerPortsParallel -HostName $ServerHost -Ports @(7001, 7502, 7103) -TimeoutMs 1200
    $LoginOk = $Probes[7001]
    $AgentOk = $Probes[7502]
    $FieldOk = $Probes[7103]

    Write-Output "UEZEST Launcher v$LocalVer | Patch=$PatchVer Game=$GameVer | GraphicsRHI=$($Settings.GraphicsRHI) | Login=$LoginOk Agent=$AgentOk Field=$FieldOk | GameRoot=$ResolvedGameRoot | Exe=$ExePath"

    $ExitCode = 0
    if ($CheckOnly -or $ApplyPatch) {
        $Bundle = Resolve-ManifestBundle
        if ($Bundle.PatchError) {
            Write-Error "Failed to fetch patch manifest '$($Bundle.PatchManifestUrl)': $($Bundle.PatchError)"
            exit 1
        }
        $Delta = Invoke-PatchDeltaCheck `
            -RootDir $ResolvedGameRoot `
            -PatchManifest $Bundle.PatchManifest `
            -ResolvedPatchBaseUrl $Bundle.PatchBaseUrl `
            -LocalVer $LocalVer `
            -ReleaseManifest $Bundle.ReleaseManifest

        Write-Output ("PatchCheck: State={0} MissingCount={1} MismatchCount={2} PendingBytes={3} TotalFiles={4} BaseUrl={5}" -f `
            $Delta.State, $Delta.MissingCount, $Delta.MismatchCount, $Delta.PendingBytes, $Delta.TotalFiles, $Bundle.PatchBaseUrl)

        if ($CheckOnly) {
            if ($Delta.MismatchCount -gt 0) {
                $ExitCode = 2
            }
            exit $ExitCode
        }

        if ($ApplyPatch -and $Delta.DeltaItems.Count -gt 0) {
            Invoke-ApplyPatchDelta -DeltaResult $Delta -ProgressCallback {
                param($Idx, $Total, $RelPath, $FileDone, $FileTotal, $AllDone, $AllTotal)
                if ($FileDone -ge $FileTotal) {
                    Write-Output ("Patched [{0}/{1}] {2} ({3} bytes)" -f $Idx, $Total, $RelPath, $FileTotal)
                }
            }
            $PostDelta = Invoke-PatchDeltaCheck `
                -RootDir $ResolvedGameRoot `
                -PatchManifest $Bundle.PatchManifest `
                -ResolvedPatchBaseUrl $Bundle.PatchBaseUrl `
                -LocalVer $LocalVer `
                -ReleaseManifest $Bundle.ReleaseManifest
            Write-Output ("PatchVerify: State={0} MissingCount={1} MismatchCount={2} PendingBytes={3}" -f `
                $PostDelta.State, $PostDelta.MissingCount, $PostDelta.MismatchCount, $PostDelta.PendingBytes)
            if ($PostDelta.DeltaItems.Count -gt 0) {
                Write-Error "Post-patch verification still has pending delta items."
                exit 1
            }
        }
    }

    if (-not $CheckOnly) {
        if ($HasCliSettingsOverride -or $ApplyPatch -or $SkipLaunch -or (-not (Test-Path -LiteralPath $ResolvedConfigPath))) {
            Save-LauncherSettings -IniPath $ResolvedConfigPath -Settings $Settings
            Write-Output ("SettingsSaved: ConfigPath={0} GraphicsRHI={1} Resolution={2} WindowMode={3} QualityPreset={4} LightingMood={5} WeatherRain={6} CloudShadows={7} CharRimAndDof={8} CombatShake={9} UiTheme={10} MuteAudio={11}" -f `
                $ResolvedConfigPath, $Settings.GraphicsRHI, $Settings.Resolution, $Settings.WindowMode, $Settings.QualityPreset, $Settings.LightingMood, $Settings.WeatherRain, $Settings.CloudShadows, $Settings.CharRimAndDof, $Settings.CombatShake, $Settings.UiTheme, $Settings.MuteAudio)
        }

        if (-not $SkipLaunch) {
            if (-not $ExePath) {
                Write-Error "UEZEST-Win64-Shipping.exe not found under '$ResolvedGameRoot'"
                exit 1
            }
            $LaunchArgs = Build-GameLaunchArgs -Settings $Settings -Extra $ExtraArgs
            Write-Output ("Launching: {0} {1}" -f $ExePath, ($LaunchArgs -join " "))
            Start-Process -FilePath $ExePath -ArgumentList $LaunchArgs -WorkingDirectory (Split-Path -Parent $ExePath)
        }
    }

    exit $ExitCode
}

# ---------------------------------------------------------------------------
# GUI Mode (PowerShell 5.1 WinForms Dark Gold RAN Theme)
# ---------------------------------------------------------------------------

Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
[System.Windows.Forms.Application]::EnableVisualStyles()

$ColBgMain      = [System.Drawing.Color]::FromArgb(12, 16, 24)
$ColBgPanel     = [System.Drawing.Color]::FromArgb(18, 24, 36)
$ColBgConsole   = [System.Drawing.Color]::FromArgb(10, 14, 22)
$ColBorderGold  = [System.Drawing.Color]::FromArgb(72, 62, 42)
$ColGoldTitle   = [System.Drawing.Color]::FromArgb(255, 218, 112)
$ColGoldAccent  = [System.Drawing.Color]::FromArgb(214, 168, 56)
$ColTextMain    = [System.Drawing.Color]::FromArgb(232, 236, 244)
$ColTextSub     = [System.Drawing.Color]::FromArgb(168, 182, 204)
$ColOnline      = [System.Drawing.Color]::FromArgb(82, 214, 128)
$ColOffline     = [System.Drawing.Color]::FromArgb(224, 92, 92)
$ColBtnDark     = [System.Drawing.Color]::FromArgb(32, 42, 60)

function Add-GoldBorderPaint([System.Windows.Forms.Panel]$Panel, [System.Drawing.Color]$BorderColor) {
    $Panel.Tag = $BorderColor
    $Panel.Add_Paint({
        param($Sender, $E)
        $Pen = New-Object System.Drawing.Pen($Sender.Tag, 1)
        try {
            $Rect = New-Object System.Drawing.Rectangle(0, 0, ($Sender.Width - 1), ($Sender.Height - 1))
            $E.Graphics.DrawRectangle($Pen, $Rect)
        } finally {
            $Pen.Dispose()
        }
    })
}

$Form = New-Object System.Windows.Forms.Form
$Form.Text = "UEZEST - RAN Online UE 5.8.4 Launcher (v$LocalVer)"
$Form.Size = New-Object System.Drawing.Size(760, 700)
$Form.StartPosition = "CenterScreen"
$Form.FormBorderStyle = "FixedDialog"
$Form.MaximizeBox = $false
$Form.BackColor = $ColBgMain
$Form.ForeColor = $ColTextMain
$Form.Font = New-Object System.Drawing.Font("Segoe UI", 9.5)

# 1. Header & Server Telemetry Panel
$HeaderPanel = New-Object System.Windows.Forms.Panel
$HeaderPanel.Location = New-Object System.Drawing.Point(16, 14)
$HeaderPanel.Size = New-Object System.Drawing.Size(712, 92)
$HeaderPanel.BackColor = $ColBgPanel
Add-GoldBorderPaint $HeaderPanel $ColBorderGold
$Form.Controls.Add($HeaderPanel)

$LblTitle = New-Object System.Windows.Forms.Label
$LblTitle.Text = "UEZEST - RAN ONLINE UE5"
$LblTitle.Font = New-Object System.Drawing.Font("Segoe UI", 16, [System.Drawing.FontStyle]::Bold)
$LblTitle.ForeColor = $ColGoldTitle
$LblTitle.Location = New-Object System.Drawing.Point(16, 12)
$LblTitle.AutoSize = $true
$HeaderPanel.Controls.Add($LblTitle)

$LblVersion = New-Object System.Windows.Forms.Label
$LblVersion.Text = "UEZEST v$LocalVer  |  Patch $PatchVer / Game $GameVer  |  Win64 Shipping"
$LblVersion.Font = New-Object System.Drawing.Font("Segoe UI", 9.5, [System.Drawing.FontStyle]::Bold)
$LblVersion.ForeColor = $ColTextSub
$LblVersion.Location = New-Object System.Drawing.Point(18, 48)
$LblVersion.AutoSize = $false
$LblVersion.Size = New-Object System.Drawing.Size(348, 22)
$HeaderPanel.Controls.Add($LblVersion)

$LblLoginBadge = New-Object System.Windows.Forms.Label
$LblLoginBadge.Text = "Login :7001 ..."
$LblLoginBadge.Location = New-Object System.Drawing.Point(378, 16)
$LblLoginBadge.Size = New-Object System.Drawing.Size(140, 20)
$LblLoginBadge.Font = New-Object System.Drawing.Font("Consolas", 9, [System.Drawing.FontStyle]::Bold)
$HeaderPanel.Controls.Add($LblLoginBadge)

$LblAgentBadge = New-Object System.Windows.Forms.Label
$LblAgentBadge.Text = "Agent :7502 ..."
$LblAgentBadge.Location = New-Object System.Drawing.Point(378, 38)
$LblAgentBadge.Size = New-Object System.Drawing.Size(140, 20)
$LblAgentBadge.Font = New-Object System.Drawing.Font("Consolas", 9, [System.Drawing.FontStyle]::Bold)
$HeaderPanel.Controls.Add($LblAgentBadge)

$LblFieldBadge = New-Object System.Windows.Forms.Label
$LblFieldBadge.Text = "Field :7103 ..."
$LblFieldBadge.Location = New-Object System.Drawing.Point(378, 60)
$LblFieldBadge.Size = New-Object System.Drawing.Size(140, 20)
$LblFieldBadge.Font = New-Object System.Drawing.Font("Consolas", 9, [System.Drawing.FontStyle]::Bold)
$HeaderPanel.Controls.Add($LblFieldBadge)

$BtnRefresh = New-Object System.Windows.Forms.Button
$BtnRefresh.Text = "Refresh"
$BtnRefresh.Location = New-Object System.Drawing.Point(596, 26)
$BtnRefresh.Size = New-Object System.Drawing.Size(96, 38)
$BtnRefresh.BackColor = $ColBtnDark
$BtnRefresh.ForeColor = $ColGoldTitle
$BtnRefresh.FlatStyle = "Flat"
$BtnRefresh.FlatAppearance.BorderColor = $ColBorderGold
$HeaderPanel.Controls.Add($BtnRefresh)

# 2. News & Patch Notes Panel
$NewsPanel = New-Object System.Windows.Forms.Panel
$NewsPanel.Location = New-Object System.Drawing.Point(16, 118)
$NewsPanel.Size = New-Object System.Drawing.Size(712, 206)
$NewsPanel.BackColor = $ColBgPanel
Add-GoldBorderPaint $NewsPanel $ColBorderGold
$Form.Controls.Add($NewsPanel)

$LblNewsHeader = New-Object System.Windows.Forms.Label
$LblNewsHeader.Text = "NEWS & PATCH NOTES"
$LblNewsHeader.Font = New-Object System.Drawing.Font("Segoe UI", 9.5, [System.Drawing.FontStyle]::Bold)
$LblNewsHeader.ForeColor = $ColGoldAccent
$LblNewsHeader.Location = New-Object System.Drawing.Point(14, 10)
$LblNewsHeader.AutoSize = $true
$NewsPanel.Controls.Add($LblNewsHeader)

$TxtNews = New-Object System.Windows.Forms.TextBox
$TxtNews.Multiline = $true
$TxtNews.ReadOnly = $true
$TxtNews.ScrollBars = "Vertical"
$TxtNews.Location = New-Object System.Drawing.Point(14, 34)
$TxtNews.Size = New-Object System.Drawing.Size(684, 158)
$TxtNews.BackColor = $ColBgConsole
$TxtNews.ForeColor = $ColTextMain
$TxtNews.BorderStyle = "FixedSingle"
$TxtNews.Font = New-Object System.Drawing.Font("Consolas", 9.2)
$NewsPanel.Controls.Add($TxtNews)

# 3. Pre-Launch Display, Graphics & Audio Settings Panel
$SettingsPanel = New-Object System.Windows.Forms.Panel
$SettingsPanel.Location = New-Object System.Drawing.Point(16, 336)
$SettingsPanel.Size = New-Object System.Drawing.Size(712, 208)
$SettingsPanel.BackColor = $ColBgPanel
Add-GoldBorderPaint $SettingsPanel $ColBorderGold
$Form.Controls.Add($SettingsPanel)

$LblSettingsHeader = New-Object System.Windows.Forms.Label
$LblSettingsHeader.Text = "PRE-LAUNCH DISPLAY, STYLE #3 GRAPHICS & AUDIO SETTINGS"
$LblSettingsHeader.Font = New-Object System.Drawing.Font("Segoe UI", 9.5, [System.Drawing.FontStyle]::Bold)
$LblSettingsHeader.ForeColor = $ColGoldAccent
$LblSettingsHeader.Location = New-Object System.Drawing.Point(14, 10)
$LblSettingsHeader.AutoSize = $true
$SettingsPanel.Controls.Add($LblSettingsHeader)

$LblRes = New-Object System.Windows.Forms.Label
$LblRes.Text = "Resolution:"
$LblRes.ForeColor = $ColTextSub
$LblRes.Location = New-Object System.Drawing.Point(14, 38)
$LblRes.AutoSize = $true
$SettingsPanel.Controls.Add($LblRes)

$CmbRes = New-Object System.Windows.Forms.ComboBox
$CmbRes.DropDownStyle = "DropDownList"
$CmbRes.Location = New-Object System.Drawing.Point(94, 34)
$CmbRes.Size = New-Object System.Drawing.Size(124, 24)
$CmbRes.BackColor = $ColBgConsole
$CmbRes.ForeColor = $ColTextMain
[void]$CmbRes.Items.AddRange($ValidResolutions)
$CmbRes.SelectedItem = $Settings.Resolution
$SettingsPanel.Controls.Add($CmbRes)

$LblWinMode = New-Object System.Windows.Forms.Label
$LblWinMode.Text = "Display Mode:"
$LblWinMode.ForeColor = $ColTextSub
$LblWinMode.Location = New-Object System.Drawing.Point(234, 38)
$LblWinMode.AutoSize = $true
$SettingsPanel.Controls.Add($LblWinMode)

$CmbWinMode = New-Object System.Windows.Forms.ComboBox
$CmbWinMode.DropDownStyle = "DropDownList"
$CmbWinMode.Location = New-Object System.Drawing.Point(328, 34)
$CmbWinMode.Size = New-Object System.Drawing.Size(156, 24)
$CmbWinMode.BackColor = $ColBgConsole
$CmbWinMode.ForeColor = $ColTextMain
[void]$CmbWinMode.Items.AddRange(@("Windowed", "Borderless Windowed", "Fullscreen"))
$CmbWinMode.SelectedIndex = switch ($Settings.WindowMode) {
    "Borderless" { 1 }
    "Fullscreen" { 2 }
    default      { 0 }
}
$SettingsPanel.Controls.Add($CmbWinMode)

$LblQuality = New-Object System.Windows.Forms.Label
$LblQuality.Text = "Quality:"
$LblQuality.ForeColor = $ColTextSub
$LblQuality.Location = New-Object System.Drawing.Point(500, 38)
$LblQuality.AutoSize = $true
$SettingsPanel.Controls.Add($LblQuality)

$CmbQuality = New-Object System.Windows.Forms.ComboBox
$CmbQuality.DropDownStyle = "DropDownList"
$CmbQuality.Location = New-Object System.Drawing.Point(558, 34)
$CmbQuality.Size = New-Object System.Drawing.Size(136, 24)
$CmbQuality.BackColor = $ColBgConsole
$CmbQuality.ForeColor = $ColTextMain
[void]$CmbQuality.Items.AddRange(@("Low (0)", "Medium (1)", "High (2)", "Epic (3)"))
$CmbQuality.SelectedIndex = $Settings.QualityPreset
$SettingsPanel.Controls.Add($CmbQuality)

$LblMood = New-Object System.Windows.Forms.Label
$LblMood.Text = "Mood:"
$LblMood.ForeColor = $ColTextSub
$LblMood.Location = New-Object System.Drawing.Point(14, 72)
$LblMood.AutoSize = $true
$SettingsPanel.Controls.Add($LblMood)

$CmbMood = New-Object System.Windows.Forms.ComboBox
$CmbMood.DropDownStyle = "DropDownList"
$CmbMood.Location = New-Object System.Drawing.Point(94, 68)
$CmbMood.Size = New-Object System.Drawing.Size(124, 24)
$CmbMood.BackColor = $ColBgConsole
$CmbMood.ForeColor = $ColTextMain
[void]$CmbMood.Items.AddRange(@("Day (0)", "Golden Hour (1)", "Night (2)"))
$CmbMood.SelectedIndex = [Math]::Max(0, [Math]::Min(2, [int]$Settings.LightingMood))
$SettingsPanel.Controls.Add($CmbMood)

$LblUiTheme = New-Object System.Windows.Forms.Label
$LblUiTheme.Text = "UI Theme:"
$LblUiTheme.ForeColor = $ColTextSub
$LblUiTheme.Location = New-Object System.Drawing.Point(234, 72)
$LblUiTheme.AutoSize = $true
$SettingsPanel.Controls.Add($LblUiTheme)

$CmbUiTheme = New-Object System.Windows.Forms.ComboBox
$CmbUiTheme.DropDownStyle = "DropDownList"
$CmbUiTheme.Location = New-Object System.Drawing.Point(328, 68)
$CmbUiTheme.Size = New-Object System.Drawing.Size(156, 24)
$CmbUiTheme.BackColor = $ColBgConsole
$CmbUiTheme.ForeColor = $ColTextMain
[void]$CmbUiTheme.Items.AddRange(@("Classic RAN (0)", "Soft Translucent (1)"))
$CmbUiTheme.SelectedIndex = [Math]::Max(0, [Math]::Min(1, [int]$Settings.UiTheme))
$SettingsPanel.Controls.Add($CmbUiTheme)

$BtnSaveSettings = New-Object System.Windows.Forms.Button
$BtnSaveSettings.Text = "Save Settings"
$BtnSaveSettings.Location = New-Object System.Drawing.Point(558, 66)
$BtnSaveSettings.Size = New-Object System.Drawing.Size(136, 28)
$BtnSaveSettings.BackColor = $ColBtnDark
$BtnSaveSettings.ForeColor = $ColTextMain
$BtnSaveSettings.FlatStyle = "Flat"
$BtnSaveSettings.FlatAppearance.BorderColor = $ColBorderGold
$SettingsPanel.Controls.Add($BtnSaveSettings)

$ChkWeatherRain = New-Object System.Windows.Forms.CheckBox
$ChkWeatherRain.Text = "Weather Rain"
$ChkWeatherRain.Checked = [bool]$Settings.WeatherRain
$ChkWeatherRain.ForeColor = $ColTextMain
$ChkWeatherRain.Location = New-Object System.Drawing.Point(16, 108)
$ChkWeatherRain.AutoSize = $true
$SettingsPanel.Controls.Add($ChkWeatherRain)

$ChkCloudShadows = New-Object System.Windows.Forms.CheckBox
$ChkCloudShadows.Text = "Volumetric Clouds"
$ChkCloudShadows.Checked = [bool]$Settings.CloudShadows
$ChkCloudShadows.ForeColor = $ColTextMain
$ChkCloudShadows.Location = New-Object System.Drawing.Point(186, 108)
$ChkCloudShadows.AutoSize = $true
$SettingsPanel.Controls.Add($ChkCloudShadows)

$ChkCharRimAndDof = New-Object System.Windows.Forms.CheckBox
$ChkCharRimAndDof.Text = "Character Rim & DoF"
$ChkCharRimAndDof.Checked = [bool]$Settings.CharRimAndDof
$ChkCharRimAndDof.ForeColor = $ColTextMain
$ChkCharRimAndDof.Location = New-Object System.Drawing.Point(366, 108)
$ChkCharRimAndDof.AutoSize = $true
$SettingsPanel.Controls.Add($ChkCharRimAndDof)

$ChkCombatShake = New-Object System.Windows.Forms.CheckBox
$ChkCombatShake.Text = "Crit Camera Shake"
$ChkCombatShake.Checked = [bool]$Settings.CombatShake
$ChkCombatShake.ForeColor = $ColTextMain
$ChkCombatShake.Location = New-Object System.Drawing.Point(558, 108)
$ChkCombatShake.AutoSize = $true
$SettingsPanel.Controls.Add($ChkCombatShake)

$ChkGrassFoliage = New-Object System.Windows.Forms.CheckBox
$ChkGrassFoliage.Text = "3D Grass & Flowers"
$ChkGrassFoliage.Checked = [bool]$Settings.GrassFoliage
$ChkGrassFoliage.ForeColor = $ColTextMain
$ChkGrassFoliage.Location = New-Object System.Drawing.Point(16, 138)
$ChkGrassFoliage.AutoSize = $true
$SettingsPanel.Controls.Add($ChkGrassFoliage)

$ChkWetRoadPbr = New-Object System.Windows.Forms.CheckBox
$ChkWetRoadPbr.Text = "Wet Road PBR"
$ChkWetRoadPbr.Checked = [bool]$Settings.WetRoadPbr
$ChkWetRoadPbr.ForeColor = $ColTextMain
$ChkWetRoadPbr.Location = New-Object System.Drawing.Point(186, 138)
$ChkWetRoadPbr.AutoSize = $true
$SettingsPanel.Controls.Add($ChkWetRoadPbr)

$ChkMagicCircleVfx = New-Object System.Windows.Forms.CheckBox
$ChkMagicCircleVfx.Text = "Magic Circle & Sparks"
$ChkMagicCircleVfx.Checked = [bool]$Settings.MagicCircleVfx
$ChkMagicCircleVfx.ForeColor = $ColTextMain
$ChkMagicCircleVfx.Location = New-Object System.Drawing.Point(366, 138)
$ChkMagicCircleVfx.AutoSize = $true
$SettingsPanel.Controls.Add($ChkMagicCircleVfx)

$ChkVolumetricSun = New-Object System.Windows.Forms.CheckBox
$ChkVolumetricSun.Text = "Volumetric Sun"
$ChkVolumetricSun.Checked = [bool]$Settings.VolumetricSun
$ChkVolumetricSun.ForeColor = $ColTextMain
$ChkVolumetricSun.Location = New-Object System.Drawing.Point(558, 138)
$ChkVolumetricSun.AutoSize = $true
$SettingsPanel.Controls.Add($ChkVolumetricSun)

$ChkMute = New-Object System.Windows.Forms.CheckBox
$ChkMute.Text = "Mute Audio"
$ChkMute.Checked = [bool]$Settings.MuteAudio
$ChkMute.ForeColor = $ColTextMain
$ChkMute.Location = New-Object System.Drawing.Point(16, 168)
$ChkMute.AutoSize = $true
$SettingsPanel.Controls.Add($ChkMute)

$LblGraphicsRHI = New-Object System.Windows.Forms.Label
$LblGraphicsRHI.Text = "Graphics API:"
$LblGraphicsRHI.ForeColor = $ColTextSub
$LblGraphicsRHI.Location = New-Object System.Drawing.Point(186, 170)
$LblGraphicsRHI.AutoSize = $true
$SettingsPanel.Controls.Add($LblGraphicsRHI)

$CmbGraphicsRHI = New-Object System.Windows.Forms.ComboBox
$CmbGraphicsRHI.DropDownStyle = "DropDownList"
$CmbGraphicsRHI.Location = New-Object System.Drawing.Point(282, 166)
$CmbGraphicsRHI.Size = New-Object System.Drawing.Size(230, 24)
$CmbGraphicsRHI.BackColor = $ColBgConsole
$CmbGraphicsRHI.ForeColor = $ColTextMain
[void]$CmbGraphicsRHI.Items.AddRange(@("DirectX 11 (แนะนำ / เสถียร)", "DirectX 12 (Lumen Ultra)"))
$CmbGraphicsRHI.SelectedIndex = if ($Settings.GraphicsRHI -eq "DX12") { 1 } else { 0 }
$SettingsPanel.Controls.Add($CmbGraphicsRHI)

# 4. Patch Progress & Primary CTA Bar
$LblStatus = New-Object System.Windows.Forms.Label
$LblStatus.Text = "Ready."
$LblStatus.ForeColor = $ColTextSub
$LblStatus.Location = New-Object System.Drawing.Point(18, 556)
$LblStatus.Size = New-Object System.Drawing.Size(710, 20)
$Form.Controls.Add($LblStatus)

$ProgressBar = New-Object System.Windows.Forms.ProgressBar
$ProgressBar.Location = New-Object System.Drawing.Point(16, 578)
$ProgressBar.Size = New-Object System.Drawing.Size(712, 18)
$ProgressBar.Minimum = 0
$ProgressBar.Maximum = 100
$ProgressBar.Value = 100
$Form.Controls.Add($ProgressBar)

$BtnPatch = New-Object System.Windows.Forms.Button
$BtnPatch.Text = "Check & Patch"
$BtnPatch.Font = New-Object System.Drawing.Font("Segoe UI", 9.5, [System.Drawing.FontStyle]::Bold)
$BtnPatch.BackColor = $ColBtnDark
$BtnPatch.ForeColor = $ColGoldTitle
$BtnPatch.FlatStyle = "Flat"
$BtnPatch.FlatAppearance.BorderColor = $ColBorderGold
$BtnPatch.Location = New-Object System.Drawing.Point(16, 606)
$BtnPatch.Size = New-Object System.Drawing.Size(164, 44)
$Form.Controls.Add($BtnPatch)

$BtnDownloadFallback = New-Object System.Windows.Forms.Button
$BtnDownloadFallback.Text = "Open Download / Release"
$BtnDownloadFallback.Font = New-Object System.Drawing.Font("Segoe UI", 9, [System.Drawing.FontStyle]::Bold)
$BtnDownloadFallback.BackColor = $ColBtnDark
$BtnDownloadFallback.ForeColor = $ColTextMain
$BtnDownloadFallback.FlatStyle = "Flat"
$BtnDownloadFallback.FlatAppearance.BorderColor = $ColBorderGold
$BtnDownloadFallback.Location = New-Object System.Drawing.Point(190, 606)
$BtnDownloadFallback.Size = New-Object System.Drawing.Size(196, 44)
$Form.Controls.Add($BtnDownloadFallback)

$BtnPlay = New-Object System.Windows.Forms.Button
$BtnPlay.Text = "PLAY UEZEST"
$BtnPlay.Font = New-Object System.Drawing.Font("Segoe UI", 12, [System.Drawing.FontStyle]::Bold)
$BtnPlay.BackColor = $ColGoldAccent
$BtnPlay.ForeColor = [System.Drawing.Color]::FromArgb(14, 18, 26)
$BtnPlay.FlatStyle = "Flat"
$BtnPlay.FlatAppearance.BorderColor = $ColGoldTitle
$BtnPlay.Location = New-Object System.Drawing.Point(398, 606)
$BtnPlay.Size = New-Object System.Drawing.Size(330, 44)
$Form.Controls.Add($BtnPlay)

# GUI State & Helpers
$Script:ActiveDownloadUrl = $DefaultReleasesPageUrl
$Script:IsBusy = $false

function Get-GuiSettingsHashtable {
    $WinStr = switch ($CmbWinMode.SelectedIndex) {
        1 { "Borderless" }
        2 { "Fullscreen" }
        default { "Windowed" }
    }
    $MoodIdx = [Math]::Max(0, [Math]::Min(2, [int]$CmbMood.SelectedIndex))
    $RhiToken = if ($CmbGraphicsRHI.SelectedIndex -eq 1) { "DX12" } else { "DX11" }
    return [ordered]@{
        GraphicsRHI    = $RhiToken
        Resolution     = [string]$CmbRes.SelectedItem
        WindowMode     = $WinStr
        QualityPreset  = [int]$CmbQuality.SelectedIndex
        LightingMood   = $MoodIdx
        NightMode      = ($MoodIdx -eq 2)
        MuteAudio      = [bool]$ChkMute.Checked
        WeatherRain    = [bool]$ChkWeatherRain.Checked
        CloudShadows   = [bool]$ChkCloudShadows.Checked
        CharRimAndDof  = [bool]$ChkCharRimAndDof.Checked
        CombatShake    = [bool]$ChkCombatShake.Checked
        UiTheme        = [Math]::Max(0, [Math]::Min(1, [int]$CmbUiTheme.SelectedIndex))
        GrassFoliage   = [bool]$ChkGrassFoliage.Checked
        WetRoadPbr     = [bool]$ChkWetRoadPbr.Checked
        MagicCircleVfx = [bool]$ChkMagicCircleVfx.Checked
        VolumetricSun  = [bool]$ChkVolumetricSun.Checked
    }
}

function Refresh-TelemetryAndNews {
    $LblStatus.Text = "Probing game servers ($ServerHost)..."
    [System.Windows.Forms.Application]::DoEvents()

    $Probes = Test-ServerPortsParallel -HostName $ServerHost -Ports @(7001, 7502, 7103) -TimeoutMs 1200
    $LblLoginBadge.Text = "Login :7001  " + $(if ($Probes[7001]) { "ONLINE" } else { "OFFLINE" })
    $LblLoginBadge.ForeColor = $(if ($Probes[7001]) { $ColOnline } else { $ColOffline })

    $LblAgentBadge.Text = "Agent :7502  " + $(if ($Probes[7502]) { "ONLINE" } else { "OFFLINE" })
    $LblAgentBadge.ForeColor = $(if ($Probes[7502]) { $ColOnline } else { $ColOffline })

    $LblFieldBadge.Text = "Field :7103  " + $(if ($Probes[7103]) { "ONLINE" } else { "OFFLINE" })
    $LblFieldBadge.ForeColor = $(if ($Probes[7103]) { $ColOnline } else { $ColOffline })

    $Rel = $null
    $RelErr = $null
    try {
        $Rel = Fetch-JsonResource -UriOrPath $ResolvedReleaseManifestUrl -TimeoutMs 5000
        if ($Rel -and $Rel.downloadUrl) {
            $Script:ActiveDownloadUrl = [string]$Rel.downloadUrl
        }
    } catch {
        $RelErr = $_.Exception.Message
    }

    $Lines = New-Object System.Collections.Generic.List[string]
    $Lines.Add("=== Live Server Telemetry ($ServerHost) ===")
    $Lines.Add(("  LoginServer :7001 -> {0}  |  AgentServer :7502 -> {1}  |  FieldServer :7103 -> {2}" -f `
        $(if ($Probes[7001]) { "ONLINE" } else { "OFFLINE" }),
        $(if ($Probes[7502]) { "ONLINE" } else { "OFFLINE" }),
        $(if ($Probes[7103]) { "ONLINE" } else { "OFFLINE" })))
    $Lines.Add("")
    $Lines.Add("=== Release & Patch Notes ===")
    if ($Rel) {
        $RVer = if ($Rel.version) { [string]$Rel.version } else { "?" }
        $RDate = if ($Rel.releaseDate) { [string]$Rel.releaseDate } else { "" }
        $Lines.Add("  Latest Remote Release : v$RVer ($RDate)")
        if ($Rel.changelog) {
            $Lines.Add("  Remote Changelog      : $($Rel.changelog)")
        }
    } else {
        $Lines.Add("  Remote Manifest       : Unreachable (offline play still available)")
    }
    if ($LocalNotes) {
        $Lines.Add("  Local Client Notes    : $LocalNotes")
    }
    $Lines.Add("")
    $Lines.Add("  GameRoot : $ResolvedGameRoot")
    $Lines.Add("  Config   : $ResolvedConfigPath")

    $TxtNews.Text = ($Lines -join "`r`n")
    $LblStatus.Text = "Ready (v$LocalVer | Patch $PatchVer / Game $GameVer)."
}

$BtnRefresh.Add_Click({
    if ($Script:IsBusy) { return }
    Refresh-TelemetryAndNews
})

$BtnSaveSettings.Add_Click({
    try {
        $Cur = Get-GuiSettingsHashtable
        Save-LauncherSettings -IniPath $ResolvedConfigPath -Settings $Cur
        $LblStatus.Text = "Saved settings to $ResolvedConfigPath"
    } catch {
        [System.Windows.Forms.MessageBox]::Show("Failed to save settings: $($_.Exception.Message)", "UEZEST Settings")
    }
})

$BtnDownloadFallback.Add_Click({
    try {
        Start-Process $Script:ActiveDownloadUrl
    } catch {
        [System.Windows.Forms.MessageBox]::Show("Could not open URL: $($Script:ActiveDownloadUrl)", "UEZEST")
    }
})

$BtnPatch.Add_Click({
    if ($Script:IsBusy) { return }
    $Script:IsBusy = $true
    $BtnPatch.Enabled = $false
    $BtnPlay.Enabled = $false
    try {
        $ProgressBar.Value = 0
        $LblStatus.Text = "Fetching patch manifest..."
        [System.Windows.Forms.Application]::DoEvents()

        $Bundle = Resolve-ManifestBundle
        if ($Bundle.PatchError) {
            $ProgressBar.Value = 100
            $LblStatus.Text = "Patch manifest unreachable. Use 'Open Download / Release' or play offline."
            [System.Windows.Forms.MessageBox]::Show(
                "Unable to reach patch manifest:`n$($Bundle.PatchManifestUrl)`n`nError: $($Bundle.PatchError)`n`nYou can use 'Open Download / Release' for full archive downloads.",
                "UEZEST Auto-Patcher")
            return
        }

        $LblStatus.Text = "Checking local file hashes ($($Bundle.PatchManifest.totalFiles) files)..."
        [System.Windows.Forms.Application]::DoEvents()

        $Delta = Invoke-PatchDeltaCheck `
            -RootDir $ResolvedGameRoot `
            -PatchManifest $Bundle.PatchManifest `
            -ResolvedPatchBaseUrl $Bundle.PatchBaseUrl `
            -LocalVer $LocalVer `
            -ReleaseManifest $Bundle.ReleaseManifest

        if ($Delta.DeltaItems.Count -eq 0) {
            $ProgressBar.Value = 100
            $LblStatus.Text = "Client is up to date ($($Delta.TotalFiles) files verified)."
            [System.Windows.Forms.MessageBox]::Show("All $($Delta.TotalFiles) client files verified up to date (v$LocalVer).", "UEZEST Auto-Patcher")
            return
        }

        $TotalMB = [Math]::Round($Delta.PendingBytes / 1048576.0, 2)
        $LblStatus.Text = "Downloading $($Delta.DeltaItems.Count) files ($TotalMB MB)..."
        [System.Windows.Forms.Application]::DoEvents()

        Invoke-ApplyPatchDelta -DeltaResult $Delta -ProgressCallback {
            param($Idx, $Total, $RelPath, $FileDone, $FileTotal, $AllDone, $AllTotal)
            $Pct = if ($AllTotal -gt 0) {
                [int][Math]::Min(100, [Math]::Max(0, [Math]::Floor(($AllDone * 100.0) / $AllTotal)))
            } else { 100 }
            $ProgressBar.Value = $Pct
            $DoneMB = [Math]::Round($AllDone / 1048576.0, 2)
            $TotMB = [Math]::Round($AllTotal / 1048576.0, 2)
            $LblStatus.Text = ("[{0}/{1}] {2} ({3:N2}/{4:N2} MB)" -f $Idx, $Total, $RelPath, $DoneMB, $TotMB)
            [System.Windows.Forms.Application]::DoEvents()
        }

        $ProgressBar.Value = 100
        $LblStatus.Text = "Patch complete! Verified $($Delta.DeltaItems.Count) updated files."
        [System.Windows.Forms.MessageBox]::Show("Patch applied and SHA-256 verified ($($Delta.DeltaItems.Count) files updated).", "UEZEST Auto-Patcher")
    } catch {
        $ProgressBar.Value = 0
        $LblStatus.Text = "Patch failed: $($_.Exception.Message)"
        [System.Windows.Forms.MessageBox]::Show(
            "Patch failed: $($_.Exception.Message)`n`nYou can retry or click 'Open Download / Release'.",
            "UEZEST Auto-Patcher")
    } finally {
        $Script:IsBusy = $false
        $BtnPatch.Enabled = $true
        $BtnPlay.Enabled = $true
    }
})

$BtnPlay.Add_Click({
    if ($Script:IsBusy) { return }
    $LaunchExe = Find-GameExecutable -RootDir $ResolvedGameRoot
    if (-not $LaunchExe) {
        [System.Windows.Forms.MessageBox]::Show("Game executable not found under:`n$ResolvedGameRoot", "UEZEST Error")
        return
    }
    try {
        $Cur = Get-GuiSettingsHashtable
        Save-LauncherSettings -IniPath $ResolvedConfigPath -Settings $Cur
        $LaunchArgs = Build-GameLaunchArgs -Settings $Cur -Extra $ExtraArgs
        if (-not $SkipLaunch) {
            Start-Process -FilePath $LaunchExe -ArgumentList $LaunchArgs -WorkingDirectory (Split-Path -Parent $LaunchExe)
        }
        $Form.Close()
    } catch {
        [System.Windows.Forms.MessageBox]::Show("Failed to launch game: $($_.Exception.Message)", "UEZEST Error")
    }
})

$Form.Add_Shown({
    Refresh-TelemetryAndNews
})

[void]$Form.ShowDialog()
