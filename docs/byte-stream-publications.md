# Binary publications in Sparkle

`spk::ByteStream` is the shared, immutable representation of binary data. Producers own their domain data; networking, serialization and GPU resources consume publications.

## Construction and ownership

- The default writer is empty and allocates nothing.
- A capacity constructor or `reserve` acquires an allocation immediately from a capacity bucket. Logical size is independent of capacity.
- Growth acquires a larger fixed-capacity allocation, copies the existing logical bytes and releases the previous allocation. The old allocation returns to its own bucket immediately.
- `resize` preserves the prefix and initializes newly accessible bytes to zero by default. Explicit uninitialized growth requires the producer to write every newly accessible byte before publication.
- `append` adds raw bytes; `edit` writes within existing bounds and cannot grow the stream. Serialization operators remain available.
- `build() &&` transfers ownership without copying the payload and consumes the writer.
- Copies of a published stream and independent readers share its allocation. The allocation returns to its capacity bucket when the final owner is destroyed.
- A writer can copy an existing stream using the const-reference constructor or `load`. The rvalue constructor consumes the stream and recovers its allocation when no other owner exists; otherwise it duplicates the bytes.

A span is non-owning. Writers must not use a previously obtained writable span after a growth operation, ownership transfer or publication.

## Meshes and rendering

Mesh builders construct vertex and index streams independently. Mesh copies share the same published data. GPU resource states own copies of the relevant streams, not pointers to external CPU handles. Binding a new publication increments the existing GPU resource generation; native OpenGL instances synchronize independently.

Mesh builders are compiled into `sparkle::core` and know only the C++ vertex type and indices. They require neither Graphics nor an OpenGL context. A server may build and publish a mesh on a worker thread and transfer the resulting value to another thread. Shader attribute descriptions belong exclusively to Graphics: `VertexLayout` defines the attribute locations, types and stride, while `MeshBuffer` groups the vertex buffer, index buffer and vertex array.

```cpp
// Core: no graphics context required.
spk::TextureMesh3D::Builder builder;
// Add vertices and indices.
auto mesh = std::move(builder).build();

// Graphics: configure and bind each resource individually.
spk::MeshBuffer layout(spk::MeshVertexLayout::texture3D());
layout.vertexBuffer().bind(mesh.vertexBuffer());
layout.indexBuffer().bind(mesh.indexBuffer());
layout.activate(context);
```

Each GPU buffer retains its own ByteStream until it is rebound, unbound, or its last GPU resource state owner is destroyed. No global mesh layout cache or mesh destruction subscription is required. `MeshBuffer` is shallow-copyable: its vertex buffer, index buffer and vertex array share their respective GPU resource states. Voxel renderers store their opaque and translucent layouts by value (optionally absent). DrawVoxelCommand accepts an explicit layout by const reference and shallow-copies it internally. An overload without a layout builds its own. No pointer or allocation policy is required from the caller. Replacing geometry creates new resource states so earlier commands still draw their original publications. A shallow copy is not an independent mutable snapshot: rebinding one alias changes the resource state seen by the others. Do not mutate a shared resource concurrently with rendering. The shadow batch retains its own layout and rebinds the two streams only when repacked. The mesh identifier remains a CPU identity used for shadow batching.

Native OpenGL allocations are managed by the existing GPU resource lifecycle on each context; no CPU builder creates or deletes a native resource. The pool recovers CPU allocations only after all mesh, reader and graphics owners have released their streams.

The stream does not track GPU upload state, application-level versions, shader types or layout. Producers handle native layouts and padding. Native typed views must satisfy the alignment, object representation and lifetime requirements of their type.

## Pooling and growth

CapacityPool is shared by the stream storage allocations, regardless of the producer. Fixed-capacity allocations never change their bucket. A writer that grows changes the allocation it owns: for example, an allocation from the 128-byte bucket is returned on growth into the 256-byte bucket. The final publication subsequently releases the 256-byte allocation.

This avoids allocating a new block on every growth when the appropriate bucket already contains a free allocation. It does not eliminate the cost of copying existing data during growth or explicit duplication.
