# MCR-06 full stage matrix

This tracked matrix is generated from the fresh schema-9 report at `analysis/raw/mcr06-stage-matrix-textured-v18-scanline.json` (ignored local run output). The report is bound to the canonical executable and DAT hashes recorded in [the appearance evidence](mcr-06-vehicle-appearance.md). It records component-group metadata separately from texture selectors, plus per-resource face counts for each group and generated wheel geometry. The integer preview applies recovered edge/span and UV stepping after the viewer's own projection; pipeline passes do not establish native-appearance compatibility.

## Aggregate results

- Matrix shape: 8 models × 13 variants = 104 rows.
- Required viewer stages (geometry, texture decode, pixel conversion, UV addressing, material binding, texture application, component-group metadata, generated wheel geometry, integer scanline render, GPU upload, and visible geometry): Geometry 104/104 `PASS`; Texture decode 104/104 `PASS`; Pixel conversion 104/104 `PASS`; UV addressing 104/104 `PASS`; Material binding 104/104 `PASS`; Texture application 104/104 `PASS`; Component-group metadata 104/104 `PASS`; Wheel geometry 104/104 `PASS`; GPU draw 104/104 `PASS`; Visible geometry 104/104 `PASS`; Integer scanline render 104/104 `PASS`.
- Generated wheel geometry: 104/104 `PASS`, with four groups, 64 generated vertices, and 52 generated faces per resource. Wheel cap UV mapping: 104/104 `PASS`; pinned executable material binding: 104/104 `PASS`. The embedded palette and indexed texture are read from the ignored local executable by hash and are not stored in Git. Dynamic steering and spin remain unverified.
- Picker body transform: reconstructed from the pinned executable and applied in the optional review camera at the observed initial 90-degree angle. The orthographic fit is an approximation; native viewport projection, runtime angle, lighting, and renderer row-span masks remain unmatched.
- Original-image comparison: 104/104 `NOT_COMPARED`; the available picker captures still differ in projection, lighting, rasterization, and confirmed runtime variant.
- Representative color-only review: variant 8 ranked closest for all eight captured picker rows under four hue-histogram settings. This supports a livery candidate only; it does not prove live selection or appearance parity and does not alter the 104 `NOT_COMPARED` rows.

## Per-resource matrix

Pipeline order: Geometry / Decode / Pixel / UV / Material / Apply / Groups / Wheel geometry / GPU / Visible / Integer scanline. Group entries list `group_id:face_count` for every byte value present in that resource.

| Model | Variant | DAT | Vertices | Faces | Textured faces | Textures | Groups (face counts) | Pipeline | Wheels | Wheel UV | Wheel material | Reference |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | --- | --- | --- | --- | --- | --- |
| Micro | 0 | 266 | 68 | 132 | 96 | 8 | 0:100, 1:16, 2:4, 3:12 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Micro | 1 | 267 | 68 | 132 | 96 | 8 | 0:100, 1:16, 2:4, 3:12 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Micro | 2 | 268 | 68 | 132 | 96 | 8 | 0:100, 1:16, 2:4, 3:12 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Micro | 3 | 269 | 68 | 132 | 96 | 8 | 0:100, 1:16, 2:4, 3:12 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Micro | 4 | 270 | 68 | 132 | 96 | 8 | 0:100, 1:16, 2:4, 3:12 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Micro | 5 | 271 | 68 | 132 | 96 | 8 | 0:100, 1:16, 2:4, 3:12 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Micro | 6 | 272 | 68 | 132 | 96 | 8 | 0:100, 1:16, 2:4, 3:12 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Micro | 7 | 273 | 68 | 132 | 96 | 8 | 0:100, 1:16, 2:4, 3:12 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Micro | 8 | 274 | 68 | 132 | 96 | 8 | 0:100, 1:16, 2:4, 3:12 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Micro | 9 | 275 | 68 | 132 | 96 | 8 | 0:100, 1:16, 2:4, 3:12 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Micro | 10 | 276 | 68 | 132 | 96 | 8 | 0:100, 1:16, 2:4, 3:12 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Micro | 11 | 277 | 68 | 132 | 96 | 8 | 0:100, 1:16, 2:4, 3:12 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Micro | 12 | 278 | 68 | 132 | 96 | 8 | 0:100, 1:16, 2:4, 3:12 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Kleinwagen | 0 | 279 | 126 | 247 | 178 | 8 | 0:231, 1:5, 2:6, 3:5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Kleinwagen | 1 | 280 | 126 | 247 | 178 | 8 | 0:231, 1:5, 2:6, 3:5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Kleinwagen | 2 | 281 | 126 | 247 | 178 | 8 | 0:231, 1:5, 2:6, 3:5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Kleinwagen | 3 | 282 | 126 | 247 | 178 | 8 | 0:231, 1:5, 2:6, 3:5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Kleinwagen | 4 | 283 | 126 | 247 | 178 | 8 | 0:231, 1:5, 2:6, 3:5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Kleinwagen | 5 | 284 | 126 | 247 | 178 | 8 | 0:231, 1:5, 2:6, 3:5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Kleinwagen | 6 | 285 | 126 | 247 | 178 | 8 | 0:231, 1:5, 2:6, 3:5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Kleinwagen | 7 | 286 | 126 | 247 | 178 | 8 | 0:231, 1:5, 2:6, 3:5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Kleinwagen | 8 | 287 | 126 | 247 | 178 | 8 | 0:231, 1:5, 2:6, 3:5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Kleinwagen | 9 | 288 | 126 | 247 | 178 | 8 | 0:231, 1:5, 2:6, 3:5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Kleinwagen | 10 | 289 | 126 | 247 | 178 | 8 | 0:231, 1:5, 2:6, 3:5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Kleinwagen | 11 | 290 | 126 | 247 | 178 | 8 | 0:231, 1:5, 2:6, 3:5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Kleinwagen | 12 | 291 | 126 | 247 | 178 | 8 | 0:231, 1:5, 2:6, 3:5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Straßenkreuzer | 0 | 253 | 134 | 266 | 204 | 7 | 0:258, 1:2, 2:4, 3:2 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Straßenkreuzer | 1 | 254 | 134 | 266 | 204 | 7 | 0:258, 1:2, 2:4, 3:2 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Straßenkreuzer | 2 | 255 | 134 | 266 | 204 | 7 | 0:258, 1:2, 2:4, 3:2 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Straßenkreuzer | 3 | 256 | 134 | 266 | 204 | 7 | 0:258, 1:2, 2:4, 3:2 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Straßenkreuzer | 4 | 257 | 134 | 266 | 204 | 7 | 0:258, 1:2, 2:4, 3:2 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Straßenkreuzer | 5 | 258 | 134 | 266 | 204 | 7 | 0:258, 1:2, 2:4, 3:2 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Straßenkreuzer | 6 | 259 | 134 | 266 | 204 | 7 | 0:258, 1:2, 2:4, 3:2 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Straßenkreuzer | 7 | 260 | 134 | 266 | 204 | 7 | 0:258, 1:2, 2:4, 3:2 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Straßenkreuzer | 8 | 261 | 134 | 266 | 204 | 7 | 0:258, 1:2, 2:4, 3:2 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Straßenkreuzer | 9 | 262 | 134 | 266 | 204 | 7 | 0:258, 1:2, 2:4, 3:2 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Straßenkreuzer | 10 | 263 | 134 | 266 | 204 | 7 | 0:258, 1:2, 2:4, 3:2 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Straßenkreuzer | 11 | 264 | 134 | 266 | 204 | 7 | 0:258, 1:2, 2:4, 3:2 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Straßenkreuzer | 12 | 265 | 134 | 266 | 204 | 7 | 0:258, 1:2, 2:4, 3:2 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Kleinlaster | 0 | 292 | 146 | 295 | 107 | 8 | 0:279, 1:10, 2:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Kleinlaster | 1 | 293 | 146 | 295 | 107 | 8 | 0:279, 1:10, 2:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Kleinlaster | 2 | 294 | 146 | 295 | 107 | 8 | 0:279, 1:10, 2:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Kleinlaster | 3 | 295 | 146 | 295 | 107 | 8 | 0:279, 1:10, 2:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Kleinlaster | 4 | 296 | 146 | 295 | 107 | 8 | 0:279, 1:10, 2:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Kleinlaster | 5 | 297 | 146 | 295 | 107 | 8 | 0:279, 1:10, 2:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Kleinlaster | 6 | 298 | 146 | 295 | 107 | 8 | 0:279, 1:10, 2:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Kleinlaster | 7 | 299 | 146 | 295 | 107 | 8 | 0:279, 1:10, 2:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Kleinlaster | 8 | 300 | 146 | 295 | 107 | 8 | 0:279, 1:10, 2:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Kleinlaster | 9 | 301 | 146 | 295 | 107 | 8 | 0:279, 1:10, 2:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Kleinlaster | 10 | 302 | 146 | 295 | 107 | 8 | 0:279, 1:10, 2:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Kleinlaster | 11 | 303 | 146 | 295 | 107 | 8 | 0:279, 1:10, 2:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Kleinlaster | 12 | 304 | 146 | 295 | 107 | 8 | 0:279, 1:10, 2:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Transporter | 0 | 305 | 68 | 132 | 86 | 7 | 0:102, 1:6, 2:6, 3:18 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Transporter | 1 | 306 | 68 | 132 | 86 | 7 | 0:102, 1:6, 2:6, 3:18 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Transporter | 2 | 307 | 68 | 132 | 86 | 7 | 0:102, 1:6, 2:6, 3:18 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Transporter | 3 | 308 | 68 | 132 | 86 | 7 | 0:102, 1:6, 2:6, 3:18 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Transporter | 4 | 309 | 68 | 132 | 86 | 7 | 0:102, 1:6, 2:6, 3:18 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Transporter | 5 | 310 | 68 | 132 | 86 | 7 | 0:102, 1:6, 2:6, 3:18 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Transporter | 6 | 311 | 68 | 132 | 86 | 7 | 0:102, 1:6, 2:6, 3:18 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Transporter | 7 | 312 | 68 | 132 | 86 | 7 | 0:102, 1:6, 2:6, 3:18 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Transporter | 8 | 313 | 68 | 132 | 86 | 7 | 0:102, 1:6, 2:6, 3:18 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Transporter | 9 | 314 | 68 | 132 | 86 | 7 | 0:102, 1:6, 2:6, 3:18 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Transporter | 10 | 315 | 68 | 132 | 86 | 7 | 0:102, 1:6, 2:6, 3:18 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Transporter | 11 | 316 | 68 | 132 | 86 | 7 | 0:102, 1:6, 2:6, 3:18 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Transporter | 12 | 317 | 68 | 132 | 86 | 7 | 0:102, 1:6, 2:6, 3:18 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Multi | 0 | 344 | 135 | 264 | 155 | 5 | 0:238, 1:12, 2:2, 3:6, 4:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Multi | 1 | 345 | 135 | 264 | 155 | 5 | 0:238, 1:12, 2:2, 3:6, 4:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Multi | 2 | 346 | 135 | 264 | 155 | 5 | 0:238, 1:12, 2:2, 3:6, 4:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Multi | 3 | 347 | 135 | 264 | 155 | 5 | 0:238, 1:12, 2:2, 3:6, 4:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Multi | 4 | 348 | 135 | 264 | 155 | 5 | 0:238, 1:12, 2:2, 3:6, 4:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Multi | 5 | 349 | 135 | 264 | 155 | 5 | 0:238, 1:12, 2:2, 3:6, 4:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Multi | 6 | 350 | 135 | 264 | 155 | 5 | 0:238, 1:12, 2:2, 3:6, 4:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Multi | 7 | 351 | 135 | 264 | 155 | 5 | 0:238, 1:12, 2:2, 3:6, 4:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Multi | 8 | 352 | 135 | 264 | 155 | 5 | 0:238, 1:12, 2:2, 3:6, 4:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Multi | 9 | 353 | 135 | 264 | 155 | 5 | 0:238, 1:12, 2:2, 3:6, 4:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Multi | 10 | 354 | 135 | 264 | 155 | 5 | 0:238, 1:12, 2:2, 3:6, 4:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Multi | 11 | 355 | 135 | 264 | 155 | 5 | 0:238, 1:12, 2:2, 3:6, 4:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Multi | 12 | 356 | 135 | 264 | 155 | 5 | 0:238, 1:12, 2:2, 3:6, 4:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Meloreas | 0 | 318 | 194 | 249 | 207 | 8 | 0:222, 1:11, 2:10, 3:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Meloreas | 1 | 319 | 194 | 249 | 207 | 8 | 0:222, 1:11, 2:10, 3:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Meloreas | 2 | 320 | 194 | 249 | 207 | 8 | 0:222, 1:11, 2:10, 3:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Meloreas | 3 | 321 | 194 | 249 | 207 | 8 | 0:222, 1:11, 2:10, 3:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Meloreas | 4 | 322 | 194 | 249 | 207 | 8 | 0:222, 1:11, 2:10, 3:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Meloreas | 5 | 323 | 194 | 249 | 207 | 8 | 0:222, 1:11, 2:10, 3:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Meloreas | 6 | 324 | 194 | 249 | 207 | 8 | 0:222, 1:11, 2:10, 3:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Meloreas | 7 | 325 | 194 | 249 | 207 | 8 | 0:222, 1:11, 2:10, 3:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Meloreas | 8 | 326 | 194 | 249 | 207 | 8 | 0:222, 1:11, 2:10, 3:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Meloreas | 9 | 327 | 194 | 249 | 207 | 8 | 0:222, 1:11, 2:10, 3:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Meloreas | 10 | 328 | 194 | 249 | 207 | 8 | 0:222, 1:11, 2:10, 3:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Meloreas | 11 | 329 | 194 | 249 | 207 | 8 | 0:222, 1:11, 2:10, 3:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Meloreas | 12 | 330 | 194 | 249 | 207 | 8 | 0:222, 1:11, 2:10, 3:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Hengst | 0 | 331 | 156 | 180 | 102 | 5 | 0:160, 1:6, 2:4, 3:2, 4:8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Hengst | 1 | 332 | 156 | 180 | 102 | 5 | 0:160, 1:6, 2:4, 3:2, 4:8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Hengst | 2 | 333 | 156 | 180 | 102 | 5 | 0:160, 1:6, 2:4, 3:2, 4:8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Hengst | 3 | 334 | 156 | 180 | 102 | 5 | 0:160, 1:6, 2:4, 3:2, 4:8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Hengst | 4 | 335 | 156 | 180 | 102 | 5 | 0:160, 1:6, 2:4, 3:2, 4:8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Hengst | 5 | 336 | 156 | 180 | 102 | 5 | 0:160, 1:6, 2:4, 3:2, 4:8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Hengst | 6 | 337 | 156 | 180 | 102 | 5 | 0:160, 1:6, 2:4, 3:2, 4:8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Hengst | 7 | 338 | 156 | 180 | 102 | 5 | 0:160, 1:6, 2:4, 3:2, 4:8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Hengst | 8 | 339 | 156 | 180 | 102 | 5 | 0:160, 1:6, 2:4, 3:2, 4:8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Hengst | 9 | 340 | 156 | 180 | 102 | 5 | 0:160, 1:6, 2:4, 3:2, 4:8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Hengst | 10 | 341 | 156 | 180 | 102 | 5 | 0:160, 1:6, 2:4, 3:2, 4:8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Hengst | 11 | 342 | 156 | 180 | 102 | 5 | 0:160, 1:6, 2:4, 3:2, 4:8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |
| Hengst | 12 | 343 | 156 | 180 | 102 | 5 | 0:160, 1:6, 2:4, 3:2, 4:8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_COMPARED |

The mode-1 loader generates two 16-vertex front/rear wheel pairs using the header radii and width, then emits eight side quads, four tire-side triangles, and one cap quad per wheel. `FUN_00416470` selects the front/rear axle offsets and alternates lateral reflection. `FUN_00415ec0` maps the cap quad across the embedded 64×16 descriptor. The viewer reads its 16-entry palette and indexed pixels from the hash-pinned executable at file offset 397432 and binds them as a separate palette-backed layer. Dynamic steering/spin, native lighting, and exact raster parity remain open.

The component-group byte is separate from the texture selector; canonical resources use group values 0–4. All 104 local PPM captures and the full report remain ignored under `analysis/raw/`. The isolated RGB565 masks describe one Wine 640×480×16 run. The integer preview uses the recovered scanline edge and UV divisions after the viewer's orthographic-fit projection; native viewport projection, renderer row-span masks, exact lighting, and runtime angle/variant selection remain open. Protected remote validation is unavailable: the workflow is absent from `main`, GitHub reports no branch protection, environment, or self-hosted runner. The public Draft check is skipped by policy and is not counted as validation. See [reproduction and protected-CI status](../../docs/mcr-06-appearance-validation.md).
The 104 PPM captures in `analysis/raw/mcr06-native-all-variants-v18-scanline` differ from `analysis/raw/mcr06-native-all-variants-v17-picker-camera`.

The 2026-11-02 picker angle review adds five isolated Kleinwagen frames and
37-angle viewer sweeps for DAT 279 (variant 0) and DAT 287 (variant 8). The
best independently normalized silhouette IoU across those captures ranges
from 0.760 to 0.860 for variant 8 and 0.770 to 0.823 for variant 0; the top
variant changes by frame. This is angle/shape candidate evidence only. It does
not match projection scale, pixel placement, lighting, row runs, or runtime
variant, so every row in the 104-resource reference-comparison column remains
`NOT_COMPARED`. See the [appearance validation guide](../../docs/mcr-06-appearance-validation.md)
for the ranking and reproduction commands.
