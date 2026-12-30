#include "render/vulkan/post_process.hpp"
#include <fstream>
#include <cmath>
namespace veyra::vk {
namespace {
VkShaderModule shader(Context& c,const std::filesystem::path& p) {
    std::ifstream in(p,std::ios::binary|std::ios::ate);
    if(!in)throw std::runtime_error("missing shader "+p.string());
    auto n=in.tellg();if(n<=0||n%4)throw std::runtime_error("invalid SPIR-V "+p.string());
    std::vector<uint32_t> data(size_t(n)/4);in.seekg(0);in.read(reinterpret_cast<char*>(data.data()),n);
    if(!in)throw std::runtime_error("shader read failed");
    VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};ci.codeSize=size_t(n);ci.pCode=data.data();
    VkShaderModule result{};check(vkCreateShaderModule(c.device,&ci,nullptr,&result),"fullscreen shader");return result;
}
VkPipeline fullscreen(Context& c,VkPipelineLayout layout,VkFormat format,VkFormat depth,const std::filesystem::path& dir,const char* name) {
    VkShaderModule v{},f{};VkPipeline result{};
    try {
        v=shader(c,dir/"fullscreen.vert.spv");f=shader(c,dir/name);
        VkPipelineShaderStageCreateInfo stages[2]={{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO},{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
        stages[0].stage=VK_SHADER_STAGE_VERTEX_BIT;stages[0].module=v;stages[0].pName="main";
        stages[1].stage=VK_SHADER_STAGE_FRAGMENT_BIT;stages[1].module=f;stages[1].pName="main";
        VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};vp.viewportCount=1;vp.scissorCount=1;
        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};rs.polygonMode=VK_POLYGON_MODE_FILL;rs.cullMode=VK_CULL_MODE_NONE;rs.lineWidth=1;
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};ms.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
        VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        VkPipelineColorBlendAttachmentState at{};at.colorWriteMask=0xf;
        VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};blend.attachmentCount=1;blend.pAttachments=&at;
        VkDynamicState states[]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};dyn.dynamicStateCount=2;dyn.pDynamicStates=states;
        VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};rendering.colorAttachmentCount=1;rendering.pColorAttachmentFormats=&format;rendering.depthAttachmentFormat=depth;
        VkGraphicsPipelineCreateInfo ci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};ci.pNext=&rendering;ci.stageCount=2;ci.pStages=stages;ci.pVertexInputState=&vi;ci.pInputAssemblyState=&ia;
        ci.pViewportState=&vp;ci.pRasterizationState=&rs;ci.pMultisampleState=&ms;ci.pDepthStencilState=&ds;ci.pColorBlendState=&blend;ci.pDynamicState=&dyn;ci.layout=layout;
        check(vkCreateGraphicsPipelines(c.device,VK_NULL_HANDLE,1,&ci,nullptr,&result),"fullscreen graphics pipeline");
    }catch(...){if(v)vkDestroyShaderModule(c.device,v,nullptr);if(f)vkDestroyShaderModule(c.device,f,nullptr);throw;}
    vkDestroyShaderModule(c.device,v,nullptr);vkDestroyShaderModule(c.device,f,nullptr);return result;
}
void writable(VkCommandBuffer cb,VkImage image) {
    imageBarrier(cb,image,VK_IMAGE_ASPECT_COLOR_BIT,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        VK_PIPELINE_STAGE_2_NONE,0,VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
}
void readable(VkCommandBuffer cb,VkImage image) {
    imageBarrier(cb,image,VK_IMAGE_ASPECT_COLOR_BIT,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
}
void begin(VkCommandBuffer cb,VkImageView view,VkExtent2D extent) {
    VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};color.imageView=view;color.imageLayout=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;color.storeOp=VK_ATTACHMENT_STORE_OP_STORE;color.clearValue.color={{0,0,0,1}};
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};ri.renderArea={{0,0},extent};ri.layerCount=1;ri.colorAttachmentCount=1;ri.pColorAttachments=&color;
    vkCmdBeginRendering(cb,&ri);
    VkViewport vp{0,0,float(extent.width),float(extent.height),0,1};VkRect2D sc{{0,0},extent};
    vkCmdSetViewport(cb,0,1,&vp);vkCmdSetScissor(cb,0,1,&sc);
}
}
void PostProcessor::destroyPipelines(){for(auto* p:{&extract_,&blur_,&composite_,&sky_})if(*p){vkDestroyPipeline(ctx_.device,*p,nullptr);*p={};}}
PostProcessor::~PostProcessor(){
    destroyPipelines();if(pool_)vkDestroyDescriptorPool(ctx_.device,pool_,nullptr);
    if(sampler_)vkDestroySampler(ctx_.device,sampler_,nullptr);if(layout_)vkDestroyPipelineLayout(ctx_.device,layout_,nullptr);
    if(setLayout_)vkDestroyDescriptorSetLayout(ctx_.device,setLayout_,nullptr);
}
void PostProcessor::init(unsigned flightCount){
    VkFormatProperties props{};vkGetPhysicalDeviceFormatProperties(ctx_.physical,hdrFormat,&props);
    constexpr auto required=VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT|VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT|VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    if((props.optimalTilingFeatures&required)!=required)throw std::runtime_error("RGBA16F color attachment and linear sampling required");
    VkDescriptorSetLayoutBinding bindings[]={{0,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},{1,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr}};
    VkDescriptorSetLayoutCreateInfo desc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};desc.bindingCount=2;desc.pBindings=bindings;
    check(vkCreateDescriptorSetLayout(ctx_.device,&desc,nullptr,&setLayout_),"post set layout");
    VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,flightCount*8};
    VkDescriptorPoolCreateInfo pool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};pool.maxSets=flightCount*4;pool.poolSizeCount=1;pool.pPoolSizes=&size;
    check(vkCreateDescriptorPool(ctx_.device,&pool,nullptr,&pool_),"post pool");
    VkPushConstantRange range{VK_SHADER_STAGE_FRAGMENT_BIT,0,sizeof(Vec4)};
    VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};li.setLayoutCount=1;li.pSetLayouts=&setLayout_;li.pushConstantRangeCount=1;li.pPushConstantRanges=&range;
    check(vkCreatePipelineLayout(ctx_.device,&li,nullptr,&layout_),"post pipeline layout");
    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};si.magFilter=si.minFilter=VK_FILTER_LINEAR;
    si.addressModeU=si.addressModeV=si.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    check(vkCreateSampler(ctx_.device,&si,nullptr,&sampler_),"post sampler");
}
void PostProcessor::create(VkFormat output,VkFormat depth,VkPipelineLayout sceneLayout,const std::filesystem::path& shaders){
    destroyPipelines();output_=output;
    extract_=fullscreen(ctx_,layout_,hdrFormat,VK_FORMAT_UNDEFINED,shaders,"bloom_extract.frag.spv");
    blur_=fullscreen(ctx_,layout_,hdrFormat,VK_FORMAT_UNDEFINED,shaders,"bloom_blur.frag.spv");
    composite_=fullscreen(ctx_,layout_,output,VK_FORMAT_UNDEFINED,shaders,"composite.frag.spv");
    sky_=fullscreen(ctx_,sceneLayout,hdrFormat,depth,shaders,"sky.frag.spv");
}
void PostProcessor::resize(PostTargets& t,VkExtent2D extent,float scale){
    auto scaled=[&](uint32_t n){return std::max(1u,uint32_t(std::lround(n*scale)));};
    t.sceneExtent={scaled(extent.width),scaled(extent.height)};
    t.bloomExtent={std::max(1u,(t.sceneExtent.width+3)/4),std::max(1u,(t.sceneExtent.height+3)/4)};
    constexpr auto usage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;
    t.hdr=GpuImage(ctx_,t.sceneExtent.width,t.sceneExtent.height,hdrFormat,usage,VK_IMAGE_ASPECT_COLOR_BIT);
    t.bloomA=GpuImage(ctx_,t.bloomExtent.width,t.bloomExtent.height,hdrFormat,usage,VK_IMAGE_ASPECT_COLOR_BIT);
    t.bloomB=GpuImage(ctx_,t.bloomExtent.width,t.bloomExtent.height,hdrFormat,usage,VK_IMAGE_ASPECT_COLOR_BIT);
    if(!t.sets[0]){
        std::array<VkDescriptorSetLayout,4> layouts{};layouts.fill(setLayout_);
        VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};ai.descriptorPool=pool_;ai.descriptorSetCount=4;ai.pSetLayouts=layouts.data();
        check(vkAllocateDescriptorSets(ctx_.device,&ai,t.sets.data()),"post descriptors");
    }
    std::array<VkImageView,4> first={t.hdr.view,t.bloomA.view,t.bloomB.view,t.hdr.view};
    for(unsigned i=0;i<4;++i){
        VkDescriptorImageInfo im[]={{sampler_,first[i],VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},{sampler_,i==3?t.bloomA.view:first[i],VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}};
        VkWriteDescriptorSet writes[2]={{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET},{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}};
        for(unsigned b=0;b<2;++b){writes[b].dstSet=t.sets[i];writes[b].dstBinding=b;writes[b].descriptorCount=1;writes[b].descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;writes[b].pImageInfo=&im[b];}
        vkUpdateDescriptorSets(ctx_.device,2,writes,0,nullptr);
    }
}
void PostProcessor::beginScene(VkCommandBuffer cb,PostTargets& t)const{writable(cb,t.hdr.image);}
void PostProcessor::sky(VkCommandBuffer cb,VkDescriptorSet scene,VkPipelineLayout layout)const{
    vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,sky_);
    vkCmdBindDescriptorSets(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,layout,0,1,&scene,0,nullptr);
    vkCmdDraw(cb,3,1,0,0);
}
void PostProcessor::draw(VkCommandBuffer cb,VkPipeline pipe,VkDescriptorSet set,Vec4 data)const{
    vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,pipe);vkCmdBindDescriptorSets(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,layout_,0,1,&set,0,nullptr);
    vkCmdPushConstants(cb,layout_,VK_SHADER_STAGE_FRAGMENT_BIT,0,sizeof(data),&data);vkCmdDraw(cb,3,1,0,0);
}
void PostProcessor::beginOutput(VkCommandBuffer cb,PostTargets& t,VkImage output,VkImageView view,VkExtent2D extent,const RenderQuality& q){
    readable(cb,t.hdr.image);
    writable(cb,t.bloomA.image);begin(cb,t.bloomA.view,t.bloomExtent);
    if(q.bloom)draw(cb,extract_,t.sets[0],Vec4(1.05f/q.exposure,.55f/q.exposure,0,0));
    vkCmdEndRendering(cb);readable(cb,t.bloomA.image);
    if(q.bloom){
        writable(cb,t.bloomB.image);begin(cb,t.bloomB.view,t.bloomExtent);
        draw(cb,blur_,t.sets[1],Vec4(1,0,0,0));vkCmdEndRendering(cb);readable(cb,t.bloomB.image);
        // A was sampled in horizontal blur; explicitly order that read before vertical write.
        imageBarrier(cb,t.bloomA.image,VK_IMAGE_ASPECT_COLOR_BIT,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
        begin(cb,t.bloomA.view,t.bloomExtent);draw(cb,blur_,t.sets[2],Vec4(0,1,0,0));vkCmdEndRendering(cb);readable(cb,t.bloomA.image);
    }
    // Acquire semaphore is waited before all commands; final swapchain target is independent of HDR size.
    imageBarrier(cb,output,VK_IMAGE_ASPECT_COLOR_BIT,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,0,VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    begin(cb,view,extent);
    bool srgb=output_==VK_FORMAT_R8G8B8A8_SRGB||output_==VK_FORMAT_B8G8R8A8_SRGB;
    draw(cb,composite_,t.sets[3],Vec4(q.exposure,q.bloom?.16f:0.f,q.fxaa?1.f:0.f,srgb?0.f:1.f));
}
}
