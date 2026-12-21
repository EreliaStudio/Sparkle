# Mesh-only collision test migration — initial audit

Scope: V0.1.5 collision/spatial interaction, not unrelated networking, UI or world tests. This is an initial source inventory, not an execution report. Each disposition is provisional until the test body and its replacement assertions are reviewed; do not delete tests based only on this inventory.

## Target contracts

- Geometry::Mesh is the sole collision geometry. Box, sphere and capsule factories return ordinary meshes; curved primitives have explicit tessellation resolution. Test closed outward winding, valid indices, no degenerate triangles, bounds, determinism and measured approximation against the actual mesh.
- Collider owns an independent GroupMask (CategoryMask, 128 bits); Entity exposes LayerMask and TagMask. Filter dimensions are independent; any bit within a dimension, all supplied dimensions across dimensions, absent vs empty distinct. Physics is a predefined named group; collider count is not fixed.
- CompositeCollider: one world BVH leaf, per-mesh transformed cached AABB, union of nonempty child AABBs, linear child rejection. MeshBVH immutable/shared and not rebuilt for rigid pose edits. Model3DCollider binds all configured model meshes and follows hierarchy and pose editions; preserve element identity. Empty composite is not indexed.
- Intersection/raycast/shape casting use actual triangles; no analytic primitive oracle for faceted geometry. Test broad-phase false positives, coplanarity, tangency, open/closed semantics explicitly, affine transforms, nearest hit, no hit, zero motion, initial overlap, thin obstacles, rotation around source pivot, combined motion, and earliest impact across child pairs. Do not promise a penetration depth for arbitrary concave meshes without a defined contract.
- Prefer engine-owned entities, services and real colliders for integration. Keep narrowly scoped numerical unit tests for geometry. Golden GIFs are supplemental, never the only assertion. Keep stress/lifecycle/ASan coverage and benchmark actual final mesh workloads; no mandatory comparison with removed analytic primitives.

## Initial per-test inventory

Legend: KEEP = retain contract, adapt fixture/API if needed; REWRITE = retain scenario but replace analytic oracle or primitive-specific setup; REVIEW = resolve event, physics, expert API or voxel scope before rewriting; REPLACE = obsolete primitive-only API/pair matrix, replace with mesh contract tests.

### `tests/Core/Unit/collision/collider_test.cpp`

| Test | Proposed disposition |
| --- | --- |
| `ColliderTest.DetachedConstructionPreservesComponentTraits` | KEEP — retain observable contract |
| `ColliderTest.EntityOwnsColliderAsComponentWithoutSystem` | KEEP — retain observable contract |
| `ColliderTest.EngineContextFollowsOwner` | KEEP — retain observable contract |
| `ColliderTest.AttachmentNotificationObservesNewOwnerAndContext` | KEEP — retain observable contract |
| `ColliderTest.DetachedGeometryEditionNotifies` | KEEP — retain observable contract |
| `ColliderTest.TranslationRotationAndScaleNotify` | KEEP — retain observable contract |
| `ColliderTest.UnchangedTransformDoesNotNotify` | KEEP — retain observable contract |
| `ColliderTest.SameOwnerAttachmentIsNoOp` | KEEP — retain observable contract |
| `ColliderTest.ReattachmentWithinSameContextReplacesSubscription` | KEEP — retain observable contract |
| `ColliderTest.DetachStopsTransformNotifications` | KEEP — retain observable contract |
| `ColliderTest.InvalidOwnerPreservesAttachmentAndSubscription` | KEEP — retain observable contract |
| `ColliderTest.MultipleCollidersNotifyIndependently` | KEEP — retain observable contract |
| `ColliderTest.AncestorTransformEditionNotifiesCollider` | KEEP — retain observable contract |
| `ColliderTest.OwnerReparentingNotifies` | KEEP — retain observable contract |
| `ColliderTest.ResigningContractStopsNotification` | KEEP — retain observable contract |
| `ColliderTest.DestroyingColliderInvalidatesContract` | KEEP — retain observable contract |
| `ColliderTest.OwnerDestroyedBeforeExternalCollider` | KEEP — retain observable contract |
| `ColliderTest.EffectiveActivationUsesInheritedComponentRules` | KEEP — retain observable contract |
| `ColliderTest.CategoryEditionsFollowOwnerAndUpdateIndexedLeaf` | KEEP — retain observable contract |
| `ColliderTest.IndividualOwnerCategoryEditsRefreshAllAttachedColliders` | KEEP — retain observable contract |
| `ColliderTest.TransformEditionUpdatesIndexBeforeNotifyingSubscribers` | KEEP — retain observable contract |
| `ColliderTest.AncestorAndLocalGeometryEditionsRefreshIndexedBounds` | KEEP — retain observable contract |
| `ColliderTest.ReattachmentRefreshesBoundsAndReplacesTransformSubscription` | KEEP — retain observable contract |
| `ColliderTest.CategoryEditionsDoNotSampleBoundingBox` | KEEP — retain observable contract |
| `ColliderTest.AutomaticMembershipAcrossIndependentEngines` | KEEP — retain observable contract |
| `ColliderTest.ExistingEngineEntityAddsAndRemovesMultipleColliders` | KEEP — retain observable contract |
| `ColliderTest.ReparentingAndAncestorTransformsRefreshEngineQueries` | KEEP — retain observable contract |
| `ColliderTest.ReattachingExternalColliderTransfersRegistration` | KEEP — retain observable contract |
| `ColliderTest.InactiveCollidersStayIndexedButAreExcludedFromQueries` | KEEP — retain observable contract |
| `ColliderTest.CategoryChangesAndGeometryAreVisibleBeforeEditionNotification` | KEEP — retain observable contract |
| `ColliderTest.EngineAndOwnerDestructionDetachSurvivingCollider` | KEEP — retain observable contract |
| `ColliderTest.ExternalColliderDestructionAndStandaloneIndexTransfer` | KEEP — retain observable contract |
| `ColliderTest.RepeatedContextCyclesWithLargePopulation` | KEEP — retain observable contract |
| `ColliderTest.EngineDestroyedBeforeEntityAndOwnedCollider` | KEEP — retain observable contract |
| `ColliderTest.DestroyingParentDetachesSurvivingChildHierarchy` | KEEP — retain observable contract |
| `ColliderTest.IndependentEnginesContainOnlyTheirOwnColliders` | KEEP — retain observable contract |
| `ColliderTest.ReparentWithinEngineRefreshesGeometryAndInheritedActivation` | KEEP — retain observable contract |
| `ColliderTest.CollectionOwnedColliderCannotBeReattached` | KEEP — retain observable contract |
| `ColliderTest.IndependentContextChangeIsRejectedThroughBase` | KEEP — retain observable contract |
| `ColliderTest.WrongEngineRemovalDoesNotChangeMembership` | KEEP — retain observable contract |
| `ColliderTest.BoundingBoxCacheIsSharedByQueriesAndShapeReads` | KEEP — retain observable contract |
| `ColliderTest.ThrowingContextObserverDoesNotInterruptMembership` | KEEP — retain observable contract |
| `ColliderTest.ThrowingTransformObserverDoesNotInterruptSiblingOrDescendantUpdates` | KEEP — retain observable contract |
| `ColliderTest.InvalidBoundsLeaveIndexAndValidEditionRestoresMembership` | KEEP — retain observable contract |
| `ColliderTest.ReciprocalContactsFollowLifecycleAndFilters` | REVIEW — preserve applicable lifecycle/geometry guarantee; contact-event policy and numerical oracle require explicit contract |
| `ColliderTest.CollisionTransitionsAreDistinctFromAABBTransitions` | REVIEW — preserve applicable lifecycle/geometry guarantee; contact-event policy and numerical oracle require explicit contract |
| `ColliderTest.CallbackMovementQueuesReciprocalExitWithoutRecursion` | REVIEW — preserve applicable lifecycle/geometry guarantee; contact-event policy and numerical oracle require explicit contract |
| `ColliderTest.AncestorDeactivationAndDestructionRemoveContacts` | KEEP — retain observable contract |
| `ColliderTest.CollisionChannelsDistinguishContactAndPenetration` | REVIEW — preserve applicable lifecycle/geometry guarantee; contact-event policy and numerical oracle require explicit contract |
| `ColliderTest.CollisionChannelsUseEngineContactTolerance` | REVIEW — preserve applicable lifecycle/geometry guarantee; contact-event policy and numerical oracle require explicit contract |

### `tests/Core/Unit/collision/model_3d_collider_test.cpp`

| Test | Proposed disposition |
| --- | --- |
| `Model3DColliderTest.ArticulationUpdatesRegisteredBounds` | KEEP + EXTEND — composite child bounds, pivot, element identity and model pose |
| `Model3DColliderTest.IndependentPosesAndStationaryFirstModel` | KEEP + EXTEND — composite child bounds, pivot, element identity and model pose |
| `Model3DColliderTest.StationaryHandReceivesReciprocalContactEvents` | REVIEW — preserve applicable lifecycle/geometry guarantee; contact-event policy and numerical oracle require explicit contract |

### `tests/Core/Unit/geometry/bvh_test.cpp`

| Test | Proposed disposition |
| --- | --- |
| `BVHTest.EmptyTreeDoesNotVisitAnything` | KEEP — retain observable contract |
| `BVHTest.SingleLeafSupportsQueriesAndRemoval` | KEEP — retain observable contract |
| `BVHTest.ClosedOverlapIncludesTouchingLeaves` | KEEP — retain observable contract |
| `BVHTest.UpdatePreservesLeafIdentityAndMembership` | KEEP — retain observable contract |
| `BVHTest.ContainedEditsRefitExactBoundsWithoutResamplingNeighbours` | KEEP — retain observable contract |
| `BVHTest.SingleLeafUpdateKeepsMembership` | KEEP — retain observable contract |
| `BVHTest.RejectsDuplicateAndForeignMembership` | KEEP — retain observable contract |
| `BVHTest.InvalidBoundsDoNotMutateTree` | KEEP — retain observable contract |
| `BVHTest.ThrowingBoundingBoxPreservesPreviousMembership` | KEEP — retain observable contract |
| `BVHTest.VisitorCanStopAfterFirstCandidate` | KEEP — retain observable contract |
| `BVHTest.QueryReturnsOriginalLeafObjects` | KEEP — retain observable contract |
| `BVHTest.LeafBoundsAreSampledOnlyOnInsertAndUpdate` | KEEP — retain observable contract |
| `BVHTest.LeafDestructionAutomaticallyRemovesMembership` | KEEP — retain observable contract |
| `BVHTest.DestructionOfOnlyLeafEmptiesTree` | KEEP — retain observable contract |
| `BVHTest.TreeDestructionReleasesSurvivingLeaves` | KEEP — retain observable contract |
| `BVHTest.OrderedInsertionRemainsBalancedAndLeavesStayValid` | KEEP — retain observable contract |
| `BVHTest.IdenticalBoundsDoNotDegenerateIntoAChain` | KEEP — retain observable contract |
| `BVHTest.SeededMixedOperationsMatchBruteForce` | KEEP — retain observable contract |
| `BVHTest.FilterMatchesBothCategoriesOnSameLeafAndRefitsOnEdition` | KEEP + EXTEND — add independent group masks and brute-force oracle |
| `BVHTest.NamedMasksAllocateUniqueBitsAndRejectOverflow` | KEEP + EXTEND — add independent group masks and brute-force oracle |
| `BVHTest.AbsentFiltersIncludeUncategorizedLeavesButEmptyFiltersMatchNothing` | KEEP — retain observable contract |
| `BVHTest.MultipleBitsUseAnyMatchWithinEachDimension` | KEEP — retain observable contract |
| `BVHTest.DeepTreePropagatesCategoryEditsWithoutReadingGeometry` | KEEP + EXTEND — add independent group masks and brute-force oracle |
| `BVHTest.CategoryMasksSurviveOrderedInsertionsRotationsAndMoves` | KEEP + EXTEND — add independent group masks and brute-force oracle |
| `BVHTest.RemovingAndDestroyingLeavesClearsMasksAndRecycledBranches` | KEEP + EXTEND — add independent group masks and brute-force oracle |
| `BVHTest.DetachedLeafCanChangeCategoriesAndJoinAnotherTree` | KEEP + EXTEND — add independent group masks and brute-force oracle |
| `BVHTest.FilteredVisitorCanStopOrThrowWithoutChangingMembership` | KEEP + EXTEND — add independent group masks and brute-force oracle |
| `BVHTest.RandomizedSpatialAndCategoryMutationsMatchBruteForce` | KEEP + EXTEND — add independent group masks and brute-force oracle |
| `BVHTest.ObjectExposesLeafCategoryMasksByConstReference` | KEEP + EXTEND — add independent group masks and brute-force oracle |
| `BVHTest.InsertionSamplesCategorySourcesWithoutPriorRefresh` | KEEP + EXTEND — add independent group masks and brute-force oracle |
| `BVHTest.QueriesAndGeometryUpdatesUseCachedCategoryMasks` | KEEP + EXTEND — add independent group masks and brute-force oracle |
| `BVHTest.BranchPoolSupportsRepeatedGrowthShrinkAndReinsertion` | KEEP — retain observable contract |
| `BVHTest.LeafGeometryEditionRefreshesOnlyItsOwningTree` | KEEP — retain observable contract |
| `BVHTest.LeafGeometryEditionAfterTreeDestructionDoesNotSampleBounds` | KEEP — retain observable contract |
| `BVHTest.InvalidLeafGeometryEditionPreservesPreviousIndex` | KEEP — retain observable contract |
| `BVHTest.NestedReadOnlyQueriesAndEarlyExitPreserveTraversal` | KEEP — retain observable contract |
| `BVHTest.BranchStorageSurvivesGrowthRemovalAndReuse` | KEEP — retain observable contract |
| `BVHTest.RayTraversalPrunesCategoriesAndStopsAtVisitorRequest` | KEEP + EXTEND — add independent group masks and brute-force oracle |

### `tests/Graphics/Golden/collision/shape_cast_golden_test.cpp`

| Test | Proposed disposition |
| --- | --- |
| `ShapeCastGoldenTest.BoxWall` | REWRITE — use generated meshes and triangle-based expected values |
| `ShapeCastGoldenTest.SphereBox` | REWRITE — use generated meshes and triangle-based expected values |
| `ShapeCastGoldenTest.CapsuleSphere` | REWRITE — use generated meshes and triangle-based expected values |
| `ShapeCastGoldenTest.PrimitiveMesh` | REWRITE — use generated meshes and triangle-based expected values |
| `ShapeCastGoldenTest.ThinWall` | REWRITE — real engine scene, mesh-only fixtures and numerical assertions; regenerate visual baseline |
| `ShapeCastGoldenTest.InitialPenetration` | REWRITE — real engine scene, mesh-only fixtures and numerical assertions; regenerate visual baseline |
| `ShapeCastGoldenTest.AffineObstacle` | REWRITE — real engine scene, mesh-only fixtures and numerical assertions; regenerate visual baseline |
| `ShapeCastGoldenTest.MultipleObstacles` | REWRITE — real engine scene, mesh-only fixtures and numerical assertions; regenerate visual baseline |
| `ShapeCastGoldenTest.SimultaneousImpacts` | REWRITE — real engine scene, mesh-only fixtures and numerical assertions; regenerate visual baseline |
| `ShapeCastGoldenTest.UnobstructedMotion` | REWRITE — real engine scene, mesh-only fixtures and numerical assertions; regenerate visual baseline |
| `ShapeCastGoldenTest.Grazing` | REWRITE — real engine scene, mesh-only fixtures and numerical assertions; regenerate visual baseline |
| `ShapeCastGoldenTest.VoxelTerrainOpening` | REWRITE — real engine scene, mesh-only fixtures and numerical assertions; regenerate visual baseline |
| `ChunkColliderShapeCastGoldenTest.VoxelTerrainOpening` | REVIEW — preserve voxel scenario via the final mesh-based collider path |
| `ShapeCastGoldenTest.ArticulatedModel` | KEEP + EXTEND — composite child bounds, pivot, element identity and model pose |
| `ShapeCastGoldenTest.ConvexPenetration` | REWRITE — use generated meshes and triangle-based expected values |
| `ShapeCastGoldenTest.MeshMeshSweep` | REWRITE — real engine scene, mesh-only fixtures and numerical assertions; regenerate visual baseline |
| `ShapeCastGoldenTest.RotatedBoxPair` | REWRITE — use generated meshes and triangle-based expected values |
| `ShapeCastGoldenTest.CapsuleVoxelStairs` | REWRITE — use generated meshes and triangle-based expected values |
| `ChunkColliderShapeCastGoldenTest.CapsuleVoxelStairs` | REVIEW — preserve voxel scenario via the final mesh-based collider path |
| `ShapeCastGoldenTest.NarrowPassage` | REWRITE — real engine scene, mesh-only fixtures and numerical assertions; regenerate visual baseline |
| `ShapeCastGoldenTest.MinimumTranslationPreview` | REWRITE — real engine scene, mesh-only fixtures and numerical assertions; regenerate visual baseline |
| `ShapeCastGoldenTest.CompositeSource` | KEEP + EXTEND — composite child bounds, pivot, element identity and model pose |
| `ShapeCastGoldenTest.CustomMeshOpening` | REWRITE — real engine scene, mesh-only fixtures and numerical assertions; regenerate visual baseline |
| `ShapeCastGoldenTest.CapsuleEndCapGrazing` | REWRITE — use generated meshes and triangle-based expected values |
| `ShapeCastGoldenTest.MirroredScaledObstacle` | REWRITE — real engine scene, mesh-only fixtures and numerical assertions; regenerate visual baseline |
| `ShapeCastGoldenTest.DynamicArticulation` | KEEP + EXTEND — composite child bounds, pivot, element identity and model pose |
| `ShapeCastGoldenTest.MeshSeamCrossing` | REWRITE — real engine scene, mesh-only fixtures and numerical assertions; regenerate visual baseline |
| `ShapeCastGoldenTest.AngularBarImpact` | REWRITE — real engine scene, mesh-only fixtures and numerical assertions; regenerate visual baseline |
| `ShapeCastGoldenTest.AngularBarMiss` | REWRITE — real engine scene, mesh-only fixtures and numerical assertions; regenerate visual baseline |
| `ShapeCastGoldenTest.CombinedBarImpact` | REWRITE — real engine scene, mesh-only fixtures and numerical assertions; regenerate visual baseline |
| `ShapeCastGoldenTest.CombinedBarMiss` | REWRITE — real engine scene, mesh-only fixtures and numerical assertions; regenerate visual baseline |
| `ShapeCastGoldenTest.CombinedBarRequiresBothMotions` | REWRITE — real engine scene, mesh-only fixtures and numerical assertions; regenerate visual baseline |
| `ShapeCastGoldenTest.CombinedBarObliqueAxisImpact` | REWRITE — real engine scene, mesh-only fixtures and numerical assertions; regenerate visual baseline |
| `ShapeCastGoldenTest.AngularSphereOffsetPivot` | REWRITE — use generated meshes and triangle-based expected values |
| `ShapeCastGoldenTest.AngularSphereFullRevolution` | REWRITE — use generated meshes and triangle-based expected values |
| `ShapeCastGoldenTest.CombinedHelicalSphereImpact` | REWRITE — use generated meshes and triangle-based expected values |
| `ShapeCastGoldenTest.CombinedHelicalSphereMiss` | REWRITE — use generated meshes and triangle-based expected values |
| `ShapeCastGoldenTest.CombinedHelicalSphereMultipleObstacles` | REWRITE — use generated meshes and triangle-based expected values |
| `ShapeCastGoldenTest.CombinedCapsuleEndImpact` | REWRITE — use generated meshes and triangle-based expected values |
| `ShapeCastGoldenTest.CombinedCapsuleClearance` | REWRITE — use generated meshes and triangle-based expected values |
| `ShapeCastGoldenTest.FixedSourceProgressiveTranslation` | REWRITE — real engine scene, mesh-only fixtures and numerical assertions; regenerate visual baseline |

### `tests/Core/Unit/collision/shape_cast_test.cpp`

| Test | Proposed disposition |
| --- | --- |
| `ShapeCastTest.AnalyticSphereSphereTimeAndWitness` | REWRITE — use generated meshes and triangle-based expected values |
| `ShapeCastTest.InitialContactAndZeroMotion` | KEEP — retain observable contract |
| `ShapeCastTest.AllPrimitivePairsCrossThinObstacle` | REPLACE — diverse mesh pairs, concave/convex and triangle-level cases |
| `ShapeCastTest.GrazingThinWallRegression` | KEEP — retain observable contract |
| `ShapeCastTest.ConvexPenetrationDepthAndWitness` | REWRITE — use generated meshes and triangle-based expected values |
| `ShapeCastTest.SphereInsideBoxHasSeparationGeometry` | REWRITE — use generated meshes and triangle-based expected values |
| `ShapeCastTest.ShearedBoxPenetration` | REWRITE — use generated meshes and triangle-based expected values |
| `ShapeCastTest.PenetrationAcrossScales` | REWRITE — use generated meshes and triangle-based expected values |
| `ShapeCastTest.DegeneratePointAndPlane` | REWRITE — use generated meshes and triangle-based expected values |
| `ShapeCastTest.EngineQueriesDoNotChangeContactState` | REVIEW — preserve applicable lifecycle/geometry guarantee; contact-event policy and numerical oracle require explicit contract |
| `ShapeCastTest.SphereBoxCrossSectionsAndReverseWitnesses` | REWRITE — use generated meshes and triangle-based expected values |
| `ShapeCastTest.EndpointContactAndMotionAway` | KEEP — retain observable contract |
| `ShapeCastTest.NonuniformReflectedSphereUsesAffineGeometry` | REWRITE — use generated meshes and triangle-based expected values |
| `ShapeCastTest.RejectsInvalidGeometryTransformAndMotion` | KEEP — retain observable contract |

### `tests/Core/Unit/collision/raycast_test.cpp`

| Test | Proposed disposition |
| --- | --- |
| `RaycastTest.FindsExactPrimitiveHitsInDistanceOrder` | REWRITE — use generated meshes and triangle-based expected values |
| `RaycastTest.RejectsMeshBoundsFalsePositiveAndUsesNearestTriangle` | KEEP — retain observable contract |
| `RaycastTest.CameraPixelPicksNearestObject` | KEEP — retain observable contract |
| `RaycastTest.ReportsModelElementIdentityAndIgnoresInactiveCollider` | KEEP — retain observable contract |
| `RaycastTest.InsideSphereReturnsForwardSurface` | REWRITE — use generated meshes and triangle-based expected values |

### `tests/Core/Unit/collision/primitive_collider_test.cpp`

| Test | Proposed disposition |
| --- | --- |
| `PrimitiveColliderTest.DetachedDefaultsAndShapeEditions` | REPLACE — validate generator inputs, mesh binding and unchanged state |
| `PrimitiveColliderTest.InvalidLocalGeometryPreservesStateAndDoesNotNotify` | REPLACE — validate generator inputs, mesh binding and unchanged state |
| `PrimitiveColliderTest.RotationTranslationAndSignedNonUniformScale` | REWRITE — generated mesh, transformed bounds and lifecycle |
| `PrimitiveColliderTest.HierarchicalShearUsesFullAffineTransform` | REWRITE — generated mesh, transformed bounds and lifecycle |
| `PrimitiveColliderTest.EngineQueriesTrackShapeAndTransformEditions` | REWRITE — generated mesh, transformed bounds and lifecycle |
| `PrimitiveColliderTest.InvalidWorldBoundsDetachAndRecover` | REWRITE — generated mesh, transformed bounds and lifecycle |

### `tests/Core/Unit/collision/mesh_contact_test.cpp`

| Test | Proposed disposition |
| --- | --- |
| `MeshContactTest.PrimitivePairsDirectAndHierarchical` | REPLACE — diverse mesh pairs, concave/convex and triangle-level cases |
| `ChunkColliderTest.PrimitivePairsDirectAndHierarchical` | REPLACE — diverse mesh pairs, concave/convex and triangle-level cases |
| `MeshContactTest.CoplanarMeshPairsReciprocalEventsAndReplacement` | REVIEW — preserve applicable lifecycle/geometry guarantee; contact-event policy and numerical oracle require explicit contract |
| `ChunkColliderTest.CoplanarMeshPairsReciprocalEventsAndReplacement` | REVIEW — preserve applicable lifecycle/geometry guarantee; contact-event policy and numerical oracle require explicit contract |
| `MeshContactTest.ModelElementAcceptsGeometryMeshDirectly` | KEEP — retain observable contract |
| `MeshContactTest.TransparentVoxelGeometryCanBePhysicallySolid` | KEEP — retain observable contract |
| `MeshContactTest.LocalDegenerateTriangleDoesNotCreateAnExactContact` | KEEP — retain observable contract |
| `MeshContactTest.ColliderBuildsAccelerationFromMesh` | REVIEW — preserve internal acceleration guarantee without exposing MeshBVH in ordinary API |
| `MeshContactTest.PersistentTriangleHintIsRevalidatedAcrossReciprocalMotionAndRebind` | REVIEW — preserve applicable lifecycle/geometry guarantee; contact-event policy and numerical oracle require explicit contract |
| `MeshContactTest.EarlierAABBCallbackMaySubscribeToLaterContactEvent` | REVIEW — preserve applicable lifecycle/geometry guarantee; contact-event policy and numerical oracle require explicit contract |

### `tests/Core/Unit/geometry/geometric_mesh_test.cpp`

| Test | Proposed disposition |
| --- | --- |
| `GeometryMeshTest.FromGenericVerticesPreservesWindingIndicesAndSharedVertices` | KEEP — retain observable contract |
| `GeometryMeshTest.RejectsIncompleteTrianglesInvalidIndicesAndNonFiniteCoordinates` | KEEP — retain observable contract |
| `GeometryMeshTest.EmptyMeshIsAllowedAndCopiesKeepImmutableContentAlive` | KEEP — retain observable contract |
| `GeometryMeshTest.BoundsUseSharedAxisAlignedBox` | REWRITE — use generated meshes and triangle-based expected values |
| `GeometryMeshTest.BuilderRejectsNonFiniteUnreferencedVertices` | KEEP — retain observable contract |

### `tests/Graphics/Golden/collision/raycast_golden_test.cpp`

| Test | Proposed disposition |
| --- | --- |
| `RaycastGoldenTest.PrimitiveSweepAndOcclusion` | REWRITE — use generated meshes and triangle-based expected values |
| `RaycastGoldenTest.MeshGapRejectsBoundsOnlyHits` | REWRITE — real engine scene, mesh-only fixtures and numerical assertions; regenerate visual baseline |
| `RaycastGoldenTest.PerspectivePickingFromSecondCamera` | REWRITE — real engine scene, mesh-only fixtures and numerical assertions; regenerate visual baseline |
| `RaycastGoldenTest.OrthographicPickingFromSecondCamera` | REWRITE — real engine scene, mesh-only fixtures and numerical assertions; regenerate visual baseline |
| `ChunkColliderRaycastGoldenTest.VoxelOpeningAndBackground` | REVIEW — preserve voxel scenario via the final mesh-based collider path |

### `tests/Graphics/Golden/collision/collider_golden_test.cpp`

| Test | Proposed disposition |
| --- | --- |
| `ColliderGoldenTest.BroadPhaseAnimation` | REWRITE — real engine scene, mesh-only fixtures and numerical assertions; regenerate visual baseline |
| `ColliderArticulationGoldenTest.EntityRotationMovesLongBoxAwayFromSphere` | REWRITE — use generated meshes and triangle-based expected values |
| `ColliderArticulationGoldenTest.ArticulatedHandReachesWall` | KEEP + EXTEND — composite child bounds, pivot, element identity and model pose |
| `ColliderArticulationGoldenTest.SequentialHandContactWithStationaryFirstModel` | REVIEW — preserve applicable lifecycle/geometry guarantee; contact-event policy and numerical oracle require explicit contract |
| `ColliderMeshGoldenTest.ConcaveOpeningAndTriangleSeam` | REWRITE — real engine scene, mesh-only fixtures and numerical assertions; regenerate visual baseline |

## Missing coverage to add

1. Factories: rectangular box dimensions and center; sphere/capsule multiple resolutions; no degenerate poles; capsule zero segment, invalid radius/resolution, positive finite inputs; winding and manifold edge incidence; triangle count and actual radial error.
2. Groups: 128-bit capacity, independent registries if named groups are used, multi-bit any-match, absent/empty, combined layer/tag/group, same-leaf semantics, edits propagated before queries without sampling geometry, multi-collider same entity, removal and randomized mutations.
3. Composite: empty/add/remove/rebind, all-negative bounds, disjoint children and gaps, moving a child within/outside previous union, shrinking extreme child, parent transform, repeated shared mesh, stable element identification and no extra world leaves; verify mesh acceleration reuse.
4. Model: bind/unbind/rebind, nested elements, missing/empty meshes, several meshes per node, independently animated instances, root and descendants, precise picking, two or more differently grouped colliders on same entity; Physics is opt-in; interaction groups are application-defined.
5. Queries: simple/composite in both orders, child broad-phase false positives, first chronological impact independent of storage order, nearest hit, equal-time hits with defined tie policy, rotations about composite pivot and conservative swept bounds, combined translation/rotation, nonuniform scale/reflection, contact/penetration semantics for open and closed meshes.
6. Test organization: Mesh, BVH, Colliders, Intersection, Raycasting, ShapeCasting, Performance; preserve existing Core/Graphics and Fast/Integration/MemorySafety/Stress/Golden/Benchmark labels and CI partition behavior. Audit CMake explicit suite lists and instrumentation executable after renames.
7. Run full Core and Graphics suites, memory safety, deterministic stress, benchmark and regenerate/review golden GIFs after migration. Do not mark the migration complete without successful compilation and results.

## Outstanding audit

This inventory covers 182 TEST/TEST_F/TEST_P declarations across 11 retrieved files. Other integration, angular casting, physics, memory instrumentation, performance, voxel and golden files registered in CMake still require source discovery and per-case review. Parameterized declarations are not counts of instantiated tests. No tests have been executed or rewritten by this inventory.

## Second pass — body-level review and golden regeneration gate

Reviewed the bodies of `shape_cast_golden_test.cpp`, `shape_cast_test.cpp` and `primitive_collider_test.cpp` on the mesh-only branch. Decisions below are a review record, not evidence that migration or test execution has finished.

| Existing cases | Disposition and replacement coverage |
| --- | --- |
| Golden `BoxWall`, `SphereBox`, `CapsuleSphere`, `PrimitiveMesh` | Consolidate basic straight-line impact visuals into one representative generated-mesh case. The four fixtures call the same sweep helper with different old geometry types; retain mesh diversity and reciprocal impact in numerical tests, not four independent GIFs. |
| Golden `AngularBarImpact`, `AngularBarMiss`, `CombinedBarImpact`, `CombinedBarMiss`, `CombinedBarRequiresBothMotions` | Keep distinct rotation hit/miss and a combined-motion case that demonstrably requires both motions. The small added translation in CombinedBarImpact does not independently demonstrate that property; consolidate its GIF after numerical coverage is confirmed. CombinedBarMiss may be a numerical-only regression, unless visual diagnostics demonstrate unique value. |
| Golden `VoxelTerrainOpening` and `ChunkColliderShapeCastGoldenTest.VoxelTerrainOpening`; similarly both `CapsuleVoxelStairs` cases | The paired test bodies differ only in the selected collider implementation. Keep both numerical integration paths if both production adapters remain; produce one representative GIF per scene unless their rendering or spatial behavior intentionally differs. |
| Golden `ConvexPenetration`, `MinimumTranslationPreview` | Both sweep static overlapping boxes and assert analytic depth. Do not regenerate until the mesh contact/depth contract is established. Retain a numerical overlap/contact classification test; only retain a separation preview if the final API actually guarantees separation geometry. |
| Golden `CapsuleEndCapGrazing`, `MirroredScaledObstacle`, `Grazing` | Remove exact analytic radius/square-root oracles; replace with explicit triangulated fixtures. Preserve grazing, reflection and non-uniform scale as separate numerical behaviors; a second GIF is warranted only for a distinct visual failure mode. |
| Golden `ThinWall`, `CustomMeshOpening`, `MeshSeamCrossing`, `CompositeSource`, `DynamicArticulation`, `CombinedBarRequiresBothMotions` | Prioritize these distinct mesh/CCD/composite regressions: tunneling, AABB false positive, seams, child hit ordering, animated bounds and combined pivot motion. Verify expected triangle-based hit/miss and time before recording. |
| Unit `AnalyticSphereSphereTimeAndWitness`, `SphereBoxCrossSectionsAndReverseWitnesses`, `AllPrimitivePairsCrossThinObstacle` | Replace the old analytic oracles and dispatch matrix with parameterized mesh cases: planar faces with exact times, curved triangulations at different resolutions, triangle-edge/corner grazing, concave openings, reciprocal motion and thin obstacles. Do not drop the witness, symmetry or tunneling checks just because the old primitive APIs disappear. |
| Unit `DegeneratePointAndPlane` | Replace the zero-radius sphere/zero-thickness box fixtures with explicit triangle-plane and degenerate-input cases consistent with the final mesh validation contract; do not preserve unsupported analytic point primitives. |
| Unit `PrimitiveColliderTest.DetachedDefaultsAndShapeEditions`, `InvalidLocalGeometryPreservesStateAndDoesNotNotify` | Remove assertions about old primitive setters/default constructors. Cover dimensions, radius and resolution in generator tests; keep mesh rebind/no-op and failed-edit notification guarantees in collider tests as applicable. |
| Remaining four `PrimitiveColliderTest` cases | Preserve affine bounds, hierarchical shear, index refresh and invalid-world-bounds recovery. Consolidate repeated primitive-specific assertions into mesh fixtures with independent bounds oracles. |

### Required order

1. Remove legacy analytic production types and branches; do not retain a compatibility dispatch path in the engine.
2. Review every remaining collision test body and its assertions against the final mesh-only API. Record keep/rewrite/merge/remove with the replacement test name where applicable. Review CMake registrations and golden asset references as well.
3. Implement the replacement numerical and integration coverage, then remove obsolete tests/assets only when no unique guarantee is lost. Keep precision, lifecycle, filter, composite and animation coverage; use real engine services for integration.
4. Compile and run non-golden suites first. Review the reduced golden scenario manifest and its independent numerical assertions. Only then regenerate the retained/new GIFs and compare the visual results. Do not regenerate old baselines simply to make a failing CI pass.

This pass does not authorize changes to physics response or contact-event semantics, and does not constitute successful compilation or removal of legacy production code.

## Production removal — 7 December 2026

The public analytic primitive collider headers and implementations and the closed
collision geometry variant have been removed from the candidate. All engine
queries, contact collection, model geometry and preview rendering now accept
triangle meshes. The previous triangle-pair intersection, continuous SAT
translation and conservative angular advancement paths remain. The analytic
sphere, box and capsule branches, primitive support functions and EPA depth
implementation have been removed.

Fixtures were migrated to real MeshCollider components, including legacy
benchmarks and graphics fixtures. The remaining test-only Box/Sphere/Capsule
descriptors are independent dimensions or mesh-construction inputs; they do not
participate in runtime dispatch. The concurrent exhaustive triangle raycast oracle
is preserved.

Obsolete solid depth / EPA assertions were removed from the shape-cast unit
properties, contact math, penetration integration and graphical minimum
translation/penetration correction campaigns. Their replacements assert
surface-only intersection, containment without intersection, no invented depth,
mesh binding, affine bounds, and first surface impact. The earlier audit still
applies: precision, symmetry, witness, randomized triangle cases, degenerate
geometry, physics movement, performance and golden scenarios require further
body-level review and execution. Removal of a test is not evidence that the
replacement covers all of its applicable guarantees.

The existing PhysicsSystem3D, PenetrationSolver public helper and contact
channels are retained pending a separate scope decision. Without solid depth,
automatic volumetric correction is not available for mesh surfaces. Existing
movement/slide tests and golden tests remain visible; failures are not suppressed.
The old special capsule blocking sweep has been removed; generic mesh movement
response requires validation. Do not merge until the remaining numerical tests,
CI and reviewed golden baselines are complete.

## Physical and interactive meshes

Opt colliders into physics with `collider.setGroupMask(PhysicsComponent3D::PhysicsMask)`.
The named `Physics` group is mandatory for physical movement and correction;
static obstacles need the group, but not a PhysicsComponent3D. A collider with
an empty group mask does not participate in physical response. Other queries
and contact notifications retain their independent filters. Use the raycast
filter's `groups` field for picking. Group masks use the independent 128-bit
collider group registry and may combine Physics with other groups.

Put an animated character's approximate movement mesh on a separate
`MeshCollider`. Bind the animated instance to a `Model3DCollider` for element
picking. Color-mesh and voxel elements supply their rendered triangle positions
to the model collider. Simulation elements can declare their meshes explicitly.
Element poses affect the detailed collider independently of the movement mesh.

The physics system now corrects intersecting triangle surfaces through cached
mesh BVHs. It batches triangle exit intervals along one escape axis, publishes
the resulting body translations, and rechecks edited contacts. It splits a
correction between two movable bodies and applies the full correction against
a fixed collider. Surface queries and contact notifications retain their binary
surface semantics. This correction policy does not infer a solid volume or a
general minimum translation.

## Front-face picking and physics subscriptions

Raycasts use world-space triangle winding: only a negative normal/direction dot
product is accepted. Parallel, coplanar and back-face rays are misses. A
reflected transform reverses winding. Surface intersection and shape-cast
semantics are unchanged. Physics subscribes to contact events only for group
members; group editions update subscriptions and seed existing contacts.
Collider and Blueprint APIs accept Geometry::Mesh; MeshBVH is not exposed by
those interfaces or the umbrella header. Explicit internal acceleration tests
retain access to the implementation.

## API consistency

Use `Collider::Filter` for queries and contact filters. Named membership can
be edited with setGroups/addGroup/removeGroup/hasGroup or setGroupMask. An
empty membership is distinct from an absent query filter. ChunkCollider binds
only Geometry::Mesh, like MeshCollider. PhysicsComponent3D has no redundant
single-value collision mode. A Model3DCollider automatically unbinds when the
borrowed model is destroyed; explicit unbind is also available. Model moves
still require a stable binding address. Surface crossings emit OnContact;
legacy volume penetration notifications are not emitted by mesh-only geometry.

## v0.1.6 architecture review follow-up

The redundant ChunkCollider implementation has been removed. Voxel terrain now uses MeshCollider with the same supplied geometry. Historical test and golden scenario identifiers containing ChunkCollider are retained to preserve regression coverage and reference assets; they no longer identify a distinct production collider type.
