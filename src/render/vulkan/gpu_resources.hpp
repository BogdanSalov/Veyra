#pragma once
#include "render/vulkan/context.hpp"
#include "assets/asset_store.hpp"
#include <vector>
namespace veyra::vk {
struct Buffer {
    Context* ctx{};
    VkBuffer handle{};
    VmaAllocation allocation{};
    VkDeviceSize size{};
    void* mapped{};
    Buffer()=default;
    Buffer(Context& c,VkDeviceSize bytes,VkBufferUsageFlags usage,bool host=false,bool readback=false);
    Buffer(const Buffer&)=delete;
    Buffer& operator=(const Buffer&)=delete;
    Buffer(Buffer&& other)noexcept;
    Buffer& operator=(Buffer&& other)noexcept;
    ~Buffer(){reset();}
    void reset()noexcept;
    void write(const void* bytes,size_t count);
};
struct GpuImage {
    Context* ctx{};
    VkImage image{};
    VkImageView view{};
    VmaAllocation allocation{};
    uint32_t mipLevels=1;
    GpuImage()=default;
    GpuImage(Context& c,uint32_t w,uint32_t h,VkFormat format,VkImageUsageFlags usage,VkImageAspectFlags aspect,uint32_t mips=1);
    GpuImage(const GpuImage&)=delete;
    GpuImage& operator=(const GpuImage&)=delete;
    GpuImage(GpuImage&& other)noexcept;
    GpuImage& operator=(GpuImage&& other)noexcept;
    ~GpuImage(){reset();}
    void reset()noexcept;
};
void imageBarrier(VkCommandBuffer cb,VkImage image,VkImageAspectFlags aspect,VkImageLayout before,VkImageLayout after,
    VkPipelineStageFlags2 srcStage,VkAccessFlags2 srcAccess,VkPipelineStageFlags2 dstStage,VkAccessFlags2 dstAccess,
    uint32_t baseMip=0,uint32_t levels=1);
struct GpuMesh {Buffer vertex,index;uint32_t count{};};
struct GpuTexture {GpuImage image;};
struct GpuAssets {
    Context& ctx;
    std::vector<GpuMesh> meshes;
    std::vector<GpuTexture> textures;
    std::vector<VkDescriptorSet> materials;
    VkSampler sampler{};
    VkDescriptorPool pool{};
    explicit GpuAssets(Context& context):ctx(context){}
    ~GpuAssets();
    void load(const AssetStore& assets,VkDescriptorSetLayout frameLayout,VkDescriptorSetLayout textureLayout,unsigned frames);
    VkDescriptorSet allocate(VkDescriptorSetLayout layout);
};
}
