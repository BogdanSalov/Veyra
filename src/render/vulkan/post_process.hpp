#pragma once
#include "render/vulkan/gpu_resources.hpp"
#include <array>
#include <filesystem>
namespace veyra {
struct RenderQuality {
    float scale=1,exposure=1;
    bool bloom=true,fxaa=true;
};
namespace vk {
// Per-flight resources: never share writable attachments between in-flight frames.
struct PostTargets {
    GpuImage hdr,bloomA,bloomB;
    VkExtent2D sceneExtent{},bloomExtent{};
    std::array<VkDescriptorSet,4> sets{};
};
class PostProcessor {
public:
    static constexpr VkFormat hdrFormat=VK_FORMAT_R16G16B16A16_SFLOAT;
    explicit PostProcessor(Context& c):ctx_(c){}
    ~PostProcessor();
    void init(unsigned flightCount);
    void create(VkFormat output,VkFormat depth,VkPipelineLayout sceneLayout,const std::filesystem::path& shaders);
    void resize(PostTargets&,VkExtent2D output,float scale);
    void beginScene(VkCommandBuffer,PostTargets&)const;
    void sky(VkCommandBuffer,VkDescriptorSet,VkPipelineLayout)const;
    // Records bloom and starts output rendering; caller draws native-resolution HUD and ends rendering.
    void beginOutput(VkCommandBuffer,PostTargets&,VkImage output,VkImageView,VkExtent2D,const RenderQuality&);
private:
    Context& ctx_;
    VkDescriptorSetLayout setLayout_{};
    VkDescriptorPool pool_{};
    VkPipelineLayout layout_{};
    VkSampler sampler_{};
    VkPipeline extract_{},blur_{},composite_{},sky_{};
    VkFormat output_{};
    void destroyPipelines();
    void draw(VkCommandBuffer,VkPipeline,VkDescriptorSet,Vec4)const;
};
}
}
