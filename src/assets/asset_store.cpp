#include "assets/asset_store.hpp"
#include <fstream>
#include <iterator>
#include <stdexcept>
namespace veyra {
AssetStore::AssetStore() {
    addImage({"white",1,1,{255,255,255,255}});
    addImage({"flat_normal",1,1,{128,128,255,255},false});
    addImage({"white_data",1,1,{255,255,255,255},false});
    addMaterial({"default"});
    Mesh cube{"unit_cube"};
    Vec3 normals[]={{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
    Vec2 corners[]={{-.5f,-.5f},{.5f,-.5f},{.5f,.5f},{-.5f,.5f}};
    for(auto n:normals) {
        Vec3 t=std::abs(n.y)>.5f?Vec3(1,0,0):glm::normalize(glm::cross(Vec3(0,1,0),n));
        Vec3 b=glm::cross(n,t);
        uint32_t o=cube.vertices.size();
        for(auto q:corners) cube.vertices.push_back({n*.5f+t*q.x+b*q.y,n,q+Vec2(.5f)});
        for(auto i:{0,1,2,0,2,3})cube.indices.push_back(o+i);
    }
    cube_=addMesh(std::move(cube));
}
MeshId AssetStore::addMesh(Mesh m) {
    if(m.vertices.empty()||m.indices.empty())throw std::runtime_error("empty mesh: "+m.name);
    if(m.indices.size()%3)throw std::runtime_error("non-triangular mesh");
    for(auto i:m.indices)if(i>=m.vertices.size())throw std::runtime_error("invalid index");
    meshes_.push_back(std::move(m));return meshes_.size()-1;
}
ImageId AssetStore::addImage(Image im) {
    if(!im.width||!im.height||im.rgba.size()!=size_t(im.width)*im.height*4)
        throw std::runtime_error("invalid RGBA image: "+im.name);
    images_.push_back(std::move(im));return images_.size()-1;
}
MaterialId AssetStore::addMaterial(Material m) {
    (void)images_.at(m.albedo);
    (void)images_.at(m.normal);(void)images_.at(m.metalRough);(void)images_.at(m.occlusion);
    materials_.push_back(std::move(m));return materials_.size()-1;
}
ImageId AssetStore::loadImage(const std::filesystem::path& path,bool srgb) {
    auto key=std::filesystem::weakly_canonical(path).string();
    auto cacheKey=key+(srgb?"#srgb":"#linear");
    if(auto it=imageCache_.find(cacheKey);it!=imageCache_.end())return it->second;
    std::ifstream f(path,std::ios::binary);
    if(!f)throw std::runtime_error("cannot open image "+path.string());
    std::vector<uint8_t> buffer((std::istreambuf_iterator<char>(f)),{});
    return loadImageMemory(key,buffer.data(),buffer.size(),srgb);
}
ImageId AssetStore::loadImageMemory(const std::string& key,const uint8_t* data,size_t bytes,bool srgb) {
    auto cacheKey=key+(srgb?"#srgb":"#linear");
    if(auto it=imageCache_.find(cacheKey);it!=imageCache_.end())return it->second;
    auto image=decodeImage(key,data,bytes);image.srgb=srgb;
    auto id=addImage(std::move(image));imageCache_.emplace(cacheKey,id);return id;
}
}
