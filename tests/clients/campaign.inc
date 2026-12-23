bool checkCampaign() {
  objects::Database observed;
  for (const auto& spec : objects::families) {
    std::string bytes;
    if (!classic::copyFile(spec.kind, exportFile, bytes) ||
        !Merge(bytes, {}, spec.kind, nullptr, &observed))
      return false;
  }
  auto expected = world.source.map;
  for (const auto& [key, edit] : world.data)
    if (!edit.fields.empty() || !edit.base.empty())
      expected[key] = world.source.effective(world.data, key);
  log(std::format("native check {} {}", observed.size(), expected.size()));
  return observed == expected;
}
