# Raycast validation and debug renderer

The RayRenderer is a Graphics-only RenderingComponent3D. Bind the actual
world-space Geometry::Ray; the owner transform is intentionally ignored.
The unlit shader draws a depth-tested segment using a shared two-vertex
buffer. Color is configurable, the renderer respects activation and layer
filters, and each snapshot owns its endpoint and color values.

```cpp
auto &renderer = debugEntity.addComponent<spk::RayRenderer>();
const spk::Geometry::Ray ray({0, 0, 5}, {0, 0, -1}, 10);
const auto hit = spk::services(&engine)->raycast.lock()->cast(ray);
renderer.bind(ray, hit ? hit->distance : ray.length());
renderer.setColor(hit ? spk::RGB{1, 0, 0} : spk::RGB{0, 0.4f, 1});
```

The optional display distance clips the ray without changing the query.
Call clear() to hide the segment. Unbounded/default-length rays require
a finite display distance that can be represented in world coordinates.
A zero-length segment produces no draw.

## Validation

- Geometry tests: normalized direction, point and closed range, tangent
  sphere, mirrored/nonuniform ellipsoid and inverse-transpose normal,
  rotated box, capsule cylinder/caps/interior, two-sided and coplanar
  triangle, degenerate mesh and camera pose/viewport.
- Core integration: category edits, activation, movement, registration,
  stable ties, articulated model movement, real transparent voxel geometry with a gap,
  and a seeded independent exhaustive sphere reference. Direct BVH ray traversal
  validates mask pruning, visitor termination and cached bounds.
- Benchmarks: 1k/10k sparse leaves, 1k dense leaves, 1k/10k/100k mesh
  triangles; timing reported per query and correctness checked.
- Graphics integration: widget-local picking, view layers, resizing,
  detached camera, actual ray draw, immutable snapshot and clear.
- Golden GIF scenarios: primitive sweep and nearest/farther hits,
  triangle-mesh gap, perspective and orthographic picking from a second camera.
  Gray = untouched, orange = farther hit, red = closest hit/ray,
  blue = miss, yellow = impact point. The floor is visual only.

Run the regular CI categories. Missing GIF baselines deliberately fail
after generating the actual animation, as in the collider golden suite.
Review the CI-produced actual GIFs before importing byte-identical
expected references; do not approve them automatically.

## Remaining scope

Timing ceilings are initial conservative safety bounds, not calibrated
performance targets. Tests and shaders need CI compilation and execution.
Singular transforms, degenerate surface semantics, presented-frame
provenance and voxel cell attribution are not silently claimed as
supported by this validation. Broader overlap queries remain separate.

## Approved reference GIFs

The maintainer approved all four Release raycast animations from [CI run 46975264363](https://github.com/EreliaStudio/Sparkle/actions/runs/46975264363) ([artifact 15658960840](https://github.com/EreliaStudio/Sparkle/actions/runs/46975264363/artifacts/15658960840)). The actual GIFs were copied byte-for-byte, with SHA-256 verification, into `tests/Graphics/resources/expectedImages/rendering/raycast/` in commit `75ee9b4`. Each animation contains 32 frames at 320 x 240 pixels. No existing baselines were modified.
