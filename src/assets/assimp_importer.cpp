#include "assets/asset_store.hpp"
#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>
#include <assimp/material.h>
#include <assimp/GltfMaterial.h>
#include <limits>
#include <optional>
#include <functional>
#include <stdexcept>
namespace veyra {
static Mat4 matrix(aiMatrix4x4 m) {
    return Mat4(m.a1,m.b1,m.c1,m.d1,m.a2,m.b2,m.c2,m.d2,
                m.a3,m.b3,m.c3,m.d3,m.a4,m.b4,m.c4,m.d4);
}
static Vec3 vec(aiVector3D v){return {v.x,v.y,v.z};}
Model importModel(AssetStore& a,const std::filesystem::path& file) {
    Assimp::Importer importer;
    const auto* s=importer.ReadFile(file.string(),
        aiProcess_Triangulate|aiProcess_GenSmoothNormals|aiProcess_JoinIdenticalVertices|
        aiProcess_ImproveCacheLocality|aiProcess_ValidateDataStructure|aiProcess_SortByPType);
    if(!s||!s->mRootNode)throw std::runtime_error("Assimp: "+std::string(importer.GetErrorString()));
    std::vector<MaterialId> mats;
    for(unsigned i=0;i<s->mNumMaterials;++i) {
        auto* x=s->mMaterials[i];
        Material m;
        aiString name;
        if(x->Get(AI_MATKEY_NAME,name)==AI_SUCCESS)m.name=name.C_Str();
        aiColor4D color(1,1,1,1);
        if(x->Get(AI_MATKEY_BASE_COLOR,color)!=AI_SUCCESS)x->Get(AI_MATKEY_COLOR_DIFFUSE,color);
        m.baseColor={color.r,color.g,color.b,color.a};
        aiColor3D emissive(0,0,0);
        if(x->Get(AI_MATKEY_COLOR_EMISSIVE,emissive)==AI_SUCCESS)m.emissive={emissive.r,emissive.g,emissive.b};
        x->Get(AI_MATKEY_METALLIC_FACTOR,m.metallic);
        x->Get(AI_MATKEY_ROUGHNESS_FACTOR,m.roughness);
        auto readTexture=[&](aiTextureType type,bool srgb)->std::optional<ImageId>{
            aiString tex;
            if(x->GetTexture(type,0,&tex)!=AI_SUCCESS)return std::nullopt;
            if(auto* embedded=s->GetEmbeddedTexture(tex.C_Str())) {
                auto key=file.string()+"#"+tex.C_Str();
                if(embedded->mHeight==0)
                    return a.loadImageMemory(key,reinterpret_cast<const uint8_t*>(embedded->pcData),embedded->mWidth,srgb);
                Image im{key,embedded->mWidth,embedded->mHeight,{},srgb};
                im.rgba.reserve(size_t(im.width)*im.height*4);
                for(size_t k=0;k<size_t(im.width)*im.height;++k) {
                    const auto p=embedded->pcData[k];
                    im.rgba.insert(im.rgba.end(),{p.r,p.g,p.b,p.a});
                }
                return a.addImage(std::move(im));
            }
            std::string rel=tex.C_Str();
            std::replace(rel.begin(),rel.end(),'\\','/');
            return a.loadImage(file.parent_path()/rel,srgb);
        };
        auto colorImage=readTexture(aiTextureType_BASE_COLOR,true);
        if(!colorImage)colorImage=readTexture(aiTextureType_DIFFUSE,true);
        if(colorImage)m.albedo=*colorImage;
        if(auto n=readTexture(aiTextureType_NORMALS,false)){
            m.normal=*n;m.normalStrength=1;
            x->Get(AI_MATKEY_GLTF_TEXTURE_SCALE(aiTextureType_NORMALS,0),m.normalStrength);
        }
        // Assimp exposes glTF's combined roughness(G)/metallic(B) image as UNKNOWN,
        // or (depending on Assimp version) both roughness and metalness slots.
        auto ext=file.extension().string();
        if(ext==".gltf"||ext==".glb"){
            auto mr=readTexture(aiTextureType_UNKNOWN,false);
            if(!mr)mr=readTexture(aiTextureType_DIFFUSE_ROUGHNESS,false);
            if(mr)m.metalRough=*mr;
        }
        auto occlusion=readTexture(aiTextureType_AMBIENT_OCCLUSION,false);
        if(!occlusion)occlusion=readTexture(aiTextureType_LIGHTMAP,false);
        if(occlusion)m.occlusion=*occlusion;
        mats.push_back(a.addMaterial(m));
    }
    std::vector<MeshId> meshes(s->mNumMeshes,UINT32_MAX);
    for(unsigned i=0;i<s->mNumMeshes;++i) {
        auto* x=s->mMeshes[i];
        if(!(x->mPrimitiveTypes & aiPrimitiveType_TRIANGLE))continue;
        Mesh m{x->mName.C_Str()};
        m.vertices.reserve(x->mNumVertices);
        for(unsigned v=0;v<x->mNumVertices;++v) {
            Vec2 uv= x->HasTextureCoords(0)?Vec2(x->mTextureCoords[0][v].x,x->mTextureCoords[0][v].y):Vec2(0);
            m.vertices.push_back({vec(x->mVertices[v]),x->HasNormals()?vec(x->mNormals[v]):Vec3(0,1,0),uv});
        }
        for(unsigned f=0;f<x->mNumFaces;++f)
            if(x->mFaces[f].mNumIndices==3)
                for(unsigned k=0;k<3;++k)m.indices.push_back(x->mFaces[f].mIndices[k]);
        if(!m.indices.empty())meshes[i]=a.addMesh(std::move(m));
    }
    Model result;
    result.min=Vec3(std::numeric_limits<float>::max());
    result.max=-result.min;
    std::function<void(const aiNode*,Mat4)> visit=[&](auto* node,Mat4 parent) {
        Mat4 local=parent*matrix(node->mTransformation);
        for(unsigned i=0;i<node->mNumMeshes;++i) {
            unsigned idx=node->mMeshes[i];
            if(meshes[idx]==UINT32_MAX)continue;
            MaterialId mat=s->mMeshes[idx]->mMaterialIndex<mats.size()?mats[s->mMeshes[idx]->mMaterialIndex]:0;
            result.primitives.push_back({meshes[idx],mat,local});
            for(auto& v:a.mesh(meshes[idx]).vertices) {
                auto p=Vec3(local*Vec4(v.position,1));
                result.min=glm::min(result.min,p);result.max=glm::max(result.max,p);
            }
        }
        for(unsigned i=0;i<node->mNumChildren;++i)visit(node->mChildren[i],local);
    };
    visit(s->mRootNode,Mat4(1));
    if(result.primitives.empty())throw std::runtime_error("no triangle meshes in "+file.string());
    return result;
}
}
