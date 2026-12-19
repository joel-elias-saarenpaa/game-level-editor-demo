#include "physics/physics.hpp"
#include "core/debug.hpp"
#include "core/memory.hpp"
#include "renderer/renderer_types.hpp"
#include "renderer/vulkan.hpp"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <Jolt/Jolt.h>

// #include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>

#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayerInterfaceTable.h>
#include <Jolt/Physics/Collision/BroadPhase/ObjectVsBroadPhaseLayerFilterTable.h>
#include <Jolt/Physics/Collision/ObjectLayerPairFilterTable.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Renderer/DebugRenderer.h>

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>

#include <algorithm>
#include <atomic>
#include <cstdint> // for uintptr_t
#include <cstdlib>
#include <cstring> // for memset
#include <thread>

using namespace JPH;

class DebugTriangleBatch final : public RefTargetVirtual {
public:
  JPH_OVERRIDE_NEW_DELETE
  std::vector<DebugLineVertex> mVertices;
  std::vector<uint32_t>        mIndices;

  void AddRef() override {
    ++mRefCount;
  }
  void Release() override {
    if (--mRefCount == 0)
      delete this;
  }

private:
  std::atomic<uint32> mRefCount{0};
};

class PhysicsDebugRenderer final : public DebugRenderer {
public:
  PhysicsDebugRenderer() {
    Initialize();
  }

  // We'll store primitives here, to be flushed later
  std::unordered_map<const Geometry*, DebugTriangleBatch*> mBatchMap;
  std::vector<DebugLineVertex>                             mLines;
  std::vector<DebugTriangleVertex>                         mTriangles;

  // Text entries can be stored as strings for later processing

  // --- Batch creation ---
  // For simplicity, we'll ignore DrawGeometry by returning a dummy batch.
  // If you want solid shapes, you'll need to implement real batch handling.
  class DummyBatch final : public RefTargetVirtual {
  public:
    JPH_OVERRIDE_NEW_DELETE
    void AddRef() override {
      ++mRefCount;
    }
    void Release() override {
      if (--mRefCount == 0)
        delete this;
    }

  private:
    std::atomic<uint32> mRefCount = 0;
  };

  Batch CreateTriangleBatch(const Triangle* inTriangles,
                            int             inTriangleCount) override {
    DebugTriangleBatch* batch = new DebugTriangleBatch();
    batch->mVertices.reserve(inTriangleCount * 3);
    batch->mIndices.reserve(inTriangleCount * 3);

    for (int i = 0; i < inTriangleCount; ++i) {
      const Triangle& t    = inTriangles[i];
      uint32_t        base = (uint32_t)batch->mVertices.size();

      // Convert each vertex (position + color) - color can be white for now,
      // or you can extract from material if needed.
      for (int j = 0; j < 3; ++j) {
        DebugLineVertex v;
        v.x     = t.mV[j].mPosition.x;
        v.y     = t.mV[j].mPosition.y;
        v.z     = t.mV[j].mPosition.z;
        v.color = 0xFFFFFFFF; // white
        batch->mVertices.push_back(v);
        batch->mIndices.push_back(base + j);
      }
    }
    return batch;
  }

  Batch CreateTriangleBatch(const Vertex* inVertices,
                            int           inVertexCount,
                            const uint32* inIndices,
                            int           inIndexCount) override {
    DebugTriangleBatch* batch = new DebugTriangleBatch();
    batch->mVertices.reserve(inVertexCount);
    batch->mIndices.assign(inIndices, inIndices + inIndexCount);

    for (int i = 0; i < inVertexCount; ++i) {
      DebugLineVertex v;
      v.x     = inVertices[i].mPosition.x;
      v.y     = inVertices[i].mPosition.y;
      v.z     = inVertices[i].mPosition.z;
      v.color = 0xFFFFFFFF; // white, or use inVertices[i].mColor if available
      batch->mVertices.push_back(v);
    }
    return batch;
  }

  // --- Primitive drawing ---
  void DrawLine(RVec3Arg inFrom, RVec3Arg inTo, ColorArg inColor) override {
    DebugLineVertex v1, v2;
    v1.x     = inFrom.GetX();
    v1.y     = inFrom.GetY();
    v1.z     = inFrom.GetZ();
    v1.color = inColor.GetUInt32(); // Jolt's ColorArg is a uint32
    v2.x     = inTo.GetX();
    v2.y     = inTo.GetY();
    v2.z     = inTo.GetZ();
    v2.color = inColor.GetUInt32();
    mLines.push_back(v1);
    mLines.push_back(v2);
  }

  void DrawTriangle(RVec3Arg    inV1,
                    RVec3Arg    inV2,
                    RVec3Arg    inV3,
                    ColorArg    inColor,
                    ECastShadow inCastShadow = ECastShadow::Off) override {
    // For wireframe, we can draw the triangle as three lines.
    // If you want filled triangles, append to mTriangles instead.
    // DrawLine(inV1, inV2, inColor);
    // DrawLine(inV2, inV3, inColor);
    // DrawLine(inV3, inV1, inColor);

    DebugTriangleVertex v1, v2, v3;
    v1.x     = inV1.GetX();
    v1.y     = inV1.GetY();
    v1.z     = inV1.GetZ();
    v1.color = inColor.GetUInt32();
    v2.x     = inV2.GetX();
    v2.y     = inV2.GetY();
    v2.z     = inV2.GetZ();
    v2.color = inColor.GetUInt32();
    v3.x     = inV3.GetX();
    v3.y     = inV3.GetY();
    v3.z     = inV3.GetZ();
    v3.color = inColor.GetUInt32();

    mTriangles.push_back(v1);
    mTriangles.push_back(v2);
    mTriangles.push_back(v3);
  }

  void DrawText3D(RVec3Arg           inPosition,
                  const string_view& inString,
                  ColorArg           inColor,
                  float              inHeight) override {
    // Optional: store text for later rendering (e.g., as screen-space labels)
    // For now, we ignore.
  }

  void DrawGeometry(const Mat44&       inModelMatrix,
                    const AABox&       inWorldSpaceBounds,
                    float              inLODScaleSq,
                    ColorArg           inModelColor,
                    const GeometryRef& inGeometry,
                    ECullMode          inCullMode,
                    ECastShadow        inCastShadow,
                    EDrawMode          inDrawMode) override {

    // 1. Validate that the geometry exists and has at least one Level of Detail
    if (inGeometry == nullptr || inGeometry->mLODs.empty()) {
      return;
    }

    // 2. Select the highest detail LOD (LOD 0) for debug rendering
    const auto& lod = inGeometry->mLODs[0];

    // Extract the batch you created in CreateTriangleBatch
    const DebugTriangleBatch* batch =
        static_cast<const DebugTriangleBatch*>(lod.mTriangleBatch.GetPtr());
    if (!batch) {
      return;
    }

    uint32_t color      = inModelColor.GetUInt32();
    size_t   indexCount = batch->mIndices.size();

    // 3. Process Solid geometry
    if (inDrawMode == EDrawMode::Solid) {
      for (size_t i = 0; i < indexCount; i += 3) {
        uint32_t i0 = batch->mIndices[i];
        uint32_t i1 = batch->mIndices[i + 1];
        uint32_t i2 = batch->mIndices[i + 2];

        // Reconstruct local-space vertices
        Vec3 v0(batch->mVertices[i0].x, batch->mVertices[i0].y,
                batch->mVertices[i0].z);
        Vec3 v1(batch->mVertices[i1].x, batch->mVertices[i1].y,
                batch->mVertices[i1].z);
        Vec3 v2(batch->mVertices[i2].x, batch->mVertices[i2].y,
                batch->mVertices[i2].z);

        // Transform into world space using the Model Matrix
        Vec3 p0 = inModelMatrix * v0;
        Vec3 p1 = inModelMatrix * v1;
        Vec3 p2 = inModelMatrix * v2;

        // Populate your Vulkan Triangle Vertices
        DebugTriangleVertex t0, t1, t2;
        t0.x     = p0.GetX();
        t0.y     = p0.GetY();
        t0.z     = p0.GetZ();
        t0.color = color;
        t1.x     = p1.GetX();
        t1.y     = p1.GetY();
        t1.z     = p1.GetZ();
        t1.color = color;
        t2.x     = p2.GetX();
        t2.y     = p2.GetY();
        t2.z     = p2.GetZ();
        t2.color = color;

        mTriangles.push_back(t0);
        mTriangles.push_back(t1);
        mTriangles.push_back(t2);
      }
    }
    // 4. Process Wireframe geometry
    else if (inDrawMode == EDrawMode::Wireframe) {
      for (size_t i = 0; i < indexCount; i += 3) {
        uint32_t i0 = batch->mIndices[i];
        uint32_t i1 = batch->mIndices[i + 1];
        uint32_t i2 = batch->mIndices[i + 2];

        Vec3 v0(batch->mVertices[i0].x, batch->mVertices[i0].y,
                batch->mVertices[i0].z);
        Vec3 v1(batch->mVertices[i1].x, batch->mVertices[i1].y,
                batch->mVertices[i1].z);
        Vec3 v2(batch->mVertices[i2].x, batch->mVertices[i2].y,
                batch->mVertices[i2].z);

        // Transform into world space
        Vec3 p0 = inModelMatrix * v0;
        Vec3 p1 = inModelMatrix * v1;
        Vec3 p2 = inModelMatrix * v2;

        // Dispatch to your existing DrawLine logic
        DrawLine(p0, p1, inModelColor);
        DrawLine(p1, p2, inModelColor);
        DrawLine(p2, p0, inModelColor);
      }
    }
  }

  void Flush(RenderResources* resources) {
    uint32_t                frame_idx = vk_get_frame_idx();
    RenderResources::Frame* frame     = &resources->frames[frame_idx];

    // Upload lines
    if (!mLines.empty()) {
      // LOG_INF("mLines.size(): %llu", mLines.size());

      uint32_t size = (uint32_t)(mLines.size() * sizeof(DebugLineVertex));
      vk_update_buffer(&frame->debug.line_vertex_buffer, mLines.data(), size,
                       0);
      frame->debug.num_line_vertices = (uint32_t)mLines.size();
    } else {
      frame->debug.num_line_vertices = 0;
    }

    // Upload triangles if you have them (you may not)
    if (!mTriangles.empty()) {
      // LOG_INF("mTriangles.size(): %llu", mTriangles.size());

      uint32_t size =
          (uint32_t)(mTriangles.size() * sizeof(DebugTriangleVertex));
      vk_update_buffer(&frame->debug.triangle_vertex_buffer, mTriangles.data(),
                       size, 0);
      frame->debug.num_triangle_vertices = (uint32_t)mTriangles.size();
    } else {
      frame->debug.num_triangle_vertices = 0;
    }

    // Clear for next frame
    mLines.clear();
    mTriangles.clear();
  }
};

class ArenaTempAllocator final : public JPH::TempAllocator {
public:
  ArenaTempAllocator(FreeListArena* arena, size_t size)
      : mArena(arena), mSize(size) {
    // Allocate a contiguous block from your custom arena,
    // ensuring it respects Jolt's vector alignment requirements.
    mBuffer = static_cast<char*>(
        freelist_arena_alloc(mArena, mSize, JPH_RVECTOR_ALIGNMENT));
    mFreePtr = mBuffer;
    mEndPtr  = mBuffer + mSize;
  }

  ~ArenaTempAllocator() override {
    if (mBuffer && mArena) {
      freelist_arena_free(mArena, mBuffer);
    }
  }

  void* Allocate(JPH::uint inSize) override {
    if (inSize == 0)
      return nullptr;

    // Align up the requested size to JPH_RVECTOR_ALIGNMENT (typically 16 bytes)
    JPH::uint alignedSize =
        (inSize + JPH_RVECTOR_ALIGNMENT - 1) & ~(JPH_RVECTOR_ALIGNMENT - 1);

    char* newFreePtr = mFreePtr + alignedSize;
    if (newFreePtr > mEndPtr) {
      JPH_ASSERT(false, "CustomTempAllocator out of memory!");
      return nullptr;
    }

    void* address = mFreePtr;
    mFreePtr      = newFreePtr;
    return address;
  }

  void Free(void* inAddress, JPH::uint inSize) override {
    if (inSize == 0)
      return;

    JPH::uint alignedSize =
        (inSize + JPH_RVECTOR_ALIGNMENT - 1) & ~(JPH_RVECTOR_ALIGNMENT - 1);

    // Verify stack order constraint
    mFreePtr -= alignedSize;
    JPH_ASSERT(mFreePtr == inAddress,
               "CustomTempAllocator free order violation!");
  }

  void Reset() {
    mFreePtr = mBuffer;
  }

private:
  FreeListArena* mArena   = nullptr;
  char*          mBuffer  = nullptr;
  char*          mEndPtr  = nullptr;
  char*          mFreePtr = nullptr;
  size_t         mSize    = 0;
};

namespace Layers {
constexpr ObjectLayer NON_MOVING = 0;
constexpr ObjectLayer MOVING     = 1;
constexpr uint        NUM_LAYERS = 2;
} // namespace Layers

namespace BroadPhaseLayers {
constexpr BroadPhaseLayer NON_MOVING(0);
constexpr BroadPhaseLayer MOVING(1);
constexpr uint            NUM_LAYERS = 2;
} // namespace BroadPhaseLayers

class ObjectLayerPairFilterImpl : public ObjectLayerPairFilter {
public:
  virtual bool ShouldCollide(ObjectLayer inObject1,
                             ObjectLayer inObject2) const override {
    switch (inObject1) {
    case Layers::NON_MOVING:
      return inObject2 ==
             Layers::MOVING; // Non moving only collides with moving
    case Layers::MOVING:
      return true; // Moving collides with everything
    default:
      JPH_ASSERT(false);
      return false;
    }
  }
};

class BPLayerInterfaceImpl final : public BroadPhaseLayerInterface {
public:
  BPLayerInterfaceImpl() {
    // Create a mapping table from object to broad phase layer
    mObjectToBroadPhase[Layers::NON_MOVING] = BroadPhaseLayers::NON_MOVING;
    mObjectToBroadPhase[Layers::MOVING]     = BroadPhaseLayers::MOVING;
  }

  virtual uint GetNumBroadPhaseLayers() const override {
    return BroadPhaseLayers::NUM_LAYERS;
  }

  virtual BroadPhaseLayer
  GetBroadPhaseLayer(ObjectLayer inLayer) const override {
    JPH_ASSERT(inLayer < Layers::NUM_LAYERS);
    return mObjectToBroadPhase[inLayer];
  }

#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
  virtual const char*
  GetBroadPhaseLayerName(BroadPhaseLayer inLayer) const override {
    switch ((BroadPhaseLayer::Type)inLayer) {
    case (BroadPhaseLayer::Type)BroadPhaseLayers::NON_MOVING:
      return "NON_MOVING";
    case (BroadPhaseLayer::Type)BroadPhaseLayers::MOVING:
      return "MOVING";
    default:
      JPH_ASSERT(false);
      return "INVALID";
    }
  }
#endif // JPH_EXTERNAL_PROFILE || JPH_PROFILE_ENABLED

private:
  BroadPhaseLayer mObjectToBroadPhase[Layers::NUM_LAYERS];
};

class ObjectVsBroadPhaseLayerFilterImpl : public ObjectVsBroadPhaseLayerFilter {
public:
  virtual bool ShouldCollide(ObjectLayer     inLayer1,
                             BroadPhaseLayer inLayer2) const override {
    switch (inLayer1) {
    case Layers::NON_MOVING:
      return inLayer2 == BroadPhaseLayers::MOVING;
    case Layers::MOVING:
      return true;
    default:
      JPH_ASSERT(false);
      return false;
    }
  }
};

struct Physics {
  FreeListArena*      physics_arena;
  ArenaTempAllocator* temp_allocator;

  ObjectLayerPairFilterImpl*         object_vs_object_filter;
  BPLayerInterfaceImpl*              broad_phase_layer_interface;
  ObjectVsBroadPhaseLayerFilterImpl* object_vs_broadphase_filter;

  // ObjectLayerPairFilterTable*         object_vs_object_filter;
  //   BroadPhaseLayerInterfaceTable*      broad_phase_layer_interface;
  //   ObjectVsBroadPhaseLayerFilterTable* object_vs_broadphase_filter;

  PhysicsSystem*        physics_system;
  JobSystem*            job_system;
  PhysicsDebugRenderer* debug_renderer;
}* _p = nullptr;

static void* JoltAllocate(size_t inSize) {
  return freelist_arena_alloc(_p->physics_arena, inSize,
                              alignof(std::max_align_t));
}

static void JoltFree(void* inBlock) {
  freelist_arena_free(_p->physics_arena, inBlock);
}

static void* JoltAlignedAllocate(size_t inSize, size_t inAlignment) {
  return freelist_arena_alloc(_p->physics_arena, inSize,
                              static_cast<uint16_t>(inAlignment));
}

static void JoltAlignedFree(void* inBlock) {
  freelist_arena_free(_p->physics_arena, inBlock);
}

static void* JoltReallocate(void* inBlock, size_t inOldSize, size_t inNewSize) {
  // Allocate new, copy, free old
  void* newPtr = freelist_arena_alloc(_p->physics_arena, inNewSize,
                                      alignof(std::max_align_t));
  if (newPtr && inBlock && inOldSize > 0)
    memcpy(newPtr, inBlock, (inOldSize < inNewSize) ? inOldSize : inNewSize);
  if (inBlock)
    freelist_arena_free(_p->physics_arena, inBlock);
  return newPtr;
}

void init_physics(MemoryArenas arenas) {
  RegisterDefaultAllocator();

  constexpr size_t jolt_heap_bytes = 256 * 1024 * 1024;
  constexpr size_t padding         = 128 * 1024;

  constexpr size_t physics_arena_size =
      // sizeof(ArenaTempAllocator) +
      // sizeof(JobSystemThreadPool) +
      sizeof(Physics) + sizeof(Factory) + sizeof(PhysicsSystem) +
      sizeof(PhysicsDebugRenderer) + sizeof(ObjectLayerPairFilterImpl) +
      sizeof(BPLayerInterfaceImpl) + sizeof(ObjectVsBroadPhaseLayerFilterImpl) +
      // sizeof(ObjectLayerPairFilterTable) +
      //   sizeof(BroadPhaseLayerInterfaceTable) +
      //   sizeof(ObjectVsBroadPhaseLayerFilterTable) +
      sizeof(JobSystemSingleThreaded) + jolt_heap_bytes + padding;

  FreeListArena* physics_arena = freelist_arena_create(physics_arena_size);

  void* physics_mem = freelist_arena_alloc(physics_arena, sizeof(Physics), 16);
  _p                = new (physics_mem) Physics();
  _p->physics_arena = physics_arena;

  // // Hooks MUST be active before constructing Jolt types
  // Allocate        = JoltAllocate;
  // Free            = JoltFree;
  // AlignedAllocate = JoltAlignedAllocate;
  // AlignedFree     = JoltAlignedFree;
  // Reallocate      = JoltReallocate;

  // Construct Jolt Factory& Filters NOW that allocators exist
  void* factory_mem  = freelist_arena_alloc(_p->physics_arena, sizeof(Factory),
                                            alignof(Factory));
  Factory::sInstance = new (factory_mem) Factory();
  RegisterTypes();

  // _p->object_vs_object_filter = new (freelist_arena_alloc(
  //     _p->physics_arena, sizeof(ObjectLayerPairFilterTable), 16))
  //     ObjectLayerPairFilterTable(Layers::NUM_LAYERS);

  // _p->broad_phase_layer_interface = new (freelist_arena_alloc(
  //     _p->physics_arena, sizeof(BroadPhaseLayerInterfaceTable), 16))
  //     BroadPhaseLayerInterfaceTable(Layers::NUM_LAYERS,
  //                                   BroadPhaseLayers::NUM_LAYERS);

  // _p->object_vs_broadphase_filter = new (freelist_arena_alloc(
  //     _p->physics_arena, sizeof(ObjectVsBroadPhaseLayerFilterTable), 16))
  //     ObjectVsBroadPhaseLayerFilterTable(
  //         *_p->broad_phase_layer_interface, BroadPhaseLayers::NUM_LAYERS,
  //         *_p->object_vs_object_filter, Layers::NUM_LAYERS);

  // _p->object_vs_object_filter->EnableCollision(Layers::NON_MOVING,
  //                                              Layers::MOVING);
  // _p->object_vs_object_filter->EnableCollision(Layers::MOVING, Layers::MOVING);
  // _p->broad_phase_layer_interface->MapObjectToBroadPhaseLayer(
  //     Layers::NON_MOVING, BroadPhaseLayers::NON_MOVING);
  // _p->broad_phase_layer_interface->MapObjectToBroadPhaseLayer(
  //     Layers::MOVING, BroadPhaseLayers::MOVING);

  _p->broad_phase_layer_interface = new (
      freelist_arena_alloc(_p->physics_arena, sizeof(BPLayerInterfaceImpl), 16))
      BPLayerInterfaceImpl();

  _p->object_vs_object_filter = new (freelist_arena_alloc(
      _p->physics_arena, sizeof(ObjectLayerPairFilterImpl), 16))
      ObjectLayerPairFilterImpl();

  _p->object_vs_broadphase_filter = new (freelist_arena_alloc(
      _p->physics_arena, sizeof(ObjectVsBroadPhaseLayerFilterImpl), 16))
      ObjectVsBroadPhaseLayerFilterImpl();

  _p->physics_system =
      new (freelist_arena_alloc(_p->physics_arena, sizeof(PhysicsSystem), 16))
          PhysicsSystem();

  // Allocate & construct Jolt's standard thread pool job system (or your custom
  // JobSystem)

  // Reserve 1 thread for main thread
  // unsigned int hw_threads  = std::thread::hardware_concurrency();
  // uint         num_threads = (hw_threads > 1) ? hw_threads - 1 : 0;
  void* job_sys_mem =
      freelist_arena_alloc(_p->physics_arena, sizeof(JobSystemSingleThreaded),
                           alignof(JobSystemSingleThreaded));

  // cMaxPhysicsJobs = 2048
  _p->job_system = new (job_sys_mem) JobSystemSingleThreaded(cMaxPhysicsJobs);
  // void*        job_sys_mem =
  //     freelist_arena_alloc(_p->physics_arena, sizeof(JobSystemThreadPool),
  //                          alignof(JobSystemThreadPool));

  // cMaxPhysicsJobs = 2048, cMaxPhysicsBarriers = 8
  // _p->job_system = new (job_sys_mem)
  //     JobSystemThreadPool(cMaxPhysicsJobs, cMaxPhysicsBarriers, num_threads);
  _p->job_system = new (job_sys_mem) JobSystemSingleThreaded(cMaxPhysicsJobs);

  void* debug_mem =
      freelist_arena_alloc(_p->physics_arena, sizeof(PhysicsDebugRenderer),
                           alignof(PhysicsDebugRenderer));
  _p->debug_renderer = new (debug_mem) PhysicsDebugRenderer();

  size_t temp_allocator_size = 16 * 1024 * 1024; // 16 MB
  void*  temp_mem =
      freelist_arena_alloc(_p->physics_arena, temp_allocator_size, 16);

  // Allocate e.g., 16 MB for temporary physics frames
  size_t temp_arena_size = 16 * 1024 * 1024;
  _p->temp_allocator =
      new ArenaTempAllocator(_p->physics_arena, temp_arena_size);

  // _p->temp_allocator =
  //     new (freelist_arena_alloc(_p->physics_arena, sizeof(ArenaTempAllocator),
  //                               alignof(ArenaTempAllocator)))
  //         ArenaTempAllocator();
  // _p->temp_allocator->Init(arenas.temp);

  uint in_max_bodies              = 1024;
  uint in_num_body_mutexes        = 0; // let Jolt decide
  uint in_max_body_pairs          = 2048;
  uint in_max_contact_constraints = 2048;

  // Verify all pointers are valid before Init
  ASSERT(_p->broad_phase_layer_interface, "BroadPhaseLayerInterface is null");
  ASSERT(_p->object_vs_broadphase_filter,
         "ObjectVsBroadPhaseLayerFilter is null");
  ASSERT(_p->object_vs_object_filter, "ObjectLayerPairFilter is null");

  _p->physics_system->Init(
      in_max_bodies, in_num_body_mutexes, in_max_body_pairs,
      in_max_contact_constraints, *_p->broad_phase_layer_interface,
      *_p->object_vs_broadphase_filter, *_p->object_vs_object_filter);

  LOG_INF("init_physics: PhysicsSystem initialized");
  LOG_INF("  Max bodies: %u", _p->physics_system->GetMaxBodies());
  LOG_INF("  Num bodies: %u", _p->physics_system->GetNumBodies());

  // Verify the system is working
  const JPH::BodyInterface& bi = _p->physics_system->GetBodyInterface();
  LOG_INF("  BodyInterface: %p", (void*)&bi);

  // LOG_INF("init_physics: Testing body creation...");
  // {
  //   JPH::BoxShapeSettings           shape_settings(JPH::Vec3(1, 1, 1));
  //   JPH::ShapeSettings::ShapeResult shape_result = shape_settings.Create();
  //
  //   if (shape_result.IsValid()) {
  //     JPH::BodyCreationSettings body_settings(
  //         shape_result.Get().GetPtr(), JPH::RVec3(0, 0, 0),
  //         JPH::Quat::sIdentity(), JPH::EMotionType::Static, Layers::NON_MOVING);
  //
  //     JPH::Body* test_body =
  //         _p->physics_system->GetBodyInterface().CreateBody(body_settings);
  //
  //     if (test_body) {
  //       LOG_INF("init_physics: Test body created successfully");
  //       _p->physics_system->GetBodyInterface().DestroyBody(test_body->GetID());
  //
  //       BoxShapeSettings shape_settings({1, 1, 1});
  //       shape_settings.SetEmbedded();
  //
  //       ShapeSettings::ShapeResult shape_result = shape_settings.Create();
  //
  //       if (!shape_result.IsValid()) {
  //         ERROR_FAIL("PHYSICS: Box shape creation failed - shape may be degenerate");
  //       }
  //
  //       Shape* shape = shape_result.Get();
  //       LOG_INF("shape!");
  //
  //     } else {
  //       LOG_ERR("init_physics: Test body creation failed");
  //     }
  //   } else {
  //     LOG_ERR("init_physics: Test shape creation failed");
  //   }
  //
  //   // Clear any existing bodies
  //   // (skip this if you haven't created any yet)
  //
  //   JPH::BodyInterface& bi = _p->physics_system->GetBodyInterface();
  //
  //   // Create floor
  //   JPH::BoxShapeSettings           floor_shape_settings(JPH::Vec3(10, 1, 10));
  //   JPH::ShapeSettings::ShapeResult floor_shape_result =
  //       floor_shape_settings.Create();
  //   JPH::BodyCreationSettings floor_settings(
  //       floor_shape_result.Get(), JPH::RVec3(0, -1, 0), JPH::Quat::sIdentity(),
  //       JPH::EMotionType::Static, Layers::NON_MOVING);
  //   JPH::Body*  floor    = bi.CreateBody(floor_settings);
  //   JPH::BodyID floor_id = floor->GetID();
  //   bi.AddBody(floor_id, JPH::EActivation::DontActivate);
  //
  //   // Create dynamic box
  //   JPH::BoxShapeSettings           box_shape_settings(JPH::Vec3(1, 1, 1));
  //   JPH::ShapeSettings::ShapeResult box_shape_result =
  //       box_shape_settings.Create();
  //   JPH::BodyCreationSettings box_settings(
  //       box_shape_result.Get(), JPH::RVec3(0, 5, 0), JPH::Quat::sIdentity(),
  //       JPH::EMotionType::Dynamic, Layers::MOVING);
  //   box_settings.mOverrideMassProperties =
  //       JPH::EOverrideMassProperties::CalculateInertia;
  //   box_settings.mMassPropertiesOverride.mMass = 1.0f;
  //   JPH::Body*  box                            = bi.CreateBody(box_settings);
  //   JPH::BodyID box_id                         = box->GetID();
  //   bi.AddBody(box_id, JPH::EActivation::Activate);
  //
  //   // Set gravity (just in case)
  //   _p->physics_system->SetGravity(JPH::Vec3(0, -9.81f, 0));
  //
  //   // Verify they're added
  //   printf("Floor added: %d, Box added: %d\n", bi.IsAdded(floor_id),
  //          bi.IsAdded(box_id));
  //
  //   // Step 120 frames
  //   for (int i = 0; i < 120; i++) {
  //     _p->temp_allocator->Reset();
  //     JPH::EPhysicsUpdateError error = _p->physics_system->Update(
  //         1.0f / 60.0f, 1, _p->temp_allocator, _p->job_system);
  //
  //     JPH::Vec3 pos = bi.GetCenterOfMassPosition(box_id);
  //     JPH::Vec3 vel = bi.GetLinearVelocity(box_id);
  //
  //     if (i % 10 == 0) {
  //       printf("Step %d: Y=%.3f, VelY=%.3f, Error=%d\n", i, pos.GetY(),
  //              vel.GetY(), (int)error);
  //     }
  //
  //     // Stop if it fell through
  //     if (pos.GetY() < -10) {
  //       printf("FELL THROUGH at step %d\n", i);
  //       break;
  //     }
  //   }
  // }
}

void shut_physics() {
  if (!_p)
    return;

  // Destroy PhysicsSystem first so all physics bodies/constraints are freed
  if (_p->physics_system) {
    _p->physics_system->~PhysicsSystem();
    _p->physics_system = nullptr;
  }

  if (_p->job_system) {
    _p->job_system->~JobSystem();
    _p->job_system = nullptr;
  }

  if (_p->debug_renderer) {
    _p->debug_renderer->~PhysicsDebugRenderer();
    _p->debug_renderer = nullptr;
  }

  // Destroy filter tables
  if (_p->object_vs_broadphase_filter) {
    _p->object_vs_broadphase_filter->~ObjectVsBroadPhaseLayerFilterImpl();
    _p->object_vs_broadphase_filter = nullptr;
  }
  if (_p->broad_phase_layer_interface) {
    _p->broad_phase_layer_interface->~BPLayerInterfaceImpl();
    _p->broad_phase_layer_interface = nullptr;
  }
  if (_p->object_vs_object_filter) {
    _p->object_vs_object_filter->~ObjectLayerPairFilterImpl();
    _p->object_vs_object_filter = nullptr;
  }

  // Destroy allocators
  if (_p->temp_allocator) {
    _p->temp_allocator->~ArenaTempAllocator();
    _p->temp_allocator = nullptr;
  }

  // Unregister factory types while global allocation hooks are still active
  UnregisterTypes();

  if (Factory::sInstance) {
    Factory::sInstance->~Factory();
    Factory::sInstance = nullptr;
  }

  // Reset Jolt allocator function pointers back to null
  Allocate        = nullptr;
  Free            = nullptr;
  AlignedAllocate = nullptr;
  AlignedFree     = nullptr;
  Reallocate      = nullptr;

  // Destroy Physics struct and release the backing arena
  FreeListArena* arena = _p->physics_arena;
  _p->~Physics();
  _p = nullptr;

  freelist_arena_destroy(arena);
}

void physics_step(float dt, int steps) {
  ASSERT(_p && _p->physics_system, "PHYSICS: Physics system not initialized");
  ASSERT(dt > 0.0f, "PHYSICS: Delta time must be positive (got: %.4f)", dt);
  ASSERT(dt < 1.0f, "PHYSICS: Delta time too large (got: %.4f)", dt);
  ASSERT(steps > 0 && steps <= 10, "PHYSICS: Invalid step count (%d)", steps);
  ASSERT(_p->temp_allocator, "PHYSICS: Temp allocator not initialized");
  ASSERT(_p->job_system, "PHYSICS: Job system not initialized");

  if (!_p || !_p->physics_system)
    return;

  ArenaTempAllocator* temp_allocator = _p->temp_allocator;
  PhysicsSystem*      physics_system = _p->physics_system;
  JobSystem*          job_system     = _p->job_system;

  temp_allocator->Reset();

  JPH::EPhysicsUpdateError error =
      physics_system->Update(dt, steps, temp_allocator, job_system);

  ASSERT(error == JPH::EPhysicsUpdateError::None,
         "PHYSICS: Update failed with error code %d", (int)error);
}

static JPH::Vec3 glm_to_jph_vec3(const glm::vec3& v) {
  return JPH::Vec3(v.x, v.y, v.z);
}

static JPH::Vec4 glm_to_jph_vec4(const glm::vec4& v) {
  return JPH::Vec4(v.x, v.y, v.z, v.w);
}

static JPH::Quat glm_to_jph_quat(const glm::quat& q) {
  // GLM quat is (x, y, z, w), Jolt Quat is also (x, y, z, w)
  return JPH::Quat(q.x, q.y, q.z, q.w);
}

static glm::vec3 jph_to_glm_vec3(const JPH::Vec3& v) {
  return glm::vec3(v.GetX(), v.GetY(), v.GetZ());
}

static glm::quat jph_to_glm_quat(const JPH::Quat& q) {
  // Jolt Quat is (x, y, z, w), GLM quat is also (x, y, z, w)
  return glm::quat(q.GetW(), q.GetX(), q.GetY(),
                   q.GetZ()); // GLM constructor is (w, x, y, z)
}

// Convert GLM mat4 to Jolt Mat44
static JPH::Mat44 glm_to_jph_mat44(const glm::mat4& m) {
  JPH::Mat44 result;
  // GLM is column-major, Jolt is also column-major
  for (int col = 0; col < 4; ++col) {
    for (int row = 0; row < 4; ++row) {
      result(row, col) = m[col][row];
    }
  }
  return result;
}

// Convert Jolt Mat44 to GLM mat4
static glm::mat4 jph_to_glm_mat44(const JPH::Mat44& m) {
  glm::mat4 result(1.0f);
  for (int col = 0; col < 4; ++col) {
    for (int row = 0; row < 4; ++row) {
      result[col][row] = m(row, col);
    }
  }
  return result;
}

// Convert GLM mat4 to Jolt RMat44 (for double precision)
static JPH::RMat44 glm_to_jph_rmat44(const glm::mat4& m) {
  JPH::RMat44 result;
  for (int col = 0; col < 4; ++col) {
    for (int row = 0; row < 4; ++row) {
      result(row, col) = m[col][row];
    }
  }
  return result;
}

void create_character(JPH::Ref<CharacterVirtual>& c,
                      glm::vec3                   position,
                      glm::quat                   rotation) {
  float capsule_half_height = 0.4375f; // total height = 1.0 + 1.0 = 2.0
  float capsule_radius      = 0.35f;

  CapsuleShapeSettings       capsule_shape_settings(capsule_half_height,
                                                    capsule_radius);
  ShapeSettings::ShapeResult shape_result = capsule_shape_settings.Create();

  if (shape_result.HasError()) {
    LOG_ERR("%s", shape_result.GetError().c_str());
    return;
  }

  Shape* shape = shape_result.Get();
  ASSERT(shape, "PHYSICS: Shape reference is null after creation");

  // 1. Create a kinematic body with the same capsule shape
  BodyCreationSettings body_settings(shape, glm_to_jph_vec3(position),
                                     glm_to_jph_quat(rotation),
                                     EMotionType::Kinematic, Layers::MOVING);

  CharacterVirtualSettings settings;
  settings.mInnerBodyShape   = shape;
  settings.mInnerBodyLayer   = Layers::MOVING;
  settings.mShape            = shape;
  settings.mCharacterPadding = 0.02f;
  settings.mUp               = Vec3(0, 1, 0); // Up direction (default is Y-up)
  settings.mMaxSlopeAngle    = DegreesToRadians(45.0f); // Max walkable slope
  settings.mMass        = 70.0f; // Used for pushing dynamic objects (if needed)
  settings.mMaxStrength = 100.0f; // Maximum force applied when pushing
  // Optional: settings.mBackFaceMode = EBackFaceMode::IgnoreBackFaces; // Ignore back faces for one-sided geometry

  c = new CharacterVirtual(&settings,
                           glm_to_jph_vec3(position), // starting position
                           glm_to_jph_quat(rotation), // starting rotation
                           0,                         // user data
                           _p->physics_system);
}

void destroy_character(JPH::Ref<CharacterVirtual>& c) {
  // c->~CharacterVirtual(); not needed for ref
  c = nullptr;
}

void set_character_rotation(JPH::Ref<JPH::CharacterVirtual>& c,
                            glm::quat                        rotation) {
  ASSERT(!glm::any(glm::isnan(
             glm::vec4(rotation.x, rotation.y, rotation.z, rotation.w))),
         "");
  float len = glm::length(rotation);
  ASSERT(std::abs(len - 1.0f) < 0.001f, "");
  rotation = glm::normalize(rotation);
  c->SetRotation(glm_to_jph_quat(rotation));
}
void set_character_position(JPH::Ref<JPH::CharacterVirtual>& c,
                            glm::vec3                        position) {
  c->SetPosition(glm_to_jph_vec3(position));
}

void move_character(JPH::Ref<CharacterVirtual>& c,
                    glm::vec3                   desired_velocity,
                    glm::vec3                   gravity,
                    float                       physics_dt) {
  c->SetLinearVelocity(glm_to_jph_vec3(desired_velocity));

  c->Update(physics_dt, glm_to_jph_vec3(gravity), JPH::BroadPhaseLayerFilter(),
            JPH::ObjectLayerFilter(), JPH::BodyFilter(), JPH::ShapeFilter(),
            *_p->temp_allocator);
}

glm::vec3 get_character_position(JPH::Ref<CharacterVirtual>& c) {
  return jph_to_glm_vec3(c->GetPosition());
}

glm::vec3 get_character_velocity(JPH::Ref<CharacterVirtual>& c) {
  return jph_to_glm_vec3(c->GetLinearVelocity());
}

glm::quat get_character_rotation(JPH::Ref<JPH::CharacterVirtual>& c) {
  return jph_to_glm_quat(c->GetRotation());
}

glm::mat4x4 get_character_transform(JPH::Ref<CharacterVirtual>& c) {
  return jph_to_glm_mat44(c->GetWorldTransform());
}

void create_static_shape(PhysicsBody*              pb,
                         JPH::VertexList*          jolt_vertices,
                         JPH::IndexedTriangleList* jolt_triangles,
                         glm::mat4x4               transorm) {
  pb = new ((void*)pb) PhysicsBody();

  JPH::MeshShapeSettings mesh_shape_settings(*jolt_vertices, *jolt_triangles);
  JPH::ShapeSettings::ShapeResult shape_result = mesh_shape_settings.Create();

  if (shape_result.HasError()) {
    LOG_ERR("%s", shape_result.GetError().c_str());
    return;
  }

  glm::vec3 position = glm::vec3(transorm[3]);

  // If scale is guaranteed to be 1:
  // glm::quat rotation = glm::quat_cast(transorm);

  // If the matrix has scale, you need to normalize the rotation axes first:
  glm::mat3 rotMatrix(transorm);
  rotMatrix[0]       = glm::normalize(rotMatrix[0]);
  rotMatrix[1]       = glm::normalize(rotMatrix[1]);
  rotMatrix[2]       = glm::normalize(rotMatrix[2]);
  glm::quat rotation = glm::quat_cast(rotMatrix);

  // glm::vec3 scale;
  // glm::quat rotation;
  // glm::vec3 position;
  // glm::vec3 skew;
  // glm::vec4 perspective;
  // ASSERT(glm::decompose(transorm, scale, rotation, position, skew, perspective),
  //        "MATRIX DECOMPOSE FAILED");

  JPH::BodyCreationSettings body_settings(
      shape_result.Get(), glm_to_jph_vec3(position), glm_to_jph_quat(rotation),
      JPH::EMotionType::Static, Layers::NON_MOVING);

  JPH::Body* body =
      _p->physics_system->GetBodyInterface().CreateBody(body_settings);

  // Create body
  ASSERT(body, "PHYSICS: Failed to create body - possibly hit body limit");

  if (!body) {
    ERROR_FAIL("PHYSICS: Body creation failed - check max body count");
    pb->shape = nullptr; // Release shape reference
    return;
  }

  pb->shape = shape_result.Get();
  ASSERT(pb->shape, "PHYSICS: Shape reference is null after creation");

  LOG_INF("Shape created, ID: %u", body->GetID().GetIndex());

  // Add body to physics system
  JPH::BodyID body_id = body->GetID();
  ASSERT(!body_id.IsInvalid(), "PHYSICS: Created body has invalid ID");

  pb->id = body_id;

  _p->physics_system->GetBodyInterface().AddBody(
      body->GetID(), JPH::EActivation::DontActivate);

  // Verify body was added
  ASSERT(_p->physics_system->GetBodyInterface().IsAdded(body_id),
         "PHYSICS: Body was not successfully added to physics system");
}

void create_box(PhysicsBody*     pb,
                const glm::vec3& position,
                const glm::quat& rotation,
                const glm::vec3& half_extent,
                const float      mass,
                JPH::EMotionType motion_type = JPH::EMotionType::Dynamic,
                JPH::ObjectLayer layer       = Layers::MOVING) {
  // When you allocate PhysicsBody from an arena or custom pool,
  // make sure to invoke placement new so its constructor runs:
  pb = new ((void*)pb)
      PhysicsBody(); // Crucial: runs constructor, zeroes out Ref fields

  LOG_INF("create_box: START");

  // Validate inputs
  ASSERT(pb, "PHYSICS: PhysicsBody pointer is null");
  ASSERT(_p && _p->physics_system, "PHYSICS: Physics system not initialized");
  ASSERT(half_extent.x > 0.0f && half_extent.y > 0.0f && half_extent.z > 0.0f,
         "PHYSICS: Box half extents must be positive (got: %.2f, %.2f, %.2f)",
         half_extent.x, half_extent.y, half_extent.z);
  ASSERT(glm::length(rotation) > 0.999f && glm::length(rotation) < 1.001f,
         "PHYSICS: Rotation quaternion must be normalized (length: %.4f)",
         glm::length(rotation));

  if (motion_type == JPH::EMotionType::Dynamic) {
    ASSERT(mass > 0.0f,
           "PHYSICS: Dynamic bodies require positive mass (got: %.2f)", mass);
  } else {
    ASSERT(mass == 0.0f,
           "PHYSICS: Non-dynamic bodies should have zero mass (got: %.2f)",
           mass);
  }

  ASSERT(layer < Layers::NUM_LAYERS, "PHYSICS: Invalid object layer (%u)",
         layer);

  LOG_INF("create_box: Validation passed");
  LOG_INF("  pb: %p", (void*)pb);
  LOG_INF("  position: %.2f, %.2f, %.2f", position.x, position.y, position.z);
  LOG_INF("  half_extent: %.2f, %.2f, %.2f", half_extent.x, half_extent.y,
          half_extent.z);
  LOG_INF("  mass: %.2f", mass);
  LOG_INF("  motion_type: %d", (int)motion_type);
  LOG_INF("  layer: %u", layer);

  // Early return if validation failed
  if (!pb || !_p || !_p->physics_system)
    return;

  LOG_INF("create_box: Creating shape...");

  // Create box shape
  BoxShapeSettings shape_settings(glm_to_jph_vec3(half_extent));
  shape_settings.SetEmbedded();

  ShapeSettings::ShapeResult shape_result = shape_settings.Create();
  ASSERT(shape_result.IsValid(),
         "PHYSICS: Failed to create box shape (half extent: %.2f, %.2f, %.2f)",
         half_extent.x, half_extent.y, half_extent.z);

  if (!shape_result.IsValid()) {
    ERROR_FAIL("PHYSICS: Box shape creation failed - shape may be degenerate");
    return;
  }

  LOG_INF("create_box: Shape created successfully");

  // Store shape reference
  pb->shape = shape_result.Get();
  ASSERT(pb->shape, "PHYSICS: Shape reference is null after creation");

  LOG_INF("create_box: Creating body settings...");

  LOG_INF("Shape ref count: %u", shape_result.Get()->GetRefCount());
  LOG_INF("Shape type: %d", (int)shape_result.Get()->GetSubType());

  // Create body settings
  BodyCreationSettings body_settings(
      pb->shape.GetPtr(), glm_to_jph_vec3(position), glm_to_jph_quat(rotation),
      motion_type, layer);

  // Configure mass properties
  if (motion_type == JPH::EMotionType::Dynamic) {
    body_settings.mOverrideMassProperties =
        EOverrideMassProperties::CalculateInertia;
    body_settings.mMassPropertiesOverride.mMass = mass;
  } else {
    // Static and kinematic bodies don't need mass
    body_settings.mOverrideMassProperties =
        EOverrideMassProperties::MassAndInertiaProvided;
    body_settings.mMassPropertiesOverride.mMass = 0.0f;
  }

  // Set physical properties
  body_settings.mFriction       = 0.5f;
  body_settings.mRestitution    = 0.0f;
  body_settings.mLinearDamping  = 0.05f;
  body_settings.mAngularDamping = 0.05f;
  body_settings.mAllowDynamicOrKinematic =
      (motion_type != JPH::EMotionType::Static);

  LOG_INF("create_box: Creating body...");

  // Create body
  Body* body = _p->physics_system->GetBodyInterface().CreateBody(body_settings);
  ASSERT(body, "PHYSICS: Failed to create body - possibly hit body limit");

  if (!body) {
    ERROR_FAIL("PHYSICS: Body creation failed - check max body count");
    pb->shape = nullptr; // Release shape reference
    return;
  }

  LOG_INF("create_box: Body created, ID: %u", body->GetID().GetIndex());

  // Add body to physics system
  JPH::BodyID body_id = body->GetID();
  ASSERT(!body_id.IsInvalid(), "PHYSICS: Created body has invalid ID");

  pb->id = body_id;

  JPH::EActivation activation = (motion_type == JPH::EMotionType::Dynamic)
                                    ? JPH::EActivation::Activate
                                    : JPH::EActivation::DontActivate;

  LOG_INF("create_box: Adding body to system...");

  _p->physics_system->GetBodyInterface().AddBody(body_id, activation);

  // Verify body was added
  ASSERT(_p->physics_system->GetBodyInterface().IsAdded(body_id),
         "PHYSICS: Body was not successfully added to physics system");

  LOG_INF("create_box: COMPLETE");
}

void create_dynamic_box(PhysicsBody*     pb,
                        const glm::vec3& position,
                        const glm::vec3& half_extent,
                        float            mass) {
  create_box(pb, position, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), half_extent, mass,
             JPH::EMotionType::Dynamic, Layers::MOVING);
}

void create_static_box(PhysicsBody*     pb,
                       const glm::vec3& position,
                       const glm::quat& rotation,
                       const glm::vec3& half_extent) {
  create_box(pb, position, rotation, half_extent, 0.0f,
             JPH::EMotionType::Static, Layers::NON_MOVING);
}

void create_static_box(PhysicsBody*     pb,
                       const glm::vec3& position,
                       const glm::vec3& half_extent) {
  create_box(pb, position, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), half_extent, 0.0f,
             JPH::EMotionType::Static, Layers::NON_MOVING);
}

void create_kinematic_box(PhysicsBody*     pb,
                          const glm::vec3& position,
                          const glm::vec3& half_extent) {
  create_box(pb, position, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), half_extent, 0.0f,
             JPH::EMotionType::Kinematic, Layers::MOVING);
}

void destroy_body(PhysicsBody* physics_body) {
  ASSERT(physics_body, "PHYSICS: Attempted to destroy null PhysicsBody");
  ASSERT(_p && _p->physics_system, "PHYSICS: Physics system not initialized");

  if (!physics_body || !_p || !_p->physics_system)
    return;

  // if (!physics_body->body) {
  //   LOG_WAR("PHYSICS: Attempted to destroy PhysicsBody with null body");
  //   return;
  // }

  JPH::BodyID         body_id        = physics_body->id;
  JPH::BodyInterface& body_interface = _p->physics_system->GetBodyInterface();

  // Check if body is still in the system
  if (!body_interface.IsAdded(body_id)) {
    LOG_WAR("PHYSICS: Body %u is not in the physics system",
            body_id.GetIndex());
    return;
  }

  // Remove from system
  body_interface.RemoveBody(body_id);

  // Destroy the body
  body_interface.DestroyBody(body_id);

  // Clear the pointer
  // physics_body->body = nullptr;
  physics_body->id = BodyID();
}

// Get body transform as GLM mat4 (for rendering)
glm::mat4 get_body_transform(const PhysicsBody* physics_body) {
  ASSERT(physics_body,
         "PHYSICS: Null PhysicsBody passed to get_body_transform");
  // ASSERT(physics_body && physics_body->body,
  //        "PHYSICS: PhysicsBody has null body");
  ASSERT(_p && _p->physics_system, "PHYSICS: Physics system not initialized");

  if (!physics_body || !_p || !_p->physics_system) {
    return glm::mat4(1.0f);
  }

  JPH::BodyInterface& body_interface = _p->physics_system->GetBodyInterface();
  const JPH::BodyID&  body_id        = physics_body->id;

  ASSERT(body_interface.IsAdded(body_id),
         "PHYSICS: Body not in physics system");

  JPH::Vec3 position = body_interface.GetCenterOfMassPosition(body_id);
  JPH::Quat rotation = body_interface.GetRotation(body_id);

  glm::vec3 glm_pos = jph_to_glm_vec3(position);
  glm::quat glm_rot = jph_to_glm_quat(rotation);

  glm::mat4 transform = glm::mat4_cast(glm_rot);
  transform[3]        = glm::vec4(glm_pos, 1.0f);

  return transform;
}

glm::vec3 get_body_position(const PhysicsBody* physics_body) {
  if (!physics_body || !_p || !_p->physics_system) {
    return glm::vec3(0.0f);
  }

  JPH::BodyInterface& body_interface = _p->physics_system->GetBodyInterface();
  JPH::Vec3 position = body_interface.GetCenterOfMassPosition(physics_body->id);

  return jph_to_glm_vec3(position);
}

glm::quat get_body_rotation(const PhysicsBody* physics_body) {
  if (!physics_body || !_p || !_p->physics_system) {
    return glm::quat();
  }

  JPH::BodyInterface& body_interface = _p->physics_system->GetBodyInterface();
  JPH::Quat           rotation = body_interface.GetRotation(physics_body->id);

  return jph_to_glm_quat(rotation);
}

void set_body_transform(PhysicsBody*     physics_body,
                        const glm::vec3& position,
                        const glm::quat& rotation) {
  ASSERT(physics_body, "PHYSICS: Invalid PhysicsBody");
  ASSERT(_p && _p->physics_system, "PHYSICS: Physics system not initialized");
  ASSERT(glm::length(rotation) > 0.999f && glm::length(rotation) < 1.001f,
         "PHYSICS: Rotation quaternion must be normalized");

  if (!physics_body || !_p || !_p->physics_system)
    return;

  JPH::BodyInterface& body_interface = _p->physics_system->GetBodyInterface();
  JPH::BodyID         body_id        = physics_body->id;

  ASSERT(body_interface.IsAdded(body_id),
         "PHYSICS: Body not in physics system");

  body_interface.SetPositionAndRotation(body_id, glm_to_jph_vec3(position),
                                        glm_to_jph_quat(rotation),
                                        JPH::EActivation::Activate);
}

void set_body_velocity(PhysicsBody* physics_body, const glm::vec3& velocity) {
  if (!physics_body || !_p || !_p->physics_system)
    return;

  JPH::BodyInterface& body_interface = _p->physics_system->GetBodyInterface();
  body_interface.SetLinearVelocity(physics_body->id, glm_to_jph_vec3(velocity));
}

glm::vec3 get_body_velocity(const PhysicsBody* physics_body) {
  if (!physics_body || !_p || !_p->physics_system) {
    return glm::vec3(0.0f);
  }

  JPH::BodyInterface& body_interface = _p->physics_system->GetBodyInterface();
  JPH::Vec3 velocity = body_interface.GetLinearVelocity(physics_body->id);
  return jph_to_glm_vec3(velocity);
}

void apply_force(PhysicsBody* physics_body, const glm::vec3& force) {
  ASSERT(physics_body, "PHYSICS: Invalid PhysicsBody");
  ASSERT(_p && _p->physics_system, "PHYSICS: Physics system not initialized");
  ASSERT(glm::length(force) < 1e6f, "PHYSICS: Force magnitude too large (%.2f)",
         glm::length(force));

  if (!physics_body || !_p || !_p->physics_system)
    return;

  JPH::BodyInterface& body_interface = _p->physics_system->GetBodyInterface();
  body_interface.AddForce(physics_body->id, glm_to_jph_vec3(force));
}

void apply_impulse(PhysicsBody* physics_body, const glm::vec3& impulse) {
  if (!physics_body || !_p || !_p->physics_system)
    return;

  JPH::BodyInterface& body_interface = _p->physics_system->GetBodyInterface();
  body_interface.AddImpulse(physics_body->id, glm_to_jph_vec3(impulse));
}

void render_physics_debug(Renderer* renderer) {
  PhysicsDebugRenderer* r = _p->debug_renderer;
  PhysicsSystem*        p = _p->physics_system;

  // Begin debug drawing
  r->NextFrame();

  // JPH::CharacterVirtual::sDrawConstraints = true;
  // JPH::CharacterVirtual::sDrawWalkStairs  = true;
  // JPH::CharacterVirtual::sDrawStickToFloor = true;

  // // Draw filled triangles first
  // BodyManager::DrawSettings filled_settings;
  // filled_settings.mDrawShape      = true;
  // filled_settings.mDrawShapeColor = BodyManager::EShapeColor::MotionTypeColor;
  // filled_settings.mDrawShapeWireframe = false; // filled
  // p->DrawBodies(filled_settings, r);

  // Then draw wireframe lines on top
  BodyManager::DrawSettings wire_settings;
  // wire_settings.mDrawShape = true;
  wire_settings.mDrawShapeColor =
      BodyManager::EShapeColor::MotionTypeColor; // or any color
  wire_settings.mDrawShapeWireframe = true;      // wireframe lines
  p->DrawBodies(wire_settings, r);

  r->Flush(&renderer->resources);
}
