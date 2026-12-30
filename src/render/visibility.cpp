#include "render/visibility.hpp"
#include <limits>
#include <tuple>
namespace veyra {
Visibility::Visibility(const AssetStore& assets){
    for(const auto& mesh:assets.meshes()){
        Vec3 lo(std::numeric_limits<float>::max()),hi(-std::numeric_limits<float>::max());
        for(auto& v:mesh.vertices){lo=glm::min(lo,v.position);hi=glm::max(hi,v.position);}
        bounds_.push_back({(lo+hi)*.5f,(hi-lo)*.5f});
        triangles_.push_back(mesh.indices.size()/3);
    }
}
std::array<Vec4,6> Visibility::planes(const Mat4& vp){
    auto t=glm::transpose(vp);
    // Vulkan clip volume: -w <= x,y <= w, 0 <= z <= w.
    return {t[3]+t[0],t[3]-t[0],t[3]+t[1],t[3]-t[1],t[2],t[3]-t[2]};
}
bool Visibility::intersects(const DrawItem& d,const std::array<Vec4,6>& p)const{
    auto& b=bounds_.at(d.mesh);
    Vec3 c=Vec3(d.model*Vec4(b.center,1));
    Vec3 e=glm::abs(Vec3(d.model[0]))*b.half.x+glm::abs(Vec3(d.model[1]))*b.half.y+glm::abs(Vec3(d.model[2]))*b.half.z;
    for(auto q:p)if(glm::dot(Vec3(q),c)+q.w+glm::dot(glm::abs(Vec3(q)),e)<0)return false;
    return true;
}
bool Visibility::visible(const DrawItem& d,const Mat4& vp)const{return intersects(d,planes(vp));}
DrawQueue Visibility::build(const RenderScene& scene,const Mat4& vp,bool optimize)const{
    DrawQueue out;const auto p=planes(vp);
    std::vector<const DrawItem*> items;items.reserve(scene.draws.size());
    for(auto& d:scene.draws){if(optimize&&!intersects(d,p)){++out.culled;continue;}items.push_back(&d);}
    if(optimize)std::stable_sort(items.begin(),items.end(),[](auto a,auto b){
        return std::tie(a->mesh,a->material)<std::tie(b->mesh,b->material);
    });
    out.submitted=items.size();out.models.reserve(items.size());out.batches.reserve(items.size());
    for(auto d:items){
        auto first=uint32_t(out.models.size());out.models.push_back(d->model);out.triangles+=triangles_.at(d->mesh);
        if(optimize&&!out.batches.empty()&&out.batches.back().mesh==d->mesh&&out.batches.back().material==d->material)
            ++out.batches.back().count;
        else out.batches.push_back({d->mesh,d->material,first,1});
    }
    return out;
}
}
