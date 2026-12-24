---
title: "Modding Design Directory Guide"
summary: "Future-looking modding goals; no mod format exists yet and no public contract should be defined before formats are understood."
category: directory-guide
status: current
tags:
  - mods
  - future
---

# Modding design (future)

Target: add new tracks, vehicles and modifications without recompiling the
engine. A versioned manifest, explicit dependency resolution, predictable load
order, isolated content paths and error reporting will be required.

**No mod format exists yet.** Avoid defining incompatible public contracts
before track/car resource formats and engine expectations have been recovered.
Plan a free sample map/car and a validator before the first mod SDK release.

The project's own new art comes in [asset packages](../formats/ASSET-PACKAGES.md).
They are signed with the project's key and are not a format for mods.

