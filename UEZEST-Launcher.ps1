# UEZEST - RAN Online UE5.8.4 GUI Launcher & GitHub Auto-Patcher (v2.5.0)
param(
    [switch]$NoGui,
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$ExtraArgs
)

$ErrorActionPreference = "SilentlyContinue"
$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$LocalVersionFile = Join-Path $ScriptDir "version.json"
$ServerHost = "140.99.98.179"
$DefaultVersion = "2.5.0"
$DefaultManifestUrl = "https://raw.githubusercontent.com/korawit2020g-lgtm/UE5/main/Release/release_manifest.json"
$ReleasesPageUrl = "https://github.com/korawit2020g-lgtm/UE5/releases"

$ExePath = @(
    (Join-Path $ScriptDir "Windows\UEZEST\Binaries\Win64\UEZEST-Win64-Shipping.exe"),
    (Join-Path $ScriptDir "Packaged_Shipping\Windows\UEZEST\Binaries\Win64\UEZEST-Win64-Shipping.exe"),
    (Join-Path $ScriptDir "Windows\UEZEST.exe")
) | Where-Object { Test-Path $_ } | Select-Object -First 1

$LocalVer = $DefaultVersion
$RemoteVerUrl = $DefaultManifestUrl
if (Test-Path $LocalVersionFile) {
    try {
        $VerObj = Get-Content $LocalVersionFile -Raw | ConvertFrom-Json
        if ($VerObj.version) { $LocalVer = $VerObj.version }
        if ($VerObj.remoteVersionUrl) { $RemoteVerUrl = $VerObj.remoteVersionUrl }
    } catch {}
}

function Test-ServerPort([string]$HostName, [int]$Port) {
    try {
        $Tcp = New-Object System.Net.Sockets.TcpClient
        $Async = $Tcp.BeginConnect($HostName, $Port, $null, $null)
        $Ok = ($Async.AsyncWaitHandle.WaitOne(1200, $false) -and $Tcp.Connected)
        $Tcp.Close()
        return $Ok
    } catch { return $false }
}

$LoginOk = Test-ServerPort $ServerHost 7001
$AgentOk = Test-ServerPort $ServerHost 7502
$FieldOk = Test-ServerPort $ServerHost 7103

if ($NoGui) {
    Write-Output "UEZEST Launcher v$LocalVer | Login=$LoginOk Agent=$AgentOk Field=$FieldOk | Exe=$ExePath"
    exit 0
}

Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing

$Form = New-Object System.Windows.Forms.Form
$Form.Text = "UEZEST — RAN Online UE 5.8.4 Launcher (v$LocalVer)"
$Form.Size = New-Object System.Drawing.Size(620, 440)
$Form.StartPosition = "CenterScreen"
$Form.FormBorderStyle = "FixedDialog"
$Form.MaximizeBox = $false
$Form.BackColor = [System.Drawing.Color]::FromArgb(16, 22, 34)
$Form.ForeColor = [System.Drawing.Color]::White

$Title = New-Object System.Windows.Forms.Label
$Title.Text = "UEZEST — RAN ONLINE UNREAL ENGINE 5"
$Title.Font = New-Object System.Drawing.Font("Segoe UI", 16, [System.Drawing.FontStyle]::Bold)
$Title.ForeColor = [System.Drawing.Color]::FromArgb(255, 214, 102)
$Title.Location = New-Object System.Drawing.Point(24, 16)
$Title.AutoSize = $true
$Form.Controls.Add($Title)

$Sub = New-Object System.Windows.Forms.Label
$Sub.Text = "Version: $LocalVer  |  Patch 83 / Game 1051  |  47 Maps  |  Win64 Shipping"
$Sub.Font = New-Object System.Drawing.Font("Segoe UI", 9)
$Sub.ForeColor = [System.Drawing.Color]::FromArgb(170, 190, 215)
$Sub.Location = New-Object System.Drawing.Point(26, 48)
$Sub.AutoSize = $true
$Form.Controls.Add($Sub)

$StatusBox = New-Object System.Windows.Forms.TextBox
$StatusBox.Multiline = $true
$StatusBox.ReadOnly = $true
$StatusBox.ScrollBars = "Vertical"
$StatusBox.Location = New-Object System.Drawing.Point(24, 78)
$StatusBox.Size = New-Object System.Drawing.Size(556, 165)
$StatusBox.BackColor = [System.Drawing.Color]::FromArgb(10, 14, 22)
$StatusBox.ForeColor = [System.Drawing.Color]::FromArgb(210, 232, 255)
$StatusBox.Font = New-Object System.Drawing.Font("Consolas", 9.5)
$StatusBox.Text = @(
    "=== Server Status ($ServerHost) ===",
    ("  [LoginServer :7001]  " + $(if ($LoginOk) { "ONLINE" } else { "OFFLINE" })),
    ("  [AgentServer :7502]  " + $(if ($AgentOk) { "ONLINE" } else { "OFFLINE" })),
    ("  [FieldServer :7103]  " + $(if ($FieldOk) { "ONLINE" } else { "OFFLINE" })),
    "",
    "=== UEZEST v$LocalVer Highlights ===",
    "  * 347 Real .chf 3D Crow/NPC/Boss Models + 48 Modular .cps Weapons/Gear",
    "  * Authentic RAN PC Client Hotkeys (NSRProfile.cpp: QWEASD, 1-9, F1-F4, Space)",
    "  * Clean Screen-Space Thai Nameplates + 3D +7/+9/+11 Upgrade Aura Shells",
    "  * Hotkeys: [I] Inven | [C] Char | [K] Skill | [T] Quest | [N] Bike | [H] Bot"
) -join "`r`n"
$Form.Controls.Add($StatusBox)

$Prog = New-Object System.Windows.Forms.ProgressBar
$Prog.Location = New-Object System.Drawing.Point(24, 254)
$Prog.Size = New-Object System.Drawing.Size(556, 16)
$Prog.Value = 100
$Form.Controls.Add($Prog)

$ChkWindowed = New-Object System.Windows.Forms.CheckBox
$ChkWindowed.Text = "Windowed 1280x720"
$ChkWindowed.Checked = $true
$ChkWindowed.Location = New-Object System.Drawing.Point(24, 282)
$ChkWindowed.AutoSize = $true
$Form.Controls.Add($ChkWindowed)

$ChkNight = New-Object System.Windows.Forms.CheckBox
$ChkNight.Text = "Start in Moonlit Night Mode"
$ChkNight.Checked = $false
$ChkNight.Location = New-Object System.Drawing.Point(185, 282)
$ChkNight.AutoSize = $true
$Form.Controls.Add($ChkNight)

$BtnUpdate = New-Object System.Windows.Forms.Button
$BtnUpdate.Text = "เช็คอัปเดต (GitHub)"
$BtnUpdate.Font = New-Object System.Drawing.Font("Segoe UI", 9.5, [System.Drawing.FontStyle]::Bold)
$BtnUpdate.BackColor = [System.Drawing.Color]::FromArgb(42, 54, 78)
$BtnUpdate.ForeColor = [System.Drawing.Color]::White
$BtnUpdate.FlatStyle = "Flat"
$BtnUpdate.Location = New-Object System.Drawing.Point(24, 322)
$BtnUpdate.Size = New-Object System.Drawing.Size(170, 48)
$BtnUpdate.Add_Click({
    $Prog.Value = 40
    try {
        [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
        $Remote = Invoke-RestMethod -Uri $RemoteVerUrl -TimeoutSec 6
        $Prog.Value = 100
        if ($Remote.version -and $Remote.version -ne $LocalVer) {
            $Res = [System.Windows.Forms.MessageBox]::Show("พบเวอร์ชันใหม่ v$($Remote.version) (ปัจจุบัน v$LocalVer)`nต้องการเปิดหน้า GitHub Releases เพื่อดาวน์โหลดหรือไม่?", "UEZEST Updater", [System.Windows.Forms.MessageBoxButtons]::YesNo)
            if ($Res -eq [System.Windows.Forms.DialogResult]::Yes) { Start-Process $ReleasesPageUrl }
        } else {
            [System.Windows.Forms.MessageBox]::Show("ตัวเกมเป็นเวอร์ชันล่าสุดแล้ว (v$LocalVer)", "UEZEST Updater")
        }
    } catch {
        $Prog.Value = 100
        [System.Windows.Forms.MessageBox]::Show("ไม่สามารถเชื่อมต่อ GitHub Manifest (หากรีโปเป็น Private ให้ดาวน์โหลดจากหน้า GitHub Releases โดยตรง)", "UEZEST Updater")
    }
})
$Form.Controls.Add($BtnUpdate)

$BtnPlay = New-Object System.Windows.Forms.Button
$BtnPlay.Text = "PLAY UEZEST (เข้าสู่เกม)"
$BtnPlay.Font = New-Object System.Drawing.Font("Segoe UI", 12, [System.Drawing.FontStyle]::Bold)
$BtnPlay.BackColor = [System.Drawing.Color]::FromArgb(214, 162, 42)
$BtnPlay.ForeColor = [System.Drawing.Color]::FromArgb(16, 20, 28)
$BtnPlay.FlatStyle = "Flat"
$BtnPlay.Location = New-Object System.Drawing.Point(206, 322)
$BtnPlay.Size = New-Object System.Drawing.Size(374, 48)
$BtnPlay.Add_Click({
    if (-not $ExePath) {
        [System.Windows.Forms.MessageBox]::Show("UEZEST-Win64-Shipping.exe not found!", "UEZEST Error")
        return
    }
    $LaunchArgs = @()
    if ($ChkWindowed.Checked) { $LaunchArgs += "-windowed"; $LaunchArgs += "-ResX=1280"; $LaunchArgs += "-ResY=720" }
    if ($ChkNight.Checked) { $LaunchArgs += "-RanNight" }
    if ($ExtraArgs) { $LaunchArgs += $ExtraArgs }
    if ($LaunchArgs.Count -gt 0) {
        Start-Process -FilePath $ExePath -ArgumentList ($LaunchArgs -join " ") -WorkingDirectory (Split-Path -Parent $ExePath)
    } else {
        Start-Process -FilePath $ExePath -WorkingDirectory (Split-Path -Parent $ExePath)
    }
    $Form.Close()
})
$Form.Controls.Add($BtnPlay)

[void]$Form.ShowDialog()
