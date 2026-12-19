# PR Workflow

1. Start from the approved previous architecture PR or local `main` for the
   first PR. Use `codex/01-architecture-foundation`, then
   `codex/02-bootstrap-safety`, and so on.
2. Keep each PR within the declared boundary. A diff may include contract
   headers, tests, tools, and documentation without already installing hooks.
3. Build `Debug|x86` with MSBuild. Runtime PRs include focused host-independent
   tests first and then an explicitly listed map scenario.
4. Open a draft PR for user review. Do not merge, auto-merge, or push `main`.
   After feedback apply a focused follow-up commit and explain the impact on
   subsequent branches.
5. Preserve logs and dumps outside Git under `artifacts/`; put only bounded
   relevant results and hash-bound analysis conclusions into documentation.

## Validation labels

- **Build**: project or standalone unit tests compile and pass.
- **Static evidence**: exact binary hash with reproducible IDA/XREF evidence.
- **Dynamic probe**: a specific address or lifecycle claim observed in War3.
- **Regression**: repeated behavior passed a stated numerical threshold.

None of these substitutes for a later category. In particular, finding the
same string in three Game.dll files is not proof that they share a VM layout.
