# Biome showcase

This is a presentation executable, not a test suite. It renders deterministic
voxel landscapes using the public biome generator, strata, chunk rendering,
skybox and lighting APIs. It produces Full HD PNGs without expected images,
pixel comparisons, GTest registration, benchmarks or coverage.

Configure Sparkle with graphics and tests enabled, then build only the showcase
target (Release recommended):

```sh
cmake --build build --config Release --target SparkleBiomeShowcase
```

Run the resulting executable from a graphical environment with OpenGL 4.6:

```sh
SparkleBiomeShowcase <output-directory> [landscape-name]
python tools/ci/showcase-gallery.py <output-directory>
```

The optional landscape name selects one folder; without it all scenes run.
The GitHub Actions Showcase job uses the Windows Release build and publishes
the PNGs and a standalone gallery (index.html), independently of test results.

Current landscapes: mesa canyon, high peaks, rolling plains, sea, chalk cliffs,
coastal transition, terraced plateaus, desert dunes, volcanic crater and
plains-to-mountains transition. Views include aerial, overview and player-height
shots, positioned relative to the generated voxel surface. Generation is reused
for all views of a landscape.

These are example recipes, not production biome presets. Add future underground
or building/interior scenes when the corresponding real generation features
exist; do not simulate houses with a surface heightfield. Extend the capture
camera with explicit underground positions for cave interiors.

A capture error (missing chunk, OpenGL failure, or file write failure) is
reported as an execution failure, never an image-regression failure.
