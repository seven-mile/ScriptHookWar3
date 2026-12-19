# Collaboration

- Deliver substantive changes as small, reviewable pull requests to `main`.
- Use `codex/` branches with a sequence and one focused topic per PR.
- Do not push to `main`, merge PRs, enable auto-merge, or mark PRs ready unless
  the user explicitly requests it. New PRs are drafts by default.
- Each PR states what is build-tested, dynamically tested, inferred, and still
  unverified in the game. A successful build or DLL load is not map validation.
- Preserve user and legacy-work backups. Replace prototype code deliberately
  through the target architecture rather than silently deleting it in the next
  feature PR.
- Keep offline reverse engineering outputs under `artifacts/`; never commit
  game binaries, IDBs, dumps, logs, or user-specific analysis databases.
- Existing user changes are preserved on `codex/research-scratch`.

# Engineering Direction

- Target x86 Warcraft III `1.20e`, `1.24e`, and `1.27`; `2.x` is out of scope.
- Do not add a new version by copying a raw RVA or guessing a struct delta.
  Every game address needs a build-bound resolver and a dynamic validation plan.
- No permanent whole-module RWX. Every patch needs byte validation, scoped
  protection, rollback, instruction-cache handling, and ordered teardown.
- Native execution, game resources, and callback destruction follow a confirmed
  game-thread and match-phase contract.
- Distinguish owning handles from borrowed handles. Release composite dialog,
  trigger, callback, string, and bytecode resources as explicit scopes.
- Fail closed on duplicate injection, unknown builds, and ambiguous signatures.
  Do not terminate Warcraft III because a ScriptHookWar3 setup step failed.

# Repository Layout

- `docs/architecture/`: target contracts, rationale, and migration boundaries.
- `docs/research/`: hash-bound experiments and IDA/native discovery evidence.
- `docs/`: audits and workflows that span the runtime and research tools.
- Future runtime code uses `src/` and `include/`; SDK-facing headers and
  implementation are separated during the architecture foundation PR.
- Validation should start as host-independent unit tests before in-game tests.
