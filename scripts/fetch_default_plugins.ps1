$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Parent $PSScriptRoot
$bundledDir = Join-Path $repoRoot "plugins\bundled"
$tempDir = Join-Path $env:TEMP ("angeldaw_plugin_fetch_" + [Guid]::NewGuid().ToString("N"))

New-Item -ItemType Directory -Force -Path $bundledDir | Out-Null
New-Item -ItemType Directory -Force -Path $tempDir | Out-Null

$headers = @{ "User-Agent" = "AngelDawPluginFetcher" }

function Download-File($url, $destPath) {
    Write-Host "Downloading $url -> $destPath"
    Invoke-WebRequest -Uri $url -OutFile $destPath -Headers $headers -UseBasicParsing
}

function Copy-Vst3FromTree($searchRoot, $destDir) {
    $vst3Items = Get-ChildItem -Path $searchRoot -Recurse -Filter "*.vst3" -ErrorAction SilentlyContinue |
        Where-Object {
            # Avoid nested .vst3 binaries inside another .vst3 bundle directory
            $_.FullName -notmatch '\.vst3[\\/]'
        }
    if (-not $vst3Items -or $vst3Items.Count -eq 0) {
        throw "No .vst3 found under $searchRoot"
    }
    foreach ($item in $vst3Items) {
        $target = Join-Path $destDir $item.Name
        if (Test-Path $target) {
            Remove-Item -Recurse -Force $target
        }
        Copy-Item -Recurse -Force $item.FullName $target
        Write-Host "  Bundled: $($item.Name)"
    }
}

$plugins = @(
    @{
        Name = "Just a Sample"
        Type = "zip"
        Url  = "https://github.com/BOBONA/Just-a-Sample/releases/download/v1.3-latest/JAS.Windows.VST3.v1.3.3.zip"
        License = "MIT (https://github.com/BOBONA/Just-a-Sample)"
    },
    @{
        Name = "ZL Equalizer 2"
        Type = "msi"
        Url  = "https://github.com/ZL-Audio/ZLEqualizer/releases/download/1.4.2/ZL.Equalizer.2-1.4.2-Windows-x86-64.msi"
        License = "AGPL-3.0 (https://github.com/ZL-Audio/ZLEqualizer)"
    },
    @{
        Name = "ZL Compressor"
        Type = "msi"
        Url  = "https://github.com/ZL-Audio/ZLCompressor/releases/download/0.6.1/ZL.Compressor-0.6.1-Windows-x86-64.msi"
        License = "AGPL-3.0 (https://github.com/ZL-Audio/ZLCompressor)"
    },
    @{
        Name = "ZL Limiter"
        Type = "msi"
        Url  = "https://github.com/ZL-Audio/ZLLimiter/releases/download/0.1.0/ZL.Limiter-0.1.0-Windows-x86-64.msi"
        License = "AGPL-3.0 (https://github.com/ZL-Audio/ZLLimiter)"
    },
    @{
        Name = "DuskVerb 2"
        Type = "zip"
        Url  = "https://github.com/dusk-audio/dusk-audio-plugins/releases/download/duskverb-2-v1.1.0/duskverb-2-windows.zip"
        License = "GPL-3.0 (https://github.com/dusk-audio/dusk-audio-plugins)"
    },
    @{
        Name = "Tape Echo 2"
        Type = "zip"
        Url  = "https://github.com/dusk-audio/dusk-audio-plugins/releases/download/tape-echo-2-v1.1.0/tape-echo-2-windows.zip"
        License = "GPL-3.0 (https://github.com/dusk-audio/dusk-audio-plugins)"
    },
    @{
        Name = "Multi-Comp"
        Type = "zip"
        Url  = "https://github.com/dusk-audio/dusk-audio-plugins/releases/download/multi-comp-v1.3.11/multi-comp-windows.zip"
        License = "GPL-3.0 (https://github.com/dusk-audio/dusk-audio-plugins)"
    },
    @{
        Name = "Angry Pig"
        Type = "zip"
        Url  = "https://github.com/Rafthouse/angry-pig/releases/download/v1.1.1/AngryPig-Windows-VST3-1.1.1.zip"
        License = "Open Source (https://github.com/Rafthouse/angry-pig)"
    },
    @{
        Name = "QDelay"
        Type = "zip"
        Url  = "https://github.com/tiagolr/qdelay/releases/download/v1.2.3/qdelay-win-v1.2.3.zip"
        License = "GPL-3.0 (https://github.com/tiagolr/qdelay)"
    }
)

$licenseLines = @(
    "AngelDaw Bundled Default Plugins - Third-Party Notices",
    "======================================================",
    ""
)

try {
    foreach ($p in $plugins) {
        $safeName = ($p.Name -replace '[^a-zA-Z0-9_-]', '_')
        $workDir = Join-Path $tempDir $safeName
        $extractDir = Join-Path $workDir "extracted"
        New-Item -ItemType Directory -Force -Path $workDir | Out-Null
        New-Item -ItemType Directory -Force -Path $extractDir | Out-Null

        $ext = if ($p.Type -eq "msi") { ".msi" } else { ".zip" }
        $archivePath = Join-Path $workDir ($safeName + $ext)
        Download-File $p.Url $archivePath

        if ($p.Type -eq "zip") {
            Expand-Archive -Path $archivePath -DestinationPath $extractDir -Force
        } elseif ($p.Type -eq "msi") {
            $proc = Start-Process -FilePath "msiexec.exe" -ArgumentList @("/a", "`"$archivePath`"", "/qn", "TARGETDIR=`"$extractDir`"") -Wait -PassThru
            if ($proc.ExitCode -ne 0) {
                throw "msiexec failed for $($p.Name) with exit code $($proc.ExitCode)"
            }
        }

        Copy-Vst3FromTree $extractDir $bundledDir
        $licenseLines += "- $($p.Name): $($p.License)"
    }

    $licenseLines += "- Utility DSP concepts: AGPL-3.0 (https://github.com/m1m0zzz/utility-clone)"
    $licenseLines += "- Chorus/Flanger DSP concepts: Open Source (https://github.com/cminiutti/Chorus-Flanger-Plugin)"
    Set-Content -Path (Join-Path $bundledDir "LICENSES.txt") -Value $licenseLines -Encoding UTF8
    Write-Host "Successfully bundled all default plugins into $bundledDir"
}
finally {
    if (Test-Path $tempDir) {
        Remove-Item -Recurse -Force $tempDir -ErrorAction SilentlyContinue
    }
}
