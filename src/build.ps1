param([string]$Zig = 'zig.exe', [switch]$Test, [switch]$Stage, [switch]$UiTest)
$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    if(Test-Path -LiteralPath $Zig){$Zig=(Resolve-Path -LiteralPath $Zig).Path}
    $b = Join-Path (Split-Path (Split-Path $PSScriptRoot)) 'MouseLite-build'
    New-Item -ItemType Directory -Force -Path $b | Out-Null
    $env:ZIG_GLOBAL_CACHE_DIR = Join-Path $b 'global'
    $env:ZIG_LOCAL_CACHE_DIR = Join-Path $b 'local'
    $flags = @('-target','x86_64-windows-gnu','-Os','-s','-fno-sanitize=all','-Wall','-Wextra','-luser32','-lgdi32','-lshell32','-ladvapi32','-lhid')
    if($Test) {
        & $Zig cc @flags test.c -o "$b\test.exe"
    } else {
        & $Zig rc /fo "$b\mouse.res" mouse.rc
        if($LASTEXITCODE){throw "Resource compiler failed"}
        if($UiTest){
            & $Zig cc @flags '-Wl,--subsystem,windows' ui-test.c "$b\mouse.res" -o "$b\ui-test.exe"
        } else {
            & $Zig cc @flags '-Wl,--subsystem,windows' main.c "$b\mouse.res" -o "$b\MouseLite.exe"
            if(!$LASTEXITCODE -and !$Stage){Copy-Item -LiteralPath "$b\MouseLite.exe" -Destination '..\MouseLite.exe' -Force}
        }
    }
    if($LASTEXITCODE){throw "Build failed"}
} finally {
    Pop-Location
}
