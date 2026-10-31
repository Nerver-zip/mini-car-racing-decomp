# Evidence: MCR-03 record lineage and gameplay consumer tracing

- Investigation date: 2026-10-31
- Exact game edition: Asphalt Duell
- Executable SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- Archive SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`
- Tool: REA 6.8.0, Ghidra 12.1.2
- Executable format: PE32 x86
- Image base: `0x400000`; addresses below give VA and RVA where useful
- Classification: machine-level copies and field accesses observed; game-role interpretations inferred or unresolved

## Question

Does the repeated 108-byte descriptor consumed by the mode handlers come
directly from a DAT resource, and which fields can be traced to downstream
consumers without assigning speculative track, vehicle, or physics meanings?

## Observations

### Record-buffer lineage

`FUN_0041ac40` (VA `0x41ac40`, RVA `0x1ac40`) calls
`FUN_0041eca0` (VA `0x41eca0`, RVA `0x1eca0`) at VA `0x41aca0`. The wrapper
passes the staging area at `this + 0x4107c` to `FUN_0043ab10` (RVA `0x3ab10`)
and stores the returned end pointer at `this + 0x16c0`. The 108-byte array is
separate: the dispatcher copies `0xd8` dwords (864 bytes, eight 108-byte
slots) from `EBP + 0x33a0` to its stack at VA `0x41ad55–0x41ad67`.
It separately copies eight dwords from `EBP + 0x337c` at
VA `0x41ad69–0x41ad7b`.

Before that copy, the dispatcher initializes eight stack records through
`FUN_0041b0f0` (RVA `0x1b0f0`) at call-site VA `0x41acf1`, using the same
0x6c-byte stride.
The subsequent copy from `EBP + 0x33a0` overwrites that initialized record
area, so the initializer does not explain the active records' origin.

The small decompilation of `FUN_0041b0f0` (VA `0x41b0f0`, RVA `0x1b0f0`)
shows default sentinel and zero writes through offset `+0x54`, then clears a
byte at `+0x58`. This identifies an initializer shape only; it does not give
those fields semantic names or prove a serialized layout.

For the mode 1/5/6 path, `FUN_00421f10` is called at VA `0x41af0a`; the
864-byte record array is copied back to `EBP + 0x33a0` at
VA `0x41af0f–0x41af25`. For modes 7–9, `FUN_004229f0` is called at
VA `0x41af69` and the same-sized copy is written back at
VA `0x41af6e–0x41af84`. Mode 3 calls `FUN_00422290` at VA `0x41af94` with a
separate stack descriptor. The call arguments also include a count/header and
trailing metadata; the 864-byte copy itself is the eight repeated records.

The input to these consumers is therefore an in-memory copy of the existing
object field at `+0x33a0`, not a pointer directly into the DAT staging area.
The `FUN_0041eca0` loader path and the copied object field coexist in the same
dispatcher, but the observed references do not establish how, when, or from
which resource the object field was populated. This does not rule out an
indirect relationship to resources elsewhere in the state setup.

The caller inventory identifies `FUN_00419580` (RVA `0x19580`) as the only
resolved caller of `FUN_0041ac40`. Its instruction listing calls
`FUN_0041d020` (RVA `0x1d020`) at VA `0x4195f9`,
`FUN_0041cd70` (RVA `0x1cd70`) at VA `0x4196e4`, and
`FUN_0041ac40` at VA `0x419a66`. `FUN_0041cd70` walks eight 0x6c-stride
descriptors and checks sentinel values at offsets `+4` and `+0x0c` before
indirect dispatch. The available call and decompiler evidence does not identify
a writer for the active `+0x33a0` records. `FUN_0044fc10` (RVA `0x4fc10`),
called during dispatcher setup, returns the constant `0xd00000`; it supplies
a size value, not a record writer.

### Consumer layout and field accesses

`FUN_00421f10` (VA `0x421f10`, RVA `0x21f10`) receives a count followed by
records at `param_1 + 4`. It advances by `0x1b` dwords (`0x6c` bytes) per
record and copies the count to object state. Its trailer reads are at byte
offsets 868, 872, and 876; its sidecar dword array begins at offset 880.
Those offsets are relative to the handler's count/header pointer.

| Record offset | Observed operation in the handler | Downstream path |
| ---: | --- | --- |
| `+0x04` | Sentinel checked against `-1` | Sets a per-record presence bit |
| `+0x08` | Nonnegative value passed as an index | `FUN_00403490` (RVA `0x3490`) looks up `&DAT_0046d000 + index * 0x38` through `FUN_0044f060` (RVA `0x4f060`) |
| `+0x0c`, `+0x10` | Pair passed as an index/value pair | `FUN_00407ce0` (RVA `0x7ce0`) looks up `&DAT_0046c8b0 + index * 0x1c` through `FUN_0044edf0` (RVA `0x4edf0`) |
| `+0x18` | Values 0 and 1 select output bytes | Two output flags are set conditionally |
| `+0x24/+0x28`, `+0x2c/+0x30`, `+0x34/+0x38` | Three pairs are read at 8-byte spacing | `FUN_0040cea0` (RVA `0xcea0`); each first value indexes an in-memory table at `this + 0x2dd6c`, stride `0x38` |
| `+0x3c`, `+0x40` | Pair passed to a helper; first value also indexes an in-memory table at `this + 0x3b714`, stride `0x20` | `FUN_0040cf30` (RVA `0xcf30`) |
| `+0x44`, `+0x48` | Two dwords copied to the output record | Output record construction |
| `+0x58` | Null-terminated string read | `FUN_0041fce0` copies it to the output object |

The `FUN_00403490` and `FUN_00407ce0` indices address static tables in the
executable; this call path does not resolve them as DAT resource IDs.
`FUN_0040cea0` writes a three-slot subrecord, and `FUN_0040cf30` writes a
four-field subrecord. Their argument and output offsets are observed, but the
game meanings of those values are not established. The role of record offset
`+0x00` is unresolved by this trace.

The output records use a 3000-byte (`0xbb8`) stride. The sidecar values passed
to `FUN_0041fce0` (RVA `0x1fce0`) index a float table at `this + 0x7ce0`; the
handler applies
`FCOS` and `FSIN` to the selected float and writes both results. This helper
also reads the string at record offset `+0x58` and calls `FUN_0043bc50` with
the staging base and output records. `FUN_0043bc50` converts float-derived
values with `__ftol`, calls `FUN_00441ed0` (RVA `0x41ed0`) with packed values,
and calls `FUN_0043f710` (RVA `0x3f710`) on a pointer-adjusted nested object.
A palette/color role is a plausible interpretation of the lookup pattern,
but is not proven by these operations alone. The string scan is null-terminated;
no length guard was demonstrated in this path, so it does not define a safe
serialized string bound.

### Mode differences

- Modes 1, 5, and 6 reach `FUN_00421f10`; it processes the repeated records
  and uses its trailer and sidecar layout described above.
- Modes 7–9 reach `FUN_004229f0` (RVA `0x229f0`); its record walk uses the
  same 108-byte stride and the same pair/helper pattern. Its sidecar starts at byte offset
  888 (`param_1 + 0xde`), with additional words before it at offsets 880 and
  884. It also uses metadata at offsets 868, 872, 876, and 884. The meanings
  of those words remain unresolved.
- Mode 3 reaches `FUN_00422290` (RVA `0x22290`) with a one-off stack
  descriptor. It sets the active count to one, reads the pair at `+0x0c/+0x10`, initializes the three
  `FUN_0040cea0` slots to sentinel/default values, and calls
  `FUN_0041fce0`. It is not evidence that mode 3 parses the same eight-record
  array in the same way.

### Runtime boundary

With separate authorization for this MCR-03 experiment, the exact hash-pinned
executable was started in Wine 11.21 inside a dedicated prefix and a
network-isolated bubblewrap environment. The window appeared, then displayed
the German original-CD/data-not-found message. The bounded filtered trace
shows the EXE opened and mapped at `0x00400000`; it shows no open of the staged
`datfile.dat` before the dialog. Execution stopped at that check. No disc
mapping, check bypass, menu interaction, or gameplay observation was attempted.

The Wine evidence is retained locally under the ignored
`analysis/raw/runtime-traces/mcr03/session/` directory. It is not part of the
repository diff. This run provides a startup stopping point only; it does not
validate the record fields or a resource-to-track/car relationship.

## Hypothesis / uncertainties

The structure behaves like an in-memory object or presentation descriptor:
it uses static lookup tables, per-object tables, sine/cosine transforms,
strings, and large output records. That is an inference from its consumers.
The trace does not establish a track, car, checkpoint, collision, surface,
vehicle-physics, or race-feature meaning for any record or resource ID.

The origin of the active `+0x33a0` array remains unknown. The loader stages
IDs 198–252 through `FUN_0043ab10`, but no direct alias or copy from that
staging range to the repeated records was observed. The next useful static
step is to find a concrete writer to `+0x33a0` and connect its source values to
specific resource starts; only then should a resource format or gameplay
meaning be proposed. `FUN_00419580` has a Ghidra decompiler restart warning,
and some indirect state calls remain unresolved, so this bounded trace does
not prove that no other writer exists.

## REA/Ghidra status

For the requested static work, the REA/Ghidra integration is fully operational:
the pinned PE32/x86 image opened successfully in Ghidra 12.1.2, and REA
returned its architecture,
decompiler output, instruction listings, and caller relationships. This covers
the requested static workflow; it does not make Ghidra's pseudocode equivalent
to source or resolve every indirect call. The machine-level copies and field
accesses above are cross-checked against
instruction evidence rather than treated as faithful source decompilation.
The existing [startup/platform report](startup-and-platform.md) records the
imported library inventory. After exporting the evidence, REA reported the
target closed, no cleanup pending, and Ghidra 12.1.2 available with its
installation, headless, native decompiler, and JDK checks passing. The Wine
startup prompt is independent of the static-analysis integration.

## Reproduction

Recheck the pinned inputs and project gates:

```sh
sha256sum original/asphalt-duell/AsphaltDuell.exe extracted/asphalt-duell/datfile.dat
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

For the static trace, open the exact executable hash with REA's Ghidra
provider, then inspect RVAs `0x1ac40`, `0x19580`, `0x21f10`, `0x22290`,
`0x229f0`, `0x1fce0`, and `0x3bc50`; compare the dispatcher call/copy sites at
VAs `0x41ad55–0x41ad7b`, `0x41af0a–0x41af25`, and `0x41af69–0x41af94`.
Evidence IDs are listed below. The Wine run used a dedicated ignored prefix,
read-only repository bind mounts, writable access only to the prefix and
runtime directory, disabled network access, and a bounded timeout. Its logs
and screenshots remain local under `analysis/raw/`.

## Implementation / tests

No parser or game logic was added. The serialized source and writer for these
records are not known well enough to define a safe format or expected output.
Existing CMake and CTest gates were run for repository regression coverage;
results are recorded in `docs/research-log.md`.

## Evidence references

| Finding | Evidence IDs |
| --- | --- |
| Dispatcher copies, mode call sites, and exact instructions | `ev_246edc1b2c7d07e5412e73153592854d2081c8bd1eab36cd65fdc5e4b9499e28`, `ev_fe3eb5091a856426bc02a81d76b28038f2b9d23e50aad5506f333b98da3a7cce`, `ev_70a3e0fa311046d86f87f589f573f9a1577968b31ef7e5f3706d58629e4d82a8` |
| Loader staging wrapper and callers | `ev_1e2d8149f11c81c3d66374aaaa1c3a782bec286fe908a8f2a41d95b0ed52e290`; MCR-02 loader evidence in [the structured resource map](mcr-02-structured-resource-map.md) |
| `FUN_00421f10` fields and helpers | `ev_d07fe1249f09bc566cb7167c847e2f8df5d70fc235055fa1721b8cec20a686b0`, `ev_cd3cb9e2a4e145f150e2c13c9d3cd473e1ced55ea1fd54cb9653b6bbf1bfaa91`, `ev_bff03ce619ae8318fae09d0ac4874b74c8c9e7143e85e3a0c8022b95ec0a6520`, `ev_d1e122c53dbc8928617e9eff56d4248a08d3c82c8e1e1caa1c92b9a8e7e1295b` |
| Three-slot and four-field writers; static lookup bases | `ev_cd7471e98364e0a0df4c1fc1d62ac3f10c81a799d583db18909c6bd1ff430cd1`, `ev_e63fce0cf1630032cfb704a13aa2db1b929510435a7ee2578776f2f7fc18c851`, `ev_84e9cb7218ded23c946da8c349adfd36984ea4cdb55b1ff9ac905487163d6d5c`, `ev_d5d1541dac6c8feb8dd2a98c8575507467fef563620239ab68cb4c3ddf1b7908`, `ev_a0ca81182fe24eef6e42dd06ecd68f9663572b3db621d2e8d29d243faed25576`, `ev_12390a5011706fa171535b18f4836329a97c7c2c77b7b1d6008df17d1012af6b` |
| Mode 3 and modes 7–9 consumers | `ev_3897835b65077dd84e842ad5d1d36d320545854dff0d19c766430c7ddc14a2c4`, `ev_f46c61e67cab886ad74f994bb312cac871aeb484f51a2130e7074abb89b04fa4`, `ev_3c4e0bb69c5ce2e3f0807956e13ccd0ab5bbbba1738d0d9377e5b2f60fc1e82d`, `ev_60057c6b805c98d4d36fa1bfb60e85ce66f591dfef2c89907e3e47ffe74959b4` |
| Trigonometric transform and nested consumer | `ev_3dc359a1b8a38292e6bcb2639cd5d956d90a30125ac7b47a385156e6792f427b`, `ev_d6e3836852031f6db6889682f70241b73e9688eb30ac8ea2c557e2138e76e341`, `ev_9fda75e1e9756ed6c8edeb8c5c9fe56fd02cea87ce586d2e0c50fc29249b6a32`, `ev_2aec267ad533e3c1b0c08d79839f445da374ba8b035f668211e946e9afb6a312` |
| Upstream state path and size helper | `ev_fa047b19220224e21e806c29f4076e53dc6e0f4083746b1feffed65a3177d372`, `ev_b412d8afa4b967f77d502e09160115dc00dfd0dfe94e0b706901bdc44aa4c4c7`, `ev_10d1ffc2f651eb77f829bcf3ccd72e99a56384252ee3a0e7f80a0dfe346c12e9`, `ev_c521dd34051e36810c859921648bc23670d764e9239d8340e34b5336351537e7`, `ev_7bcd870d20867a1549ded2d4b568fa174b66384daaceb76950c8b8161d58af68`, `ev_2ae1c4a3430dc6cdd119bdd7942d2f8bc97d06f7d45667741dd4e31e73eec809` |
