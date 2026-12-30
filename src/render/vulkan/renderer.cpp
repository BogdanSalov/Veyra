#include "render/vulkan/renderer.hpp"
#include "render/vulkan/pipeline.hpp"
#include "render/vulkan/swapchain.hpp"
#include "render/vulkan/gpu_resources.hpp"
#include <array>
#include <chrono>
#include "render/visibility.hpp"
#include "render/hud.hpp"
#include <fstream>
#include <iostream>
#include <optional>
namespace veyra {
using namespace vk;
struct Frame {
    Context* ctx{};
    VkCommandPool pool{};
    VkCommandBuffer cb{};
    VkSemaphore acquired{};
    VkFence fence{};
    Buffer uniform,instances,hudVertices;
    GpuImage depth,shadowMap;
    PostTargets post;
    VkQueryPool queries{};
    bool queryPending=false;
    VkDescriptorSet descriptor{};
    ~Frame(){
        if(!ctx)return;
        if(queries)vkDestroyQueryPool(ctx->device,queries,nullptr);
        if(fence)vkDestroyFence(ctx->device,fence,nullptr);
        if(acquired)vkDestroySemaphore(ctx->device,acquired,nullptr);
        if(pool)vkDestroyCommandPool(ctx->device,pool,nullptr);
    }
    void init(Context& c,GpuAssets& assets,Pipeline& pipeline,VkFormat shadowFormat,uint32_t shadowSize,bool timestamps){
        ctx=&c;
        VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};pi.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;pi.queueFamilyIndex=c.graphicsFamily;
        check(vkCreateCommandPool(c.device,&pi,nullptr,&pool),"frame command pool");
        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};ai.commandPool=pool;ai.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;ai.commandBufferCount=1;
        check(vkAllocateCommandBuffers(c.device,&ai,&cb),"frame command buffer");
        VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};check(vkCreateSemaphore(c.device,&si,nullptr,&acquired),"acquire semaphore");
        VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};fi.flags=VK_FENCE_CREATE_SIGNALED_BIT;
        check(vkCreateFence(c.device,&fi,nullptr,&fence),"frame fence");
        uniform=Buffer(c,sizeof(CameraUniform),VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,true);
        descriptor=assets.allocate(pipeline.frameLayout);
        shadowMap=GpuImage(c,shadowSize,shadowSize,shadowFormat,VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT,VK_IMAGE_ASPECT_DEPTH_BIT);
        VkDescriptorImageInfo shadow{pipeline.shadowSampler,shadowMap.view,VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
        if(timestamps){
            VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};qi.queryType=VK_QUERY_TYPE_TIMESTAMP;qi.queryCount=2;
            check(vkCreateQueryPool(c.device,&qi,nullptr,&queries),"frame timestamps");
        }
        VkDescriptorBufferInfo bi{uniform.handle,0,sizeof(CameraUniform)};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};write.dstSet=descriptor;write.descriptorCount=1;write.descriptorType=VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;write.pBufferInfo=&bi;
        VkWriteDescriptorSet sw{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};sw.dstSet=descriptor;sw.dstBinding=1;sw.descriptorCount=1;
        sw.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;sw.pImageInfo=&shadow;
        VkWriteDescriptorSet writes[]={write,sw};
        vkUpdateDescriptorSets(c.device,2,writes,0,nullptr);
    }
};
struct VulkanRenderer::Impl {
    Window& window;
    const AssetStore& assets;
    std::filesystem::path shaders;
    Context ctx;
    Swapchain swap;
    Pipeline pipeline;
    GpuAssets gpu;
    PostProcessor post;
    std::array<Frame,2> frames;
    VkFormat depthFormat,shadowFormat{};
    static constexpr uint32_t shadowSize=2048;
    Visibility visibility;
    RenderStats stats;
    bool optimize=true;
    RenderQuality quality;
    uint32_t timestampBits=0;
    void collect(Frame& f){
        if(!f.queryPending)return;
        uint64_t times[2]{};
        if(vkGetQueryPoolResults(ctx.device,f.queries,0,2,sizeof(times),times,sizeof(uint64_t),VK_QUERY_RESULT_64_BIT)==VK_SUCCESS){
            uint64_t ticks=times[1]-times[0];
            if(timestampBits<64)ticks&=(uint64_t(1)<<timestampBits)-1;
            stats.gpuMs+=double(ticks)*ctx.properties.limits.timestampPeriod/1e6;++stats.gpuSamples;
        }
        f.queryPending=false;
    }
    void idle(){check(vkDeviceWaitIdle(ctx.device),"device idle");for(auto& f:frames)collect(f);}
    void upload(Buffer& b,const void* data,size_t bytes){
        if(!bytes)return;
        if(b.size<bytes||!b.handle)b=Buffer(ctx,std::max<size_t>(bytes,4096)*2,VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,true);
        b.write(data,bytes);
    }
    unsigned slot=0;
    uint64_t count=0;
    bool dirty=true;
    std::pair<int,int> lastSize{0,0};
    std::optional<std::filesystem::path> capture;

    Impl(Window& w,const AssetStore& a,const std::filesystem::path& s,bool validation,bool optimizeRendering,RenderQuality q):
        window(w),assets(a),shaders(s),ctx(w,validation),swap(ctx),pipeline(ctx),gpu(ctx),post(ctx),depthFormat(ctx.depthFormat()),visibility(a),optimize(optimizeRendering),quality(q){
        if(!std::isfinite(q.scale)||q.scale<.5f||q.scale>1.f||!std::isfinite(q.exposure)||q.exposure<.1f||q.exposure>8.f)throw std::invalid_argument("render scale must be .5..1 and exposure .1..8");
        for(auto fmt:{VK_FORMAT_D32_SFLOAT,VK_FORMAT_D16_UNORM}){
            VkFormatProperties p{};vkGetPhysicalDeviceFormatProperties(ctx.physical,fmt,&p);
            auto required=VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT|VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
            if((p.optimalTilingFeatures&required)==required){shadowFormat=fmt;break;}
        }
        if(!shadowFormat)throw std::runtime_error("no sampled depth format for shadows");
        uint32_t n=0;vkGetPhysicalDeviceQueueFamilyProperties(ctx.physical,&n,nullptr);
        std::vector<VkQueueFamilyProperties> families(n);vkGetPhysicalDeviceQueueFamilyProperties(ctx.physical,&n,families.data());
        timestampBits=families.at(ctx.graphicsFamily).timestampValidBits;
        pipeline.init();post.init(frames.size());
        gpu.load(assets,pipeline.frameLayout,pipeline.textureLayout,frames.size());
        for(auto& frame:frames)frame.init(ctx,gpu,pipeline,shadowFormat,shadowSize,timestampBits>0);
    }
    ~Impl(){vkDeviceWaitIdle(ctx.device);}
    bool recreate(){
        auto size=window.pixelSize();
        if(size.first<=0||size.second<=0)return false;
        idle();
        swap.create(window);
        pipeline.create(PostProcessor::hdrFormat,depthFormat,shadowFormat,swap.format,shaders);
        post.create(swap.format,depthFormat,pipeline.layout,shaders);
        for(auto& f:frames){
            post.resize(f.post,swap.extent,quality.scale);
            f.depth=GpuImage(ctx,f.post.sceneExtent.width,f.post.sceneExtent.height,depthFormat,
                VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,VK_IMAGE_ASPECT_DEPTH_BIT);
        }
        stats.sceneWidth=frames[0].post.sceneExtent.width;stats.sceneHeight=frames[0].post.sceneExtent.height;
        stats.outputWidth=swap.extent.width;stats.outputHeight=swap.extent.height;
        lastSize=size;dirty=false;return true;
    }
    void ppm(Buffer& b,const std::filesystem::path& path) {
        check(vmaInvalidateAllocation(ctx.allocator,b.allocation,0,b.size),"capture invalidate");
        std::ofstream out(path,std::ios::binary);
        if(!out)throw std::runtime_error("cannot write capture");
        out<<"P6\n"<<swap.extent.width<<" "<<swap.extent.height<<"\n255\n";
        const auto* pixels=static_cast<const unsigned char*>(b.mapped);
        bool bgra=swap.format==VK_FORMAT_B8G8R8A8_SRGB||swap.format==VK_FORMAT_B8G8R8A8_UNORM;
        for(size_t i=0;i<size_t(swap.extent.width)*swap.extent.height;++i){
            if(bgra){out.put(pixels[4*i+2]);out.put(pixels[4*i+1]);out.put(pixels[4*i]);}
            else out.write(reinterpret_cast<const char*>(pixels+i*4),3);
        }
        if(!out)throw std::runtime_error("capture write failed");
        std::cout<<"Screenshot: "<<path<<"\n";
    }
    void draw(const RenderScene& scene){
        if(window.pixelSize()!=lastSize)dirty=true;
        if(dirty&&!recreate())return;
        auto& f=frames[slot];
        check(vkWaitForFences(ctx.device,1,&f.fence,VK_TRUE,UINT64_MAX),"wait frame");collect(f);
        uint32_t imageIndex=0;
        auto acquired=vkAcquireNextImageKHR(ctx.device,swap.handle,UINT64_MAX,f.acquired,VK_NULL_HANDLE,&imageIndex);
        if(acquired==VK_ERROR_OUT_OF_DATE_KHR){dirty=true;return;}
        if(acquired==VK_SUBOPTIMAL_KHR)dirty=true;
        else check(acquired,"acquire swapchain image");
        if(capture&&!swap.canCapture)throw std::runtime_error("swapchain does not support screenshot transfer");
        Buffer readback;
        if(capture)readback=Buffer(ctx,VkDeviceSize(swap.extent.width)*swap.extent.height*4,VK_BUFFER_USAGE_TRANSFER_DST_BIT,true,true);
        auto prepareStart=std::chrono::steady_clock::now();
        auto& camera=scene.camera;
        Mat4 projection=glm::perspectiveRH_ZO(glm::radians(camera.fov),float(swap.extent.width)/swap.extent.height,.05f,120.f);
        projection[1][1]*=-1;
        auto view=glm::lookAtRH(camera.eye,camera.eye+camera.forward,Vec3(0,1,0));
        auto lightProjection=glm::orthoRH_ZO(-35.f,35.f,-35.f,35.f,.1f,120.f);
        lightProjection[1][1]*=-1;
        auto direction=glm::normalize(scene.sunDirection);
        auto lightVP=lightProjection*glm::lookAtRH(direction*60.f,Vec3(0),Vec3(0,1,0));
        Vec3 sky=glm::mix(Vec3(.022f,.037f,.075f),Vec3(.33f,.55f,.80f),scene.daylight);
        CameraUniform uniform{projection*view,lightVP,
            Vec4(camera.eye,(swap.format==VK_FORMAT_R8G8B8A8_SRGB||swap.format==VK_FORMAT_B8G8R8A8_SRGB)?0.f:1.f),
            Vec4(direction,scene.daylight),Vec4(sky,1)};
        uniform.invVP=glm::inverse(uniform.vp);
        for(size_t i=0;i<scene.lights.size();++i){uniform.lightPos[i]=Vec4(scene.lights[i].position,scene.lights[i].radius);uniform.lightColor[i]=Vec4(scene.lights[i].color,scene.lights[i].intensity);}
        f.uniform.write(&uniform,sizeof(uniform));
        auto cameraQueue=visibility.build(scene,uniform.vp,optimize);
        auto shadowQueue=visibility.build(scene,lightVP,optimize);
        auto models=std::move(cameraQueue.models);uint32_t shadowFirst=uint32_t(models.size());
        models.insert(models.end(),shadowQueue.models.begin(),shadowQueue.models.end());
        upload(f.instances,models.data(),models.size()*sizeof(Mat4));
        auto hud=buildHud(scene.hud,swap.extent.width,swap.extent.height);
        upload(f.hudVertices,hud.data(),hud.size()*sizeof(HudVertex));
        stats.preparationMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-prepareStart).count();
        stats.candidates+=scene.draws.size();stats.visible+=cameraQueue.submitted;stats.culled+=cameraQueue.culled;
        stats.drawCalls+=cameraQueue.batches.size();stats.shadowCalls+=shadowQueue.batches.size();stats.triangles+=cameraQueue.triangles;
        check(vkResetCommandPool(ctx.device,f.pool,0),"reset frame pool");
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};bi.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        check(vkBeginCommandBuffer(f.cb,&bi),"begin frame");
        if(f.queries){vkCmdResetQueryPool(f.cb,f.queries,0,2);vkCmdWriteTimestamp2(f.cb,VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT,f.queries,0);}
        auto viewport=[&](uint32_t w,uint32_t h){
            VkViewport vp{0,0,float(w),float(h),0,1};VkRect2D scissor{{0,0},{w,h}};
            vkCmdSetViewport(f.cb,0,1,&vp);vkCmdSetScissor(f.cb,0,1,&scissor);
        };
        auto record=[&](const DrawQueue& queue,uint32_t first,bool shadow){
            if(queue.batches.empty())return;
            vkCmdBindPipeline(f.cb,VK_PIPELINE_BIND_POINT_GRAPHICS,shadow?pipeline.shadow:pipeline.handle);
            vkCmdBindDescriptorSets(f.cb,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline.layout,0,1,&f.descriptor,0,nullptr);
            VkDeviceSize zero=0;vkCmdBindVertexBuffers(f.cb,1,1,&f.instances.handle,&zero);
            MeshId meshId=UINT32_MAX;MaterialId matId=UINT32_MAX;
            for(auto& b:queue.batches){
                auto& mesh=gpu.meshes.at(b.mesh);
                if(meshId!=b.mesh){vkCmdBindVertexBuffers(f.cb,0,1,&mesh.vertex.handle,&zero);vkCmdBindIndexBuffer(f.cb,mesh.index.handle,0,VK_INDEX_TYPE_UINT32);meshId=b.mesh;}
                if(!shadow&&matId!=b.material){
                    auto set=gpu.materials.at(b.material);
                    vkCmdBindDescriptorSets(f.cb,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline.layout,1,1,&set,0,nullptr);
                    auto& material=assets.material(b.material);
                    ObjectPush push{material.baseColor,Vec4(material.metallic,material.roughness,material.normalStrength,material.uvScale),Vec4(material.emissive,0)};
                    vkCmdPushConstants(f.cb,pipeline.layout,VK_SHADER_STAGE_FRAGMENT_BIT,0,sizeof(push),&push);matId=b.material;
                }
                vkCmdDrawIndexed(f.cb,mesh.count,b.count,0,0,first+b.first);
            }
        };
        // Per-frame sampled depth image; previous uses finished before its fence.
        imageBarrier(f.cb,f.shadowMap.image,VK_IMAGE_ASPECT_DEPTH_BIT,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
            VK_PIPELINE_STAGE_2_NONE,0,VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
        VkRenderingAttachmentInfo shadowDepth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        shadowDepth.imageView=f.shadowMap.view;shadowDepth.imageLayout=VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        shadowDepth.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;shadowDepth.storeOp=VK_ATTACHMENT_STORE_OP_STORE;shadowDepth.clearValue.depthStencil={1,0};
        VkRenderingInfo sri{VK_STRUCTURE_TYPE_RENDERING_INFO};sri.renderArea={{0,0},{shadowSize,shadowSize}};sri.layerCount=1;sri.pDepthAttachment=&shadowDepth;
        vkCmdBeginRendering(f.cb,&sri);viewport(shadowSize,shadowSize);record(shadowQueue,shadowFirst,true);vkCmdEndRendering(f.cb);
        imageBarrier(f.cb,f.shadowMap.image,VK_IMAGE_ASPECT_DEPTH_BIT,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
            VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        auto colorImage=swap.images[imageIndex];
        post.beginScene(f.cb,f.post);
        imageBarrier(f.cb,f.depth.image,VK_IMAGE_ASPECT_DEPTH_BIT,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
            VK_PIPELINE_STAGE_2_NONE,0,VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
            VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT|VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
        VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};color.imageView=f.post.hdr.view;color.imageLayout=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        color.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;color.storeOp=VK_ATTACHMENT_STORE_OP_STORE;
        color.clearValue.color={{sky.r,sky.g,sky.b,1}};
        VkRenderingAttachmentInfo depth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};depth.imageView=f.depth.view;depth.imageLayout=VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        depth.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;depth.storeOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;depth.clearValue.depthStencil={1,0};
        VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};ri.renderArea={{0,0},f.post.sceneExtent};ri.layerCount=1;
        ri.colorAttachmentCount=1;ri.pColorAttachments=&color;ri.pDepthAttachment=&depth;
        vkCmdBeginRendering(f.cb,&ri);
        viewport(f.post.sceneExtent.width,f.post.sceneExtent.height);
        post.sky(f.cb,f.descriptor,pipeline.layout);
        record(cameraQueue,0,false);
        vkCmdEndRendering(f.cb);
        post.beginOutput(f.cb,f.post,colorImage,swap.views[imageIndex],swap.extent,quality);
        if(!hud.empty()){
            vkCmdBindPipeline(f.cb,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline.hud);
            VkDeviceSize zero=0;vkCmdBindVertexBuffers(f.cb,0,1,&f.hudVertices.handle,&zero);
            vkCmdDraw(f.cb,uint32_t(hud.size()),1,0,0);
        }
        vkCmdEndRendering(f.cb);
        if(capture){
            imageBarrier(f.cb,colorImage,VK_IMAGE_ASPECT_COLOR_BIT,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,VK_PIPELINE_STAGE_2_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_READ_BIT);
            VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent={swap.extent.width,swap.extent.height,1};
            vkCmdCopyImageToBuffer(f.cb,colorImage,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,readback.handle,1,&copy);
            VkBufferMemoryBarrier2 b{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2};
            b.srcStageMask=VK_PIPELINE_STAGE_2_TRANSFER_BIT;b.srcAccessMask=VK_ACCESS_2_TRANSFER_WRITE_BIT;
            b.dstStageMask=VK_PIPELINE_STAGE_2_HOST_BIT;b.dstAccessMask=VK_ACCESS_2_HOST_READ_BIT;
            b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;b.buffer=readback.handle;b.size=VK_WHOLE_SIZE;
            VkDependencyInfo di{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};di.bufferMemoryBarrierCount=1;di.pBufferMemoryBarriers=&b;vkCmdPipelineBarrier2(f.cb,&di);
            imageBarrier(f.cb,colorImage,VK_IMAGE_ASPECT_COLOR_BIT,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                VK_PIPELINE_STAGE_2_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_READ_BIT,VK_PIPELINE_STAGE_2_NONE,0);
        }else imageBarrier(f.cb,colorImage,VK_IMAGE_ASPECT_COLOR_BIT,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,VK_PIPELINE_STAGE_2_NONE,0);
        if(f.queries)vkCmdWriteTimestamp2(f.cb,VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT,f.queries,1);
        check(vkEndCommandBuffer(f.cb),"end frame");
        check(vkResetFences(ctx.device,1,&f.fence),"reset fence");
        VkSemaphoreSubmitInfo wait{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};wait.semaphore=f.acquired;wait.stageMask=VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        VkSemaphoreSubmitInfo signal{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};signal.semaphore=swap.finished[imageIndex];signal.stageMask=VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        VkCommandBufferSubmitInfo command{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};command.commandBuffer=f.cb;
        VkSubmitInfo2 submit{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};submit.waitSemaphoreInfoCount=1;submit.pWaitSemaphoreInfos=&wait;
        submit.signalSemaphoreInfoCount=1;submit.pSignalSemaphoreInfos=&signal;submit.commandBufferInfoCount=1;submit.pCommandBufferInfos=&command;
        check(vkQueueSubmit2(ctx.graphics,1,&submit,f.fence),"submit frame");f.queryPending=f.queries!=VK_NULL_HANDLE;
        VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};present.waitSemaphoreCount=1;present.pWaitSemaphores=&swap.finished[imageIndex];
        present.swapchainCount=1;present.pSwapchains=&swap.handle;present.pImageIndices=&imageIndex;
        auto result=vkQueuePresentKHR(ctx.present,&present);
        if(capture){
            check(vkWaitForFences(ctx.device,1,&f.fence,VK_TRUE,UINT64_MAX),"capture fence");
            ppm(readback,*capture);capture.reset();
        }
        if(result==VK_ERROR_OUT_OF_DATE_KHR||result==VK_SUBOPTIMAL_KHR)dirty=true;
        else check(result,"present");
        ++count;++stats.frames;slot=(slot+1)%frames.size();
    }
};
VulkanRenderer::VulkanRenderer(Window& w,const AssetStore& assets,const std::filesystem::path& shaders,bool validate,bool optimize,RenderQuality quality):
    impl_(std::make_unique<Impl>(w,assets,shaders,validate,optimize,quality)){}
VulkanRenderer::~VulkanRenderer()=default;
void VulkanRenderer::draw(const RenderScene& s){impl_->draw(s);}
void VulkanRenderer::waitIdle(){impl_->idle();}
void VulkanRenderer::captureNext(const std::filesystem::path& p){impl_->capture=p;}
uint64_t VulkanRenderer::framesRendered()const{return impl_->count;}
RenderStats VulkanRenderer::stats()const{return impl_->stats;}
unsigned VulkanRenderer::validationErrors()const{return impl_->ctx.validationErrors.load();}
}
