param(
    [switch]$NoPause
)

$ErrorActionPreference = 'Stop'

try {
    $RootDir = Split-Path -Parent $MyInvocation.MyCommand.Path
    Set-Location $RootDir

    $ExePath = Join-Path $RootDir 'VN_LunarCalendar.exe'
    $ReleaseDir = Join-Path $RootDir 'release'
    $SetupScript = Join-Path $RootDir 'installer\setup.iss'
    $HashFile = Join-Path $ReleaseDir 'SHA256SUMS.txt'

    Write-Host "============================================================" -ForegroundColor Cyan
    Write-Host "  VN Lunar Calendar - Release Pipeline" -ForegroundColor Cyan
    Write-Host "============================================================" -ForegroundColor Cyan

    # Buoc 1: Chay toan bo Unit Test MVC
    Write-Host "`n[1/5] Dang chay Unit Test (build.bat test)..." -ForegroundColor Yellow
    & cmd /c "call build.bat test || exit 1"
    if ($LASTEXITCODE -ne 0) {
        throw "Unit Test that bai (ExitCode=$LASTEXITCODE). Da dung phat hanh."
    }

    # Buoc 2: Build VN_LunarCalendar.exe va tu dong lay FileVersion
    Write-Host "`n[2/5] Dang build VN_LunarCalendar.exe (build.bat)..." -ForegroundColor Yellow
    & cmd /c "call build.bat || exit 1"
    if ($LASTEXITCODE -ne 0) {
        throw "Build VN_LunarCalendar.exe that bai (ExitCode=$LASTEXITCODE)."
    }
    if (-not (Test-Path $ExePath)) {
        throw "Khong tim thay $ExePath sau khi build."
    }

    $Version = (Get-Item $ExePath).VersionInfo.FileVersion
    if ($Version) { $Version = $Version.Trim() }
    if ([string]::IsNullOrWhiteSpace($Version)) {
        $Version = '1.0.0.0'
    }
    $PortableZip = Join-Path $ReleaseDir ("VN_LunarCalendar_Portable_v{0}.zip" -f $Version)
    Write-Host "  -> Xac nhan FileVersion = $Version" -ForegroundColor Green

    # Buoc 3: Don thu muc release\ va dong goi ban Portable ZIP
    Write-Host "`n[3/5] Dang dong goi ban Portable ZIP..." -ForegroundColor Yellow
    if (Test-Path $ReleaseDir) {
        Remove-Item -Path $ReleaseDir -Recurse -Force
    }
    New-Item -ItemType Directory -Path $ReleaseDir | Out-Null

    $PortableFiles = @(
        $ExePath,
        (Join-Path $RootDir 'README.txt')
    )
    $ChangelogPath = Join-Path $RootDir 'CHANGELOG.md'
    if (Test-Path $ChangelogPath) {
        $PortableFiles += $ChangelogPath
    }
    foreach ($f in $PortableFiles) {
        if (-not (Test-Path $f)) {
            throw "Thieu file can dong goi: $f"
        }
    }
    Compress-Archive -Path $PortableFiles -DestinationPath $PortableZip -CompressionLevel Optimal -Force
    Write-Host "  -> Da tao: $PortableZip" -ForegroundColor Green

    # Buoc 4: Tim ISCC.exe (Inno Setup 7 & 6) va bien dich qua %TEMP%
    Write-Host "`n[4/5] Dang tim Inno Setup Compiler (ISCC.exe)..." -ForegroundColor Yellow
    $IsccPath = $null
    $CmdIscc = Get-Command 'ISCC.exe' -ErrorAction SilentlyContinue
    if ($CmdIscc) {
        $IsccPath = $CmdIscc.Source
    }

    if (-not $IsccPath) {
        $RegKeys = @(
            'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\Inno Setup 7_is1',
            'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\Inno Setup 7_is1',
            'HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\Inno Setup 7_is1',
            'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\Inno Setup 6_is1',
            'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\Inno Setup 6_is1',
            'HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\Inno Setup 6_is1'
        )
        foreach ($rk in $RegKeys) {
            if (Test-Path $rk) {
                $loc = (Get-ItemProperty $rk -ErrorAction SilentlyContinue).InstallLocation
                if ($loc) {
                    $exeCandidate = Join-Path $loc 'ISCC.exe'
                    if (Test-Path $exeCandidate) {
                        $IsccPath = $exeCandidate
                        break
                    }
                }
            }
        }
    }

    if (-not $IsccPath) {
        $Candidates = @(
            (Join-Path $env:LOCALAPPDATA 'Programs\Inno Setup 7\ISCC.exe'),
            'C:\Program Files\Inno Setup 7\ISCC.exe',
            'C:\Program Files (x86)\Inno Setup 7\ISCC.exe',
            (Join-Path $env:LOCALAPPDATA 'Programs\Inno Setup 6\ISCC.exe'),
            'C:\Program Files (x86)\Inno Setup 6\ISCC.exe',
            'C:\Program Files\Inno Setup 6\ISCC.exe'
        )
        foreach ($c in $Candidates) {
            if (Test-Path $c) {
                $IsccPath = $c
                break
            }
        }
    }

    if (-not $IsccPath) {
        throw "Khong tim thay ISCC.exe cua Inno Setup 7 hoac 6."
    }
    if (-not (Test-Path $SetupScript)) {
        throw "Khong tim thay kich ban cai dat: $SetupScript"
    }

    Write-Host "  -> Tim thay ISCC: $IsccPath" -ForegroundColor Green
    $TempOut = Join-Path $env:TEMP ("VNLunarSetup_" + [Guid]::NewGuid().ToString("N"))
    New-Item -ItemType Directory -Path $TempOut | Out-Null
    try {
        & $IsccPath "/O$TempOut" $SetupScript
        if ($LASTEXITCODE -ne 0) {
            throw "Bien dich installer\setup.iss that bai (ExitCode=$LASTEXITCODE)."
        }
        Start-Sleep -Milliseconds 1000
        $BuiltSetups = Get-ChildItem -Path $TempOut -Filter '*.exe' -File
        if (-not $BuiltSetups) {
            throw "Khong tim thay file cai dat .exe sau khi bien dich setup.iss."
        }
        $BuiltSetups | Move-Item -Destination $ReleaseDir -Force
        Write-Host "  -> Da tao file cai dat trong: $ReleaseDir" -ForegroundColor Green
    }
    finally {
        Remove-Item -Path $TempOut -Recurse -Force -ErrorAction SilentlyContinue
    }

    # Buoc 5: Sinh file SHA256SUMS.txt cho tat ca goi phat hanh (.exe, .zip) trong release\
    Write-Host "`n[5/5] Dang tinh ma bam SHA-256 (SHA256SUMS.txt)..." -ForegroundColor Yellow
    $Artifacts = Get-ChildItem -Path $ReleaseDir -File | Where-Object { $_.Extension -in @('.exe', '.zip') } | Sort-Object Name
    $HashLines = New-Object System.Collections.Generic.List[string]
    $SummaryRows = @()

    foreach ($art in $Artifacts) {
        $sha = (Get-FileHash -Path $art.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
        $HashLines.Add("$sha  $($art.Name)")
        $SummaryRows += [PSCustomObject]@{
            File   = $art.Name
            Bytes  = $art.Length
            KB     = [Math]::Round($art.Length / 1024.0, 2)
            SHA256 = $sha
        }
    }
    [System.IO.File]::WriteAllLines($HashFile, $HashLines, [System.Text.UTF8Encoding]::new($false))

    Write-Host "`n============================================================" -ForegroundColor Cyan
    Write-Host "  PHAT HANH THANH CONG - TONG KET GOI TRONG release\" -ForegroundColor Green
    Write-Host "============================================================" -ForegroundColor Cyan
    $ExeSize = (Get-Item $ExePath).Length
    Write-Host ("  VN_LunarCalendar.exe : {0:N0} bytes ({1:N2} KB)" -f $ExeSize, ($ExeSize / 1024.0))
    $SummaryRows | Format-Table -AutoSize
    Write-Host "  File checksum: $HashFile"
}
catch {
    Write-Host "`n[LOI PHAT HANH] $($_.Exception.Message)" -ForegroundColor Red
}
finally {
    if (-not $NoPause) {
        Write-Host ""
        Read-Host "Nhan Enter de dong cua so..."
    }
}