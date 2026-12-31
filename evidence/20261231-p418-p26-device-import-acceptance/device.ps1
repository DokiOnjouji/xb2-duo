param(
    [Parameter(Mandatory = $true)][ValidateSet('tap','swipe','key','shot','sleep','text')][string]$Action,
    [ValidateSet('aux','primary')][string]$Display = 'aux',
    [ValidateSet('peanuts','eden')][string]$HostName = 'peanuts',
    [string]$Label = '',
    [int]$X,
    [int]$Y,
    [int]$X2,
    [int]$Y2,
    [int]$Duration = 400,
    [int]$Key,
    [string]$Text = '',
    [int]$Ms = 500,
    [string]$Name = ''
)
$ErrorActionPreference = 'Stop'
$serial = '8707947a'
$adb = 'F:\CodeSpace\platform-tools\adb.exe'
$evidence = $PSScriptRoot
$log = Join-Path $evidence 'actions.jsonl'
$shots = Join-Path $evidence (Join-Path $HostName 'shots')
New-Item -ItemType Directory -Force -Path $shots | Out-Null
$hwc = @{
    aux = '4630946897629354131'
    primary = '4630947073007009426'
}
$inputDisplay = @{ aux = 2; primary = 0 }
function Write-ActionLog([hashtable]$Record) {
    $Record['at'] = Get-Date -Format 'yyyy-MM-dd HH:mm:ss'
    Add-Content -LiteralPath $log -Value ($Record | ConvertTo-Json -Compress -Depth 4) -Encoding utf8
}
function Invoke-Shot([string]$displayName, [string]$shotName) {
    if (-not $shotName) { throw 'shot requires -Name' }
    $target = Join-Path $shots $shotName
    $proc = Start-Process -FilePath $adb -ArgumentList @('-s', $serial, 'exec-out', 'screencap', '-p', '-d', $hwc[$displayName]) -RedirectStandardOutput $target -NoNewWindow -Wait -PassThru
    if ($proc.ExitCode -ne 0 -or -not (Test-Path -LiteralPath $target)) { throw "screencap failed for $displayName" }
    $bytes = (Get-Item -LiteralPath $target).Length
    $sha = (Get-FileHash -Algorithm SHA256 -LiteralPath $target).Hash.ToLowerInvariant()
    Write-ActionLog @{ kind = 'shot'; name = $shotName; display = $hwc[$displayName]; bytes = $bytes; sha256 = $sha }
    Write-Output "SHOT $shotName display=$displayName bytes=$bytes sha256=$sha"
}
switch ($Action) {
    'tap' {
        & $adb -s $serial shell input -d $inputDisplay[$Display] tap $X $Y
        Write-ActionLog @{ kind = 'tap'; display = $inputDisplay[$Display]; label = $Label; x = $X; y = $Y }
        Write-Output "TAP $Label display=$($inputDisplay[$Display]) x=$X y=$Y"
    }
    'swipe' {
        & $adb -s $serial shell input -d $inputDisplay[$Display] swipe $X $Y $X2 $Y2 $Duration
        Write-ActionLog @{ kind = 'swipe'; display = $inputDisplay[$Display]; label = $Label; x = $X; y = $Y; x2 = $X2; y2 = $Y2; duration_ms = $Duration }
        Write-Output "SWIPE $Label display=$($inputDisplay[$Display]) $X,$Y -> $X2,$Y2 ${Duration}ms"
    }
    'key' {
        & $adb -s $serial shell input -d $inputDisplay[$Display] keyevent $Key
        Write-ActionLog @{ kind = 'key'; display = $inputDisplay[$Display]; label = $Label; key = $Key }
        Write-Output "KEY $Label display=$($inputDisplay[$Display]) key=$Key"
    }
    'shot' {
        Invoke-Shot $Display $Name
    }
    'sleep' {
        Start-Sleep -Milliseconds $Ms
        Write-Output "SLEEP ${Ms}ms"
    }
    'text' {
        & $adb -s $serial shell input -d $inputDisplay[$Display] text $Text
        Write-ActionLog @{ kind = 'text'; display = $inputDisplay[$Display]; label = $Label; text = $Text }
        Write-Output "TEXT $Label display=$($inputDisplay[$Display]) text=$Text"
    }
}
