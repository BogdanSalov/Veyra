#include "render/vulkan/gpu_resources.hpp"
#include <cstring>
#include <utility>
#include <bit>
namespace veyra::vk {
Buffer::Buffer(Context& c,VkDeviceSize bytes,VkBufferUsageFlags usage,bool host,bool readback):ctx(&c),size(bytes){
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};bi.size=bytes;bi.usage=usage;bi.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
    VmaAllocationCreateInfo ai{};ai.usage=host?VMA_MEMORY_USAGE_AUTO_PREFER_HOST:VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    if(host)ai.flags=VMA_ALLOCATION_CREATE_MAPPED_BIT|(readback?VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT:VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT);
    VmaAllocationInfo out{};
    check(vmaCreateBuffer(c.allocator,&bi,&ai,&handle,&allocation,&out),"vmaCreateBuffer");mapped=out.pMappedData;
}
Buffer::Buffer(Buffer&& b)noexcept{*this=std::move(b);}
Buffer& Buffer::operator=(Buffer&& b)noexcept{
    if(this!=&b){reset();ctx=std::exchange(b.ctx,nullptr);handle=std::exchange(b.handle,nullptr);allocation=std::exchange(b.allocation,nullptr);size=b.size;mapped=std::exchange(b.mapped,nullptr);}return *this;
}
void Buffer::reset()noexcept{if(handle)vmaDestroyBuffer(ctx->allocator,handle,allocation);handle={};allocation={};mapped=nullptr;}
void Buffer::write(const void* data,size_t count){
    if(!mapped||count>size)throw std::runtime_error("invalid mapped buffer write");
    std::memcpy(mapped,data,count);check(vmaFlushAllocation(ctx->allocator,allocation,0,count),"flush buffer");
}
GpuImage::GpuImage(Context& c,uint32_t w,uint32_t h,VkFormat format,VkImageUsageFlags usage,VkImageAspectFlags aspect,uint32_t mips):ctx(&c),mipLevels(mips){
    VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ii.imageType=VK_IMAGE_TYPE_2D;ii.format=format;ii.extent={w,h,1};ii.mipLevels=mips;ii.arrayLayers=1;
    ii.samples=VK_SAMPLE_COUNT_1_BIT;ii.tiling=VK_IMAGE_TILING_OPTIMAL;ii.usage=usage;ii.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
    VmaAllocationCreateInfo ai{};ai.usage=VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    check(vmaCreateImage(c.allocator,&ii,&ai,&image,&allocation,nullptr),"vmaCreateImage");
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};vi.image=image;vi.viewType=VK_IMAGE_VIEW_TYPE_2D;vi.format=format;
    vi.subresourceRange={aspect,0,mips,0,1};
    try{check(vkCreateImageView(c.device,&vi,nullptr,&view),"image view");}catch(...){reset();throw;}
}
GpuImage::GpuImage(GpuImage&& b)noexcept{*this=std::move(b);}
GpuImage& GpuImage::operator=(GpuImage&& b)noexcept{
    if(this!=&b){reset();ctx=std::exchange(b.ctx,nullptr);image=std::exchange(b.image,nullptr);view=std::exchange(b.view,nullptr);allocation=std::exchange(b.allocation,nullptr);mipLevels=b.mipLevels;}return *this;
}
void GpuImage::reset()noexcept{
    if(view)vkDestroyImageView(ctx->device,view,nullptr);
    if(image)vmaDestroyImage(ctx->allocator,image,allocation);
    view={};image={};allocation={};
}
void imageBarrier(VkCommandBuffer cb,VkImage image,VkImageAspectFlags aspect,VkImageLayout before,VkImageLayout after,
    VkPipelineStageFlags2 srcStage,VkAccessFlags2 srcAccess,VkPipelineStageFlags2 dstStage,VkAccessFlags2 dstAccess,uint32_t mip,uint32_t levels){
    VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};b.srcStageMask=srcStage;b.srcAccessMask=srcAccess;
    b.dstStageMask=dstStage;b.dstAccessMask=dstAccess;b.oldLayout=before;b.newLayout=after;
    b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;b.image=image;b.subresourceRange={aspect,mip,levels,0,1};
    VkDependencyInfo di{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};di.imageMemoryBarrierCount=1;di.pImageMemoryBarriers=&b;
    vkCmdPipelineBarrier2(cb,&di);
}
static Buffer uploadBuffer(Context& ctx,const void* data,VkDeviceSize size,VkBufferUsageFlags usage){
    Buffer stage(ctx,size,VK_BUFFER_USAGE_TRANSFER_SRC_BIT,true);stage.write(data,size);
    Buffer buffer(ctx,size,VK_BUFFER_USAGE_TRANSFER_DST_BIT|usage);
    ctx.submitImmediate([&](VkCommandBuffer cb){
        VkBufferCopy copy{0,0,size};vkCmdCopyBuffer(cb,stage.handle,buffer.handle,1,&copy);
        VkBufferMemoryBarrier2 b{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2};
        b.srcStageMask=VK_PIPELINE_STAGE_2_TRANSFER_BIT;b.srcAccessMask=VK_ACCESS_2_TRANSFER_WRITE_BIT;
        b.dstStageMask=VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT;b.dstAccessMask=VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT|VK_ACCESS_2_INDEX_READ_BIT;
        b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;b.buffer=buffer.handle;b.size=VK_WHOLE_SIZE;
        VkDependencyInfo di{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};di.bufferMemoryBarrierCount=1;di.pBufferMemoryBarriers=&b;vkCmdPipelineBarrier2(cb,&di);
    });return buffer;
}
GpuAssets::~GpuAssets(){
    if(pool)vkDestroyDescriptorPool(ctx.device,pool,nullptr);
    if(sampler)vkDestroySampler(ctx.device,sampler,nullptr);
}
VkDescriptorSet GpuAssets::allocate(VkDescriptorSetLayout layout){
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};ai.descriptorPool=pool;ai.descriptorSetCount=1;ai.pSetLayouts=&layout;
    VkDescriptorSet s{};check(vkAllocateDescriptorSets(ctx.device,&ai,&s),"descriptor allocation");return s;
}
void GpuAssets::load(const AssetStore& a,VkDescriptorSetLayout,VkDescriptorSetLayout textureLayout,unsigned frames){
    VkDescriptorPoolSize sizes[]={{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,frames},{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,uint32_t(a.materials().size()*4+frames)}};
    VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};pi.maxSets=frames+a.materials().size();pi.poolSizeCount=2;pi.pPoolSizes=sizes;
    check(vkCreateDescriptorPool(ctx.device,&pi,nullptr,&pool),"descriptor pool");
    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};si.magFilter=VK_FILTER_LINEAR;si.minFilter=VK_FILTER_LINEAR;
    si.mipmapMode=VK_SAMPLER_MIPMAP_MODE_LINEAR;si.addressModeU=si.addressModeV=si.addressModeW=VK_SAMPLER_ADDRESS_MODE_REPEAT;
    si.maxLod=VK_LOD_CLAMP_NONE;check(vkCreateSampler(ctx.device,&si,nullptr,&sampler),"sampler");
    for(auto& m:a.meshes()){
        GpuMesh gpu;
        gpu.vertex=uploadBuffer(ctx,m.vertices.data(),m.vertices.size()*sizeof(Vertex),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        gpu.index=uploadBuffer(ctx,m.indices.data(),m.indices.size()*sizeof(uint32_t),VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
        gpu.count=m.indices.size();meshes.push_back(std::move(gpu));
    }
    for(auto& im:a.images()){
        auto format=im.srgb?VK_FORMAT_R8G8B8A8_SRGB:VK_FORMAT_R8G8B8A8_UNORM;
        VkFormatProperties fp{};vkGetPhysicalDeviceFormatProperties(ctx.physical,format,&fp);
        auto required=VK_FORMAT_FEATURE_BLIT_SRC_BIT|VK_FORMAT_FEATURE_BLIT_DST_BIT|VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
        bool mipSupported=(fp.optimalTilingFeatures&required)==required;
        uint32_t levels=mipSupported?std::bit_width(std::max(im.width,im.height)):1;
        Buffer stage(ctx,im.rgba.size(),VK_BUFFER_USAGE_TRANSFER_SRC_BIT,true);stage.write(im.rgba.data(),im.rgba.size());
        GpuTexture gpu;
        gpu.image=GpuImage(ctx,im.width,im.height,format,
            VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT|(levels>1?VK_IMAGE_USAGE_TRANSFER_SRC_BIT:0),
            VK_IMAGE_ASPECT_COLOR_BIT,levels);
        ctx.submitImmediate([&](VkCommandBuffer cb){
            auto image=gpu.image.image;
            imageBarrier(cb,image,VK_IMAGE_ASPECT_COLOR_BIT,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_PIPELINE_STAGE_2_NONE,0,VK_PIPELINE_STAGE_2_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT,0,levels);
            VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent={im.width,im.height,1};
            vkCmdCopyBufferToImage(cb,stage.handle,image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&copy);
            int32_t w=im.width,h=im.height;
            for(uint32_t i=1;i<levels;++i){
                imageBarrier(cb,image,VK_IMAGE_ASPECT_COLOR_BIT,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                    VK_PIPELINE_STAGE_2_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_2_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_READ_BIT,i-1);
                int32_t nw=std::max(w/2,1),nh=std::max(h/2,1);
                VkImageBlit blit{};blit.srcSubresource={VK_IMAGE_ASPECT_COLOR_BIT,i-1,0,1};blit.srcOffsets[1]={w,h,1};
                blit.dstSubresource={VK_IMAGE_ASPECT_COLOR_BIT,i,0,1};blit.dstOffsets[1]={nw,nh,1};
                vkCmdBlitImage(cb,image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&blit,VK_FILTER_LINEAR);
                imageBarrier(cb,image,VK_IMAGE_ASPECT_COLOR_BIT,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                    VK_PIPELINE_STAGE_2_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_READ_BIT,VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,i-1);
                w=nw;h=nh;
            }
            imageBarrier(cb,image,VK_IMAGE_ASPECT_COLOR_BIT,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_PIPELINE_STAGE_2_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,levels-1);
        });
        textures.push_back(std::move(gpu));
    }
    for(auto& m:a.materials()){
        VkDescriptorSet set=allocate(textureLayout);
        ImageId ids[]={m.albedo,m.normal,m.metalRough,m.occlusion};
        VkDescriptorImageInfo infos[4]{};
        VkWriteDescriptorSet writes[4]{};
        for(unsigned i=0;i<4;++i){
            infos[i]={sampler,textures.at(ids[i]).image.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            writes[i].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[i].dstSet=set;writes[i].dstBinding=i;writes[i].descriptorCount=1;
            writes[i].descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;writes[i].pImageInfo=&infos[i];
        }
        vkUpdateDescriptorSets(ctx.device,4,writes,0,nullptr);
        materials.push_back(set);
    }
}
}
