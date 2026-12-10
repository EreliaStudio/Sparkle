# Collider preview golden GIFs

The Graphics Golden suite uses the real Core primitive colliders, contextual ColliderQuery service and their world transforms. The mesh is built from the same shape parameters using the Core Primitive3D mesh builders (Mesh3D: positions, normals, indices) and the generic Graphics ColorMesh3DRenderer. The fixture uses an EngineView, ambient and directional lighting, and the production ShadowMap::RenderingSystem with explicit static/dynamic shadow contributors. A ground plane receives shadows.

Clear collider geometry is blue and confirmed collision is green. The preview uses OnEntry and OnExit from the production collider; broad-phase candidates alone do not change the color.

The suite covers all nine ordered primitive pairs plus diagonal broad-phase-only proximity, separated paths, touching faces, vertical translation, rotated and scaled primitives, local offsets, mirrored scale, multiple obstacles, opposite and crossing moving paths, mixed fixed and moving objects, and disjoint moving bodies. The animation uses 32 frames at 80 ms, sampling a deterministic out-and-back translation without duplicating turnaround endpoints.

Actual GIFs are written to results/rendering/collision. Expected GIFs belong to tests/Graphics/resources/expectedImages/rendering/collision. Missing references are intentional failures until actual CI-rendered GIFs have been reviewed and committed; no automatic baseline promotion. Existing golden GIF comparison decodes the approved GIF and compares every RGBA frame, allowing the same palette tolerance as model3d previews. Contact colors are driven by production collision subscriptions.

Initial baseline: the maintainer approved all 22 collision GIFs from [Release CI run 46738204440](https://github.com/EreliaStudio/Sparkle/actions/runs/46738204440) (artifact 15538366232). The expected GIFs were imported byte-for-byte, with SHA-256 verification, in commit `82d9744`.

The camera orbits 90 degrees to the left around its original target, preserving elevation, distance and orthographic framing, except for articulated tests which retain the original viewpoint. The existing ambient fill and directional lighting use the production engine; the key light follows the camera quadrant to reveal the visible faces. Existing references require renewed visual approval after this intentional viewpoint change; no expected GIF is changed automatically.

## Engine-first shape cast validation

All 39 Shape Casting Golden scenarios use registered source and obstacle colliders, the real Engine and its contextual ShapeCastService, and the production collider-bound ShapeCastRenderer. Every frame displays a complete independent pose-to-pose query. Linear sweep scenarios may vary source position or geometry; angular and combined-motion scenarios keep the source fixed and independently query each progressively requested motion. A separate collider-free entity owns the requested gray wireframe and TransformGizmo3D. Its pose is the full requested source transform at time 1, including rotation around an offset pivot, translation, and the original source orientation. The gizmo never follows the resolved contact pose.

- Blue: initial pose (position and rotation).
- Gray wireframe with gizmo: requested destination, even when obstructed.
- Green: resolved first impact or initial contact pose.
- Red: initial penetration pose.
- Yellow arrow: contact normal, when available.
- Orange destination: unresolved query, never a miss.

Obstacles remain solid gray. There is no green path or sampled trajectory. Rotating bars and capsules use asymmetric endpoint angles so the destination orientation is distinguishable; the full revolution case intentionally has coincident endpoint poses. If the endpoint and start outlines coincide, the start is drawn over the destination; the contact pose takes precedence on an exact overlap. The minimum translation preview retains the overlap result and independently verifies separation through a registered collider and the engine service. Existing numerical assertions and independent mathematical tests remain. Missing or changed references require maintainer approval. Unresolved queries fail the test and remain visible in actual GIFs, rather than being treated as misses.

## SPK-59: Engine-first integration and performance

Integration tests, scene benchmarks and Goldens use registered entities, actual collider components, contextual services, and production renderers. Independent geometry-only unit tests and isolated algorithm benchmarks remain useful mathematical checks. Articulated previews share the same ColorMeshModel3D between the Model3DCollider and Model3DRenderer; model traversal updates visual poses without manual mesh reconstruction. The separation check uses the registered source and engine query, and raycast Goldens cover live transforms and activation. Scene benchmarks identify timings that include transform edits. Existing expected GIFs and timing ceilings are preserved. Physics Motion is explicitly outside this branch.

## Unified collider events (SPK-63)

Collider subscriptions use OnEntry().subscribe(callback) and OnExit().subscribe(callback). AABB overlap alone does not emit an event. Each pair of colliders remains present until its last intersecting mesh pair separates. Model element selections filter the representative hit; they do not maintain independent contact state. Shape cast preview colors remain unchanged. The revised discrete and physics GIFs require maintainer approval before replacing expected references.
