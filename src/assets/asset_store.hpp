#pragma once
#include "core/math.hpp"
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>
#include <unordered_map>
namespace veyra {
using MeshId=uint32_t;
using ImageId=uint32_t;
using MaterialId=uint32_t;
struct Vertex { Vec3 position{},normal{}; Vec2 uv{}; };
struct Mesh {
    std::string name;
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
};
struct Image {
    std::string name;
    uint32_t width{},height{};
    std::vector<uint8_t> rgba;
    bool srgb=true;
};
struct Material {
    std::string name;
    Vec4 baseColor{1};
    ImageId albedo{};
    float metallic=0,roughness=.7f;
    ImageId normal=1,metalRough=2,occlusion=2;
    float normalStrength=0,uvScale=1;
    Vec3 emissive{0};
};
struct Primitive {
    MeshId mesh{};
    MaterialId material{};
    Mat4 local{1};
};
struct Model {
    std::vector<Primitive> primitives;
    Vec3 min{0},max{0};
};
class AssetStore {
public:
    AssetStore();
    MeshId addMesh(Mesh mesh);
    ImageId addImage(Image image);
    MaterialId addMaterial(Material mat);
    ImageId loadImage(const std::filesystem::path& path,bool srgb=true);
    ImageId loadImageMemory(const std::string& key,const uint8_t* data,size_t bytes,bool srgb=true);
    const Mesh& mesh(MeshId id) const {return meshes_.at(id);}
    const Image& image(ImageId id) const {return images_.at(id);}
    const Material& material(MaterialId id) const {return materials_.at(id);}
    const auto& meshes() const {return meshes_;}
    const auto& images() const {return images_;}
    const auto& materials() const {return materials_;}
    MeshId cube() const {return cube_;}
private:
    MeshId cube_{};
    std::vector<Mesh> meshes_;
    std::vector<Image> images_;
    std::vector<Material> materials_;
    std::unordered_map<std::string,ImageId> imageCache_;
};
Model importModel(AssetStore& assets,const std::filesystem::path& file);
Image decodeImage(const std::string& name,const uint8_t* bytes,size_t length);
}
