# Read-only native discovery

Status: **static evidence only**, reproduced against the local Game.dll files
whose SHA256 values are asserted by the tests. No game process was modified by
the scanner, no discovered native has been dynamically invoked, and VM offsets
or `1.27` lifecycle support are not claimed.

## Reproduce

The research scanner uses Python 3.11 and Capstone 5.0.8:

```powershell
python -m pip install --target artifacts\python -r tools\requirements-research.txt
$env:PYTHONPATH = 'tools;artifacts\python'
python tools\test_discover_natives.py
python tools\discover_natives.py 'D:\Local\General\Warcraft III Classic\Game.dll' 'D:\Local\General\Warcraft III Frozen Throne\Game.dll' 'D:\Local\General\Warcraft III 1.27\Game.dll' --output artifacts\natives\reference-scan.json
```

Hash fixtures refer to user-provided offline installations. On other machines,
verify the identical binary hashes before attempting the same assertions; do
not blindly transplant an RVA onto a similarly named game version.

## Observed registration encoding

The `Deg2Rad` string is referenced from two native registration blocks. Each
20-byte entry is four exact x86 instructions:

```asm
push signature
mov  edx, native_name
mov  ecx, native_function
call native_binder
```

Within a selected sequence the binder is invariant, each function points into
an executable section, and all extracted strings are readable within their
sections. Each block must terminate when the exact encoding no longer holds.

Signature strings include not merely `(R)R`, but `(Hhandle;)I`,
`(Hhandle;Hunit;)I`, `(I)Hrace;` and procedure `(S)V` forms. They encode named
handle types and a named handle return, so a native parser must not assume the
complete type grammar is only `H`, `I`, `R`, `B`, `C`, `S`, `V` or that a
non-conforming string can simply end registration.

## Game versus editor registration

All three binaries yield exactly two full registration blocks:

| SHA256-short | Game block | Other block | Game selection evidence |
| --- | ---: | ---: | --- |
| `6b5b4068` | 1064 | 1188 | unique math / game-native implementations vs same-name/shared stub block |
| `c7c95817` | 1167 | 1291 | same binder relation and math implementation distinction |
| `1a4d41eb` | 1167 | 1291 | same binder relation and math implementation distinction |

The second block's many names point to the same stub and has `DebugBreak` near
its end, so it is a candidate editor registration/fallback rather than the
game-native table. However, both blocks include `Preloader`. If multiple
blocks contain this name, selecting the first or stopping at the first
signature mismatch is not sufficient.

The scanner classifies the non-stub block using distinct implementations of
`Deg2Rad`, `Rad2Deg`, `Sin`, `Cos`, `Tan`, `Asin`, `Acos`, `Atan`, and `Pow`.
It preserves both full blocks and reports excluded sequences rather than
merging them by name.

## What `1.27` gives us

For the exact local `1.27` binary, the complete game block's names and
signatures match the local `1.24e` game block. Sample static candidates:

```text
Deg2Rad      (R)R                    Game.dll+0x1DF360
Player       (I)Hplayer;             Game.dll+0x1F1E70
CreateGroup  ()Hgroup;               Game.dll+0x1DE080
IsUnitType   (Hunit;Hunittype;)B     Game.dll+0x1E8CC0
GetPlayerName (Hplayer;)S            Game.dll+0x1E3D40
Preloader    (S)V                    Game.dll+0x1F2190
```

These are useful dynamic-probe targets; **not a promise that every offset can
be copied into the current hardcoded VM adapter.** The next C++ resolver can
read this exact code form without a separate per-native RVA table. It should
retain the original immediate bytes and reject ASLR-relative mistakes,
ambiguous blocks, distinct binder values, duplicate lookup keys, read outside
sections, malformed/unknown signature types, or modified bytes after resolve.

## Validation boundaries

Build-independent tests cover the game/editor selection, expected counts,
fixtures' hashes, signature examples, invalid candidate rejection, and equality
of `1.24e` and `1.27` names/signatures. The final run is 6/6 tests passed.

Still required:

1. IDA cross-reference/decompilation corroboration of registration and binder.
2. CDB on a confirmed loader, with `Game.dll` hash/base and game-thread proof.
3. One harmless constant/math native invocation before string or group tests.
4. Native-table lookup and callback code tests separated from VM discovery.
5. `1.27` string return, fake-string input, `GetPlayerName`, and repeated calls.

No official `Game.pdb` was supplied by Microsoft's public symbol server during
IDA loading for the observed local `1.24e` or `1.27` binary. IDA logged
distinct GUID/age requests and no matching PDB. A PDB pathname embedded in
the binary is not a downloadable symbol.

See `docs/research/ida-batch-notes.md` for the separate current IDA batch
automation blocker; it must not be mistaken for a failed static discovery.
