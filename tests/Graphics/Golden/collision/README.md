# Collider preview golden GIFs

The Graphics Golden suite uses the real Core primitive colliders, EngineHeadless queryColliders and their world transforms. The mesh is built from the same shape parameters using the Core Primitive3D mesh builders (Mesh3D: positions, normals, indices) and the generic Graphics ColorMesh3DRenderer. The fixture uses an EngineView, ambient and directional lighting, and the production ShadowMap::RenderingSystem with explicit static/dynamic shadow contributors. A ground plane receives shadows.

Fixed bodies remain gray. Moving bodies are blue without another AABB candidate, orange for an AABB candidate, red reserved for exact collision once the production narrow-phase API exists. Self candidates are excluded. Each frame checks the engine candidate set against an exhaustive AABB scan; scenarios assert whether a candidate occurs during the loop. There is intentionally no substitute exact collision algorithm in the test fixture.

The suite covers all nine ordered primitive pairs plus diagonal broad-phase-only proximity, separated paths, touching faces, vertical translation, rotated and scaled primitives, local offsets, mirrored scale, multiple obstacles, opposite and crossing moving paths, mixed fixed and moving objects, and disjoint moving bodies. The animation uses 32 frames at 80 ms, sampling a deterministic out-and-back translation without duplicating turnaround endpoints.

Actual GIFs are written to results/rendering/collision. Expected GIFs belong to tests/Graphics/resources/expectedImages/rendering/collision. Missing references are intentional failures until actual CI-rendered GIFs have been reviewed and committed; no automatic baseline promotion. Existing golden GIF comparison decodes the approved GIF and compares every RGBA frame, allowing the same palette tolerance as model3d previews. Once exact collision is implemented, update the contact classification and approve the intentional blue/orange/red changes.

Initial baseline: the maintainer approved all 22 collision GIFs from [Release CI run 46738204440](https://github.com/EreliaStudio/Sparkle/actions/runs/46738204440) (artifact 15538366232). The expected GIFs were imported byte-for-byte, with SHA-256 verification, in commit `82d9744`.

The camera orbits 90 degrees to the left around its original target, preserving elevation, distance and orthographic framing. Existing references require renewed visual approval after this intentional viewpoint change; no expected GIF is changed automatically.
