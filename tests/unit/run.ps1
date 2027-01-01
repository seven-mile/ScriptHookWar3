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
    cl.exe @common /c "$root/src/packages/plan.cpp" "$root/src/lua/compile.cpp" "$root/src/objects/source.cpp" "$root/src/lua/object_data.cpp"
    if ($LASTEXITCODE) { throw "Data Stage compilation failed" }
    foreach ($test in 'source','references','model','composition') {
        cl.exe @common "$PSScriptRoot/$test.cpp" "/Fo:test-$test.obj" "/Fe:$test.exe" plan.obj compile.obj source.obj object_data.obj /link "/LIBPATH:$deps/lib" lua-c++.lib tomlplusplus.lib zs.lib
        if ($LASTEXITCODE) { throw "$test compilation failed" }
        & "$out/$test.exe" $root
        if ($LASTEXITCODE) { throw "$test failed" }
    }
    cl.exe @common "$PSScriptRoot/ui.cpp" "$root/src/ui/frame.cpp" "$root/src/lua/ui_binding.cpp" /link "/LIBPATH:$deps/lib" lua-c++.lib imgui.lib
    if ($LASTEXITCODE) { throw "UI test compilation failed" }
    & "$out/ui.exe" $root
    if ($LASTEXITCODE) { throw "UI test failed" }
    cl.exe @common "$PSScriptRoot/syntax.cpp" /link "/LIBPATH:$deps/lib" lua-c++.lib
    if ($LASTEXITCODE) { throw "Lua syntax checker compilation failed" }
    & "$out/syntax.exe" "$root/examples" "$root/tests"
    if ($LASTEXITCODE) { throw "Lua syntax check failed" }
} finally {
    Pop-Location
    Write-Host "Test binaries in $out"
}
