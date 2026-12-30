#pragma once
#include "render/vulkan/context.hpp"
#include "core/math.hpp"
#include <filesystem>
namespace veyra::vk {
struct alignas(16) CameraUniform {
    Mat4 vp,lightVP;
    Vec4 eye,sun,sky;
    Vec4 lightPos[4],lightColor[4];
    Mat4 invVP;
};
struct alignas(16) ObjectPush {Vec4 color;Vec4 params;Vec4 emissive;};
struct Pipeline {
    Context& ctx;
    VkDescriptorSetLayout frameLayout{},textureLayout{};
    VkPipelineLayout layout{};
    VkPipeline handle{},shadow{},hud{};
    VkSampler shadowSampler{};
    VkPipelineCache cache{};
    explicit Pipeline(Context& context):ctx(context){}
    ~Pipeline();
    void init();
    void create(VkFormat color,VkFormat depth,VkFormat shadowDepth,VkFormat hudColor,const std::filesystem::path& shaders);
};
}
