# Refresh isolated public-school samples. No background task, no personal database.
param([string]$QtBin = 'D:\CampusPulseSDK\6.8.3\msvc2022_64\bin')
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot\..").Path
$exe=(Resolve-Path "$root\build\Release\CampusPulse.exe").Path
$live=New-Item -ItemType Directory -Path "$root\build\live" -Force
$env:PATH="$QtBin;$env:PATH"
$env:QT_QPA_PLATFORM='offscreen'
$env:QT_QPA_FONTDIR="$env:WINDIR\Fonts"
$failed=@()
foreach($id in 'jlu','sjtu','neu','njupt','neepu'){
    $file=if($id -eq 'neepu'){'neepu.example'}else{$id}
    $argsList="--config ../../configs/schools/$file.json --verify-school --settings-dir $id-settings --database $id.sqlite --onboard-output $id-schools --evidence $id-proof.json --no-system-notifications"
    $p=Start-Process -FilePath $exe -ArgumentList $argsList -WorkingDirectory $live.FullName -WindowStyle Hidden -PassThru -Wait
    if($p.ExitCode -ne 0){$failed+=$id; Write-Warning "$id refresh exit $($p.ExitCode)"}
}
py -X utf8 "$PSScriptRoot\details.py"
if($LASTEXITCODE){throw 'Article refresh failed'}
py -X utf8 "$PSScriptRoot\build.py"
if($LASTEXITCODE){throw 'Mobile build failed'}
if($failed.Count){Write-Warning "Finished with unavailable schools $failed";exit 1}
