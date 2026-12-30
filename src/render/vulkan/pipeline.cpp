#include "render/vulkan/pipeline.hpp"
#include "assets/asset_store.hpp"
#include "render/hud.hpp"
#include <fstream>
#include <array>
#include <cstddef>
namespace veyra::vk {
Pipeline::~Pipeline(){
    for(auto p:{handle,shadow,hud})if(p)vkDestroyPipeline(ctx.device,p,nullptr);
    if(cache)vkDestroyPipelineCache(ctx.device,cache,nullptr);
    if(shadowSampler)vkDestroySampler(ctx.device,shadowSampler,nullptr);
    if(layout)vkDestroyPipelineLayout(ctx.device,layout,nullptr);
    if(textureLayout)vkDestroyDescriptorSetLayout(ctx.device,textureLayout,nullptr);
    if(frameLayout)vkDestroyDescriptorSetLayout(ctx.device,frameLayout,nullptr);
}
void Pipeline::init(){
    VkDescriptorSetLayoutBinding bindings[]={
        {0,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
        {1,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr}};
    VkDescriptorSetLayoutCreateInfo ci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};ci.bindingCount=2;ci.pBindings=bindings;
    check(vkCreateDescriptorSetLayout(ctx.device,&ci,nullptr,&frameLayout),"frame descriptor layout");
    VkDescriptorSetLayoutBinding textures[4]{};
    for(unsigned i=0;i<4;++i)textures[i]={i,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr};
    ci.bindingCount=4;ci.pBindings=textures;
    check(vkCreateDescriptorSetLayout(ctx.device,&ci,nullptr,&textureLayout),"texture descriptor layout");
    VkDescriptorSetLayout layouts[]={frameLayout,textureLayout};
    VkPushConstantRange push{VK_SHADER_STAGE_FRAGMENT_BIT,0,sizeof(ObjectPush)};
    VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    li.setLayoutCount=2;li.pSetLayouts=layouts;li.pushConstantRangeCount=1;li.pPushConstantRanges=&push;
    check(vkCreatePipelineLayout(ctx.device,&li,nullptr,&layout),"pipeline layout");
    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    si.magFilter=si.minFilter=VK_FILTER_NEAREST;si.mipmapMode=VK_SAMPLER_MIPMAP_MODE_NEAREST;
    si.addressModeU=si.addressModeV=si.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    si.borderColor=VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;si.maxLod=0;
    check(vkCreateSampler(ctx.device,&si,nullptr,&shadowSampler),"shadow sampler");
    VkPipelineCacheCreateInfo pc{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
    check(vkCreatePipelineCache(ctx.device,&pc,nullptr,&cache),"pipeline cache");
}
static VkShaderModule load(Context& ctx,const std::filesystem::path& p){
    std::ifstream f(p,std::ios::binary|std::ios::ate);
    if(!f)throw std::runtime_error("missing shader: "+p.string());
    size_t size=f.tellg();if(!size||size%4)throw std::runtime_error("invalid SPIR-V");
    std::vector<uint32_t> code(size/4);f.seekg(0);f.read(reinterpret_cast<char*>(code.data()),size);
    if(!f)throw std::runtime_error("shader read failed");
    VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};ci.codeSize=size;ci.pCode=code.data();
    VkShaderModule shader{};check(vkCreateShaderModule(ctx.device,&ci,nullptr,&shader),"shader module");return shader;
}
void Pipeline::create(VkFormat color,VkFormat depth,VkFormat shadowDepth,VkFormat hudColor,const std::filesystem::path& shaders){
    for(auto* p:{&handle,&shadow,&hud})if(*p){vkDestroyPipeline(ctx.device,*p,nullptr);*p={};}
    auto make=[&](VkPipeline& output,bool isShadow,bool isHud){
        VkShaderModule vert{},frag{};
        try{
            vert=load(ctx,shaders/(isShadow?"shadow.vert.spv":isHud?"hud.vert.spv":"scene.vert.spv"));
            if(!isShadow)frag=load(ctx,shaders/(isHud?"hud.frag.spv":"scene.frag.spv"));
            VkPipelineShaderStageCreateInfo stages[2]={{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO},{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
            stages[0].stage=VK_SHADER_STAGE_VERTEX_BIT;stages[0].module=vert;stages[0].pName="main";
            stages[1].stage=VK_SHADER_STAGE_FRAGMENT_BIT;stages[1].module=frag;stages[1].pName="main";
            VkVertexInputBindingDescription binds[]={{0,sizeof(Vertex),VK_VERTEX_INPUT_RATE_VERTEX},{1,sizeof(Mat4),VK_VERTEX_INPUT_RATE_INSTANCE}};
            VkVertexInputAttributeDescription attrs[]={
                {0,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(Vertex,position)},
                {1,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(Vertex,normal)},
                {2,0,VK_FORMAT_R32G32_SFLOAT,offsetof(Vertex,uv)},
                {3,1,VK_FORMAT_R32G32B32A32_SFLOAT,0},{4,1,VK_FORMAT_R32G32B32A32_SFLOAT,16},
                {5,1,VK_FORMAT_R32G32B32A32_SFLOAT,32},{6,1,VK_FORMAT_R32G32B32A32_SFLOAT,48}};
            VkVertexInputAttributeDescription shadowAttrs[]={attrs[0],attrs[3],attrs[4],attrs[5],attrs[6]};
            VkVertexInputBindingDescription hudBind{0,sizeof(HudVertex),VK_VERTEX_INPUT_RATE_VERTEX};
            VkVertexInputAttributeDescription hudAttrs[]={{0,0,VK_FORMAT_R32G32_SFLOAT,offsetof(HudVertex,position)},{1,0,VK_FORMAT_R32G32B32A32_SFLOAT,offsetof(HudVertex,color)}};
            VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
            vi.vertexBindingDescriptionCount=isHud?1:2;vi.pVertexBindingDescriptions=isHud?&hudBind:binds;
            vi.vertexAttributeDescriptionCount=isHud?2:isShadow?5:7;vi.pVertexAttributeDescriptions=isHud?hudAttrs:isShadow?shadowAttrs:attrs;
            VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
            VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};vp.viewportCount=1;vp.scissorCount=1;
            VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
            rs.polygonMode=VK_POLYGON_MODE_FILL;rs.cullMode=VK_CULL_MODE_NONE;rs.frontFace=VK_FRONT_FACE_COUNTER_CLOCKWISE;rs.lineWidth=1;
            if(isShadow){rs.depthBiasEnable=VK_TRUE;rs.depthBiasConstantFactor=1.1f;rs.depthBiasSlopeFactor=1.5f;}
            VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};ms.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
            VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
            ds.depthTestEnable=ds.depthWriteEnable=isHud?VK_FALSE:VK_TRUE;ds.depthCompareOp=VK_COMPARE_OP_LESS;
            VkPipelineColorBlendAttachmentState attachment{};attachment.colorWriteMask=0xf;
            if(isHud){
                attachment.blendEnable=VK_TRUE;attachment.srcColorBlendFactor=VK_BLEND_FACTOR_SRC_ALPHA;attachment.dstColorBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
                attachment.colorBlendOp=VK_BLEND_OP_ADD;attachment.srcAlphaBlendFactor=VK_BLEND_FACTOR_ONE;attachment.dstAlphaBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
                attachment.alphaBlendOp=VK_BLEND_OP_ADD;
            }
            VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};blend.attachmentCount=isShadow?0:1;blend.pAttachments=isShadow?nullptr:&attachment;
            VkDynamicState dynamicStates[]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};
            VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};dyn.dynamicStateCount=2;dyn.pDynamicStates=dynamicStates;
            VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};rendering.colorAttachmentCount=isShadow?0:1;
            rendering.pColorAttachmentFormats=isShadow?nullptr:isHud?&hudColor:&color;rendering.depthAttachmentFormat=isShadow?shadowDepth:isHud?VK_FORMAT_UNDEFINED:depth;
            VkGraphicsPipelineCreateInfo ci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};ci.pNext=&rendering;ci.stageCount=isShadow?1:2;ci.pStages=stages;
            ci.pVertexInputState=&vi;ci.pInputAssemblyState=&ia;ci.pViewportState=&vp;ci.pRasterizationState=&rs;ci.pMultisampleState=&ms;
            ci.pDepthStencilState=&ds;ci.pColorBlendState=&blend;ci.pDynamicState=&dyn;ci.layout=layout;
            check(vkCreateGraphicsPipelines(ctx.device,cache,1,&ci,nullptr,&output),"graphics pipeline");
        }catch(...){if(vert)vkDestroyShaderModule(ctx.device,vert,nullptr);if(frag)vkDestroyShaderModule(ctx.device,frag,nullptr);throw;}
        vkDestroyShaderModule(ctx.device,vert,nullptr);if(frag)vkDestroyShaderModule(ctx.device,frag,nullptr);
    };
    make(handle,false,false);make(shadow,true,false);make(hud,false,true);
}
}
