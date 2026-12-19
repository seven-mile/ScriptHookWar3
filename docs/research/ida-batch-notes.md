# IDA batch notes

IDA command available: `C:\Program Files\IDA Professional 9.5\idat.exe`.

The intended script is `scripts/export_ida_symbols.py`. It records static
functions, anchor strings, XREFs, disassembly neighborhoods, and JSON evidence
without modifying the input executable. It deliberately exits the database
instead of saving user annotations.

Both the old `Game.idb` and new `Game.dll` load attempts started IDA database
initialization, but the legacy database was not automatically migrated into a
verified export. `Game.idb` is thus a retained research asset, not yet an
automatically verified compatible database.

Minimal standalone print-and-exit probes reached Python. `ida_auto.auto_wait()`
then failed to return while the log remained at the initial FLIRT phase. Two
independently started local copies reproduced this under the text controller,
with CPU continuing to accumulate. This may be an environment/configuration
queue issue, a hanging plugin/auto-analysis task, or a normal long-running full
analysis: it has not been root-caused here. Do not silently skip auto analysis
in a way which produces invalid native function boundaries.

The next iteration should:

- inspect the pending auto-analysis queue and cancel/complete it explicitly;
- run the scanner in a freshly isolated IDAUSR directory rather than treating
  other local plugins as required runtime dependencies;
- point the logger and export output at the workspace before invoking IDA;
- cross-check the independent read-only Capstone scanner, rather than using a
  blocked interrupt as a reason to invent offsets.

This is useful dynamic-analysis workflow research, not evidence of a corrupt
game binary and not proof of the current IDA exporter having finished.
