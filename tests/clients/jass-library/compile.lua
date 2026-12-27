if (compiler.lookup("VMResearchSum") or {}).kind ~= "function" then return nil end
assert(compiler.lookup("Player").kind == "native")
assert(compiler.lookup("unit").kind == "type")
assert(compiler.lookup("DoNothing").kind == "function")
return {
    sources = {assets.read("state"), assets.read("actions")},
    init = "FixtureStart",
}
