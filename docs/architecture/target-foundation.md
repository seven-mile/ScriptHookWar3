# Target Foundation

Status: proposed for review. This document chooses the second route from the
architecture discussion: replace the prototype deliberately through a target
contract, with small independently reviewable PRs. M1 is the first migration
slice, not permission to extend the prototype's global state indefinitely.

## Decisions

### One process boundary and two execution domains

The host DLL may be loaded by different legacy launchers, but one process has
one logical host. Its bootstrap mutex detects a second `.asi`/`.mix` load and
refuses initialization without changing the game. A loader that never runs
PostLoad for an incompatible host still detaches normally.

Only the bootstrap worker may wait for `Game.dll` or perform bounded offline
resolution. Only the confirmed Warcraft III game thread may dispatch a native,
create/destroy game objects, or change a native table. `DllMain` performs no
complex initialization and no blocking unload operation.

```text
loader notification -> HostGuard -> minimal bootstrap worker
                                            |
                                   build identity + resolve plan
                                            |
                               game-thread install/dispatch queue
                                            |
                            MatchScope + CallbackRegistry + IScript
```

### Resolve, validate, then modify

Every address passed to `HookManager` comes from `IGameProfile::Resolve`. It has
a named feature, original byte/IAT expectation, containing module section, and
build identity. Validation happens before any installation. Unsupported or
ambiguous resolution produces a diagnostic and a disabled feature, never an
`exit()` or an unconditional patch.

`HookManager` uses tokens. Each token records the old data and installation
state; destruction restores in reverse dependency order and flushes the
instruction cache after code restoration. A trampoline allocation outlives any
possible execution of its stub. Permanent whole-image `PAGE_EXECUTE_READWRITE`
is not part of the target implementation.

### MatchScope is the resource boundary

`Booted`, `Menu`, `Loading`, `InMatch`, `LeavingMatch` and `Unloading` are
distinct states. Loading a save within a match is not automatically the same as
leaving to the menu, but it invalidates world-bound borrows and triggers a
repository-generation check. No game object borrowed from an old world stays
valid merely because its 32-bit value did not change.

Every script receives an `IScriptHost` and scoped subscription/handle types.
Script teardown is deterministic and independent between scripts. Game events
reach a queue, transition at a known game-thread safe point, and only then
enter SDK dispatch. No resource destruction runs inside Storm's allocator.

### Public SDK versus version adapter

Native names, argument/return types, typed callbacks, and resource ownership
belong to the public SDK. `Game.dll` RVAs, VM member offsets, native-table node
layout, calling-convention shims and IAT choices belong to a version adapter.
They do not appear in SDK headers or game-specific script code.

The first SDK shape is C++ and narrowly scoped. A separately loaded scripting
language or an ABI-stable C interface can be built after the lifecycle is
validated; neither should hide unsafe native calls in asynchronous scripts.

## First five PR boundaries

| PR | Scope | Explicit non-goals |
| --- | --- | --- |
| `01-architecture-foundation` | contracts, invariants, current evidence, review workflows, host-independent resolver tests | game patching, promises of full version support |
| `02-bootstrap-safety` | duplicate-load guard, logging/build identity, minimal bootstrap worker, scoped memory patch manager | full match FSM, trainer behavior |
| `03-native-and-callbacks` | validated native resolver, call marshalling, callback registry, fake-string scope, error isolation | claiming that stale game `code` can be freed immediately |
| `04-match-and-resources` | main-thread scheduler, FSM, callback reclamation, owning group/dialog/trigger/menu scopes | broadening SDK surface before resource counters pass |
| `05-127-adapter` | evidence-bound `1.27` VM/native adapter and probes | copying `1.24e` struct offsets or enabling unverified lifecycle signals |

## Existing work

`fe15c10` is the local `main` baseline; remote `origin/main` is `ccf8312`.
The local commit includes useful trainer work and is not discarded. Its
pre-existing `VK_F7` change, the architecture audit, and research scripts are
preserved in the branch `codex/research-scratch`. User changes must not be
squashed or deleted as "cleanup" in a later PR.

## Acceptance

The architecture foundation is accepted when it documents addresses that cannot
yet be resolved and distinguishes static evidence from dynamic facts. Runtime
subsequent PRs have unit coverage for pure logic and at least one version's map
probe before being described as game-tested.

The first soak gate is 50 controlled map cycles with resource-counter return
to the warmed baseline and zero callback dispatch after scope invalidation.
The broader gate is 100 cycles plus repeated load saves, menu rebuilds,
duplicate injection, unexpected build rejection, and an unload/disable probe.
