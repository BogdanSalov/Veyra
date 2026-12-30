#pragma once
#include "render/render_scene.hpp"
#include "platform/window.hpp"
#include "render/vulkan/post_process.hpp"
#include <memory>
#include <filesystem>
namespace veyra {
struct RenderStats {
    uint64_t frames=0,candidates=0,visible=0,culled=0,drawCalls=0,shadowCalls=0,triangles=0;
    double preparationMs=0,gpuMs=0;
    uint64_t gpuSamples=0;
    uint32_t sceneWidth=0,sceneHeight=0,outputWidth=0,outputHeight=0;
};
class VulkanRenderer final:public Renderer {
public:
    VulkanRenderer(Window&,const AssetStore&,const std::filesystem::path& shaderDir,bool validation=false,bool optimize=true,RenderQuality quality={});
    ~VulkanRenderer()override;
    void draw(const RenderScene&)override;
    void waitIdle()override;
    void captureNext(const std::filesystem::path& ppm);
    uint64_t framesRendered()const;
    unsigned validationErrors()const;
    RenderStats stats()const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
