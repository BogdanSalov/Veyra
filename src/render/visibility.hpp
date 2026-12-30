#pragma once
#include "render/render_scene.hpp"
#include <array>
namespace veyra {
struct Bounds {Vec3 center{},half{};};
struct DrawBatch {MeshId mesh;MaterialId material;uint32_t first,count;};
struct DrawQueue {
    std::vector<Mat4> models;
    std::vector<DrawBatch> batches;
    uint64_t submitted=0,culled=0,triangles=0;
};
class Visibility {
public:
    explicit Visibility(const AssetStore&);
    DrawQueue build(const RenderScene&,const Mat4& vp,bool optimize=true)const;
    bool visible(const DrawItem&,const Mat4& vp)const;
private:
    std::vector<Bounds> bounds_;
    std::vector<size_t> triangles_;
    static std::array<Vec4,6> planes(const Mat4& vp);
    bool intersects(const DrawItem&,const std::array<Vec4,6>&)const;
};
}
