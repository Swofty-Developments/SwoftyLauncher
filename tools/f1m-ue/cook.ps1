# cook.ps1: cooks one track's scenery from the F1Manager24 project into a container set for a track addon's paks/.
#   powershell -File cook.ps1 -Name Jerez [-Project C:\f1m\F1Manager24\F1Manager24.uproject]
#              [-Engine 'C:\Program Files\Epic Games\UE_5.1'] [-Out C:\f1m\out\Jerez] [-Logs C:\f1m\logs]
#              [-Stage C:\f1m\stage\Jerez]
# 1. The cook commandlet, versioned (no -unversioned: tagged properties, so the game's own classes need no exact
#    stubs), headless (-nullrhi; shaders compile on the CPU in ShaderCompileWorker), the track's level and folder.
# 2. UAT stages and paks the cooked set as IoStore, uncompressed, with chunks: the track's folder is chunk 1
#    (its PrimaryAssetLabel), the engine, the stand-ins and everything else chunk 0, which is never shipped. One
#    UAT runs at a time on the box: another cook's waits for it (-WaitForUATMutex).
# 3. iostore.py checks chunk 1 (only /Game/SwoftyTracks/<Name>/, versioned, no shader library); if chunking put
#    anything else in it, the set is cut from the staged containers with iostore.py subset instead.
param(
    [Parameter(Mandatory = $true)][string]$Name,
    [string]$Project = 'C:\f1m\F1Manager24\F1Manager24.uproject',
    [string]$Engine = 'C:\Program Files\Epic Games\UE_5.1',
    [string]$Out = '',
    [string]$Logs = 'C:\f1m\logs',
    [string]$Stage = ''
)
$ErrorActionPreference = 'Stop'
$Tools = Split-Path -Parent $MyInvocation.MyCommand.Path
$ProjectDir = Split-Path -Parent $Project
if (-not $Out) { $Out = "C:\f1m\out\$Name" }
if (-not $Stage) { $Stage = "C:\f1m\stage\$Name" }
New-Item -ItemType Directory -Force -Path $Logs, $Out | Out-Null
$Editor = Join-Path $Engine 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$Uat = Join-Path $Engine 'Engine\Build\BatchFiles\RunUAT.bat'
$Python = 'C:\Program Files\Python312\python.exe'
foreach ($f in $Editor, $Uat, $Project) { if (-not (Test-Path $f)) { throw "missing $f" } }
function Step($m) { Write-Output ("[{0:HH:mm:ss}] {1}" -f (Get-Date), $m) }

Step "cook $Name"
$Level = "/Game/SwoftyTracks/$Name/Lvl_$Name"
$CookDir = Join-Path $ProjectDir "Content\SwoftyTracks\$Name"
& $Editor $Project -run=cook -targetplatform=Windows -unattended -nullrhi -nosplash -NoLogTimes -utf8output `
    -manifests "-map=$Level" "-cookdir=$CookDir" -CookCultures=en "-abslog=$Logs\cook-$Name.log"
if ($LASTEXITCODE -ne 0) { throw "cook failed ($LASTEXITCODE), see $Logs\cook-$Name.log" }

Step 'stage and pak (IoStore, chunks)'
if (Test-Path $Stage) { Remove-Item -Recurse -Force $Stage }
$UatArgs = @('-nocompileeditor', '-nop4', '-unattended', '-utf8output', '-WaitForUATMutex', "-stagingdirectory=$Stage")
if (Test-Path (Join-Path $Engine 'Engine\Binaries\DotNET\AutomationTool\AutomationTool.dll')) { $UatArgs += '-nocompileuat' }
& $Uat BuildCookRun "-project=$Project" -platform=Win64 -clientconfig=Shipping -skipcook -stage -pak -iostore -manifests @UatArgs `
    *> "$Logs\stage-$Name.log"
if ($LASTEXITCODE -ne 0 -or -not (Test-Path $Stage)) { throw "staging failed ($LASTEXITCODE), see $Logs\stage-$Name.log" }

$Paks = Get-ChildItem -Recurse -Path $Stage -Filter 'pakchunk*-Windows.utoc' | Select-Object -ExpandProperty FullName
Step ("staged: " + (($Paks | ForEach-Object { Split-Path -Leaf $_ }) -join ', '))
$Stem = "SwoftyTrack_$Name"
$Chunk1 = $Paks | Where-Object { $_ -match 'pakchunk1-Windows\.utoc$' } | Select-Object -First 1
$Done = $false
if ($Chunk1) {
    & $Python -I "$Tools\iostore.py" check $Chunk1 --prefix "/Game/SwoftyTracks/$Name/"
    if ($LASTEXITCODE -eq 0) {
        $Base = $Chunk1.Substring(0, $Chunk1.Length - 5)
        Copy-Item "$Base.utoc" "$Out\$Stem.utoc" -Force
        Copy-Item "$Base.ucas" "$Out\$Stem.ucas" -Force
        if (Test-Path "$Base.pak") { Copy-Item "$Base.pak" "$Out\$Stem.pak" -Force }
        $Done = $true
        Step 'chunk 1 is the track set'
    }
}
if (-not $Done) {
    Step "cutting F1Manager24/Content/SwoftyTracks/$Name/ out of the staged containers"
    $Source = $Paks | Where-Object { $_ -match 'pakchunk0-Windows\.utoc$' } | Select-Object -First 1
    if ($Chunk1) { $Source = $Chunk1 }
    & $Python -I "$Tools\iostore.py" subset $Source "F1Manager24/Content/SwoftyTracks/$Name/" $Out $Stem
    if ($LASTEXITCODE -ne 0) { throw 'subset failed' }
}
& $Python -I "$Tools\iostore.py" check "$Out\$Stem.utoc" --prefix "/Game/SwoftyTracks/$Name/"
if ($LASTEXITCODE -ne 0) { throw "the set in $Out failed the check" }
Step "done: $Out\$Stem.{utoc,ucas,pak}"
