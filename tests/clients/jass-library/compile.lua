if not compiler.has("VMResearchSum") then return nil end
return {
    sources = {assets.read("state"), assets.read("actions")},
    init = "FixtureStart",
}
