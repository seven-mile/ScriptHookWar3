# Run from a Visual Studio Developer PowerShell for the target architecture.
param([Parameter(Mandatory)][string]$TripletDir)
$ErrorActionPreference = 'Stop'
$deps = (Resolve-Path $TripletDir).Path
$root = (Resolve-Path "$PSScriptRoot/../..").Path
$out = Join-Path ([IO.Path]::GetTempPath()) ("shw3-" + [guid]::NewGuid())
New-Item -ItemType Directory -Path $out | Out-Null
Push-Location $out
try {
    $common = '/nologo','/std:c++20','/EHsc','/utf-8','/MT','/UNDEBUG',"/I$deps/include","/I$root/src"
    cl.exe @common /c "$root/src/packages/plan.cpp" "$root/src/objects/source.cpp" "$root/src/lua/object_data.cpp"
    if ($LASTEXITCODE) { throw "Data Stage compilation failed" }
    foreach ($test in 'source','model','composition') {
        cl.exe @common "$PSScriptRoot/$test.cpp" "/Fo:test-$test.obj" "/Fe:$test.exe" plan.obj source.obj object_data.obj /link "/LIBPATH:$deps/lib" lua.lib tomlplusplus.lib
        if ($LASTEXITCODE) { throw "$test compilation failed" }
        & "$out/$test.exe"
        if ($LASTEXITCODE) { throw "$test failed" }
    }
    cl.exe @common /c "$root/src/engine/classic/jass/vm.cpp" "/Fo:vm.obj"
    if ($LASTEXITCODE) { throw "Symbol source compilation failed" }
    cl.exe @common "$PSScriptRoot/symbol.cpp" "/Fo:test-symbol.obj" "/Fe:symbol.exe" vm.obj
    if ($LASTEXITCODE) { throw "symbol compilation failed" }
    & "$out/symbol.exe"
    if ($LASTEXITCODE) { throw "symbol failed" }
} finally {
    Pop-Location
    Write-Host "Test binaries in $out"
}
