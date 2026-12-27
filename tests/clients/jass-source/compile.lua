assert(compiler.lookup("FixtureStart").kind == "function")
assert(compiler.lookup("FixtureStarts").kind == "global")
return {
    sources = {assets.read("start")},
    init = "FixtureDriver",
}
