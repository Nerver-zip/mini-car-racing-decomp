# MCR-06 full stage matrix (v8)

This tracked matrix records every canonical model/variant row from the fresh schema-5 report at `analysis/raw/mcr06-stage-matrix-textured-v8.json` (ignored local run output). The report is bound to the canonical executable and DAT hashes recorded in [the appearance evidence](mcr-06-vehicle-appearance.md). On 2026-11-02, the direct llvmpipe batch and dev CTest each reran all 104 resources and passed; v8's per-resource statuses match v7 exactly. Static tracing joins the main view's mode-0 projected scanline writer to the per-view locked DirectDraw pointer and pitch. The renderer mode starts at 0 and shared setup can change it to 1 when game state `+0x16d8` is 1; the mode during the vehicle capture remains unobserved. The picker mode-2 path uses a separate supersample buffer and mask-aware `FUN_00414d00` resolve, modeled by a regression-tested core helper. Picker variant and visual parity remain unresolved; wheel candidates remain inferred and every reference-comparison row remains `NOT_COMPARED`.

## Aggregate results

- Matrix shape: 8 models × 13 variants = 104 rows.
- Geometry, texture decode, pixel-format conversion, UV addressing, material binding, texture application, GPU draw, and visible geometry: 104/104 `PASS` each.
- Viewer-only wheel candidates: 104/104 `INFERRED`, four per row; this is not a native wheel assembly pass.
- Original-image comparison: 104/104 `NOT_COMPARED`; the four reviewed picker pairs are qualitative and use unmatched cameras/scales.

## Per-resource matrix

Pipeline order: Geometry / Decode / Pixel / UV / Material / Apply / GPU / Visible. The pipeline column lists one status for each stage in that order.

| Model | Variant | DAT | Vertices | Faces | Textured faces | Textures | Pipeline | Wheels | Reference |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | --- | --- | --- |
| Micro | 0 | 266 | 68 | 132 | 96 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Micro | 1 | 267 | 68 | 132 | 96 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Micro | 2 | 268 | 68 | 132 | 96 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Micro | 3 | 269 | 68 | 132 | 96 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Micro | 4 | 270 | 68 | 132 | 96 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Micro | 5 | 271 | 68 | 132 | 96 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Micro | 6 | 272 | 68 | 132 | 96 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Micro | 7 | 273 | 68 | 132 | 96 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Micro | 8 | 274 | 68 | 132 | 96 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Micro | 9 | 275 | 68 | 132 | 96 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Micro | 10 | 276 | 68 | 132 | 96 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Micro | 11 | 277 | 68 | 132 | 96 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Micro | 12 | 278 | 68 | 132 | 96 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Kleinwagen | 0 | 279 | 126 | 247 | 178 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Kleinwagen | 1 | 280 | 126 | 247 | 178 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Kleinwagen | 2 | 281 | 126 | 247 | 178 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Kleinwagen | 3 | 282 | 126 | 247 | 178 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Kleinwagen | 4 | 283 | 126 | 247 | 178 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Kleinwagen | 5 | 284 | 126 | 247 | 178 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Kleinwagen | 6 | 285 | 126 | 247 | 178 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Kleinwagen | 7 | 286 | 126 | 247 | 178 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Kleinwagen | 8 | 287 | 126 | 247 | 178 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Kleinwagen | 9 | 288 | 126 | 247 | 178 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Kleinwagen | 10 | 289 | 126 | 247 | 178 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Kleinwagen | 11 | 290 | 126 | 247 | 178 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Kleinwagen | 12 | 291 | 126 | 247 | 178 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 2 | 0 | 253 | 134 | 266 | 204 | 7 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 2 | 1 | 254 | 134 | 266 | 204 | 7 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 2 | 2 | 255 | 134 | 266 | 204 | 7 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 2 | 3 | 256 | 134 | 266 | 204 | 7 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 2 | 4 | 257 | 134 | 266 | 204 | 7 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 2 | 5 | 258 | 134 | 266 | 204 | 7 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 2 | 6 | 259 | 134 | 266 | 204 | 7 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 2 | 7 | 260 | 134 | 266 | 204 | 7 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 2 | 8 | 261 | 134 | 266 | 204 | 7 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 2 | 9 | 262 | 134 | 266 | 204 | 7 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 2 | 10 | 263 | 134 | 266 | 204 | 7 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 2 | 11 | 264 | 134 | 266 | 204 | 7 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 2 | 12 | 265 | 134 | 266 | 204 | 7 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 3 | 0 | 292 | 146 | 295 | 107 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 3 | 1 | 293 | 146 | 295 | 107 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 3 | 2 | 294 | 146 | 295 | 107 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 3 | 3 | 295 | 146 | 295 | 107 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 3 | 4 | 296 | 146 | 295 | 107 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 3 | 5 | 297 | 146 | 295 | 107 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 3 | 6 | 298 | 146 | 295 | 107 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 3 | 7 | 299 | 146 | 295 | 107 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 3 | 8 | 300 | 146 | 295 | 107 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 3 | 9 | 301 | 146 | 295 | 107 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 3 | 10 | 302 | 146 | 295 | 107 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 3 | 11 | 303 | 146 | 295 | 107 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 3 | 12 | 304 | 146 | 295 | 107 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 4 | 0 | 305 | 68 | 132 | 86 | 7 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 4 | 1 | 306 | 68 | 132 | 86 | 7 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 4 | 2 | 307 | 68 | 132 | 86 | 7 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 4 | 3 | 308 | 68 | 132 | 86 | 7 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 4 | 4 | 309 | 68 | 132 | 86 | 7 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 4 | 5 | 310 | 68 | 132 | 86 | 7 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 4 | 6 | 311 | 68 | 132 | 86 | 7 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 4 | 7 | 312 | 68 | 132 | 86 | 7 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 4 | 8 | 313 | 68 | 132 | 86 | 7 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 4 | 9 | 314 | 68 | 132 | 86 | 7 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 4 | 10 | 315 | 68 | 132 | 86 | 7 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 4 | 11 | 316 | 68 | 132 | 86 | 7 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 4 | 12 | 317 | 68 | 132 | 86 | 7 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 5 | 0 | 344 | 135 | 264 | 155 | 5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 5 | 1 | 345 | 135 | 264 | 155 | 5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 5 | 2 | 346 | 135 | 264 | 155 | 5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 5 | 3 | 347 | 135 | 264 | 155 | 5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 5 | 4 | 348 | 135 | 264 | 155 | 5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 5 | 5 | 349 | 135 | 264 | 155 | 5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 5 | 6 | 350 | 135 | 264 | 155 | 5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 5 | 7 | 351 | 135 | 264 | 155 | 5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 5 | 8 | 352 | 135 | 264 | 155 | 5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 5 | 9 | 353 | 135 | 264 | 155 | 5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 5 | 10 | 354 | 135 | 264 | 155 | 5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 5 | 11 | 355 | 135 | 264 | 155 | 5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 5 | 12 | 356 | 135 | 264 | 155 | 5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 6 | 0 | 318 | 194 | 249 | 207 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 6 | 1 | 319 | 194 | 249 | 207 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 6 | 2 | 320 | 194 | 249 | 207 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 6 | 3 | 321 | 194 | 249 | 207 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 6 | 4 | 322 | 194 | 249 | 207 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 6 | 5 | 323 | 194 | 249 | 207 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 6 | 6 | 324 | 194 | 249 | 207 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 6 | 7 | 325 | 194 | 249 | 207 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 6 | 8 | 326 | 194 | 249 | 207 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 6 | 9 | 327 | 194 | 249 | 207 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 6 | 10 | 328 | 194 | 249 | 207 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 6 | 11 | 329 | 194 | 249 | 207 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 6 | 12 | 330 | 194 | 249 | 207 | 8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 7 | 0 | 331 | 156 | 180 | 102 | 5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 7 | 1 | 332 | 156 | 180 | 102 | 5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 7 | 2 | 333 | 156 | 180 | 102 | 5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 7 | 3 | 334 | 156 | 180 | 102 | 5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 7 | 4 | 335 | 156 | 180 | 102 | 5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 7 | 5 | 336 | 156 | 180 | 102 | 5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 7 | 6 | 337 | 156 | 180 | 102 | 5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 7 | 7 | 338 | 156 | 180 | 102 | 5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 7 | 8 | 339 | 156 | 180 | 102 | 5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 7 | 9 | 340 | 156 | 180 | 102 | 5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 7 | 10 | 341 | 156 | 180 | 102 | 5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 7 | 11 | 342 | 156 | 180 | 102 | 5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |
| Model 7 | 12 | 343 | 156 | 180 | 102 | 5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | INFERRED (4) | NOT_COMPARED |

The v8 headless Xvfb/llvmpipe batch reported 104 resources, 104 visible, and 0 failed. Its per-resource status data and 104 PPM captures are byte-identical to v7. These are local viewer-pipeline results, not native-appearance compatibility results. The RGB565 masks in the report were observed in one isolated Wine 640×480×16 run. Face-normal and intensity arithmetic and the picker selection/draw path plus its initial projection values are traced. Full projection behavior, lighting inputs, runtime variant selection, and per-vehicle transform still need matched output evidence; quad span tie-breaking remains open.

Four viewer-only wheel candidates render in every row and remain `INFERRED`; no native object/mesh binding to the contact points is established. The four reviewed picker labels trace to model rows 0, 1, 6, and 7. Cropped thumbnails visually suggest variant 8 for those rows, but the selected DAT IDs/variants were not read and camera projection, scale, lighting, and rasterization remain unmatched. Every row therefore remains `NOT_COMPARED`. See [reproduction and protected-CI status](../../docs/mcr-06-appearance-validation.md).
