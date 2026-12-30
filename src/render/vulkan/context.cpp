#include "render/vulkan/context.hpp"
#include <algorithm>
#include <cstring>
#include <iostream>
#include <optional>
#include <vector>
namespace veyra::vk {
static VKAPI_ATTR VkBool32 VKAPI_CALL callback(
    VkDebugUtilsMessageSeverityFlagBitsEXT severity,VkDebugUtilsMessageTypeFlagsEXT,
    const VkDebugUtilsMessengerCallbackDataEXT* data,void* userdata){
    if(severity&VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT)
        ++static_cast<Context*>(userdata)->validationErrors;
    std::cerr<<"[Vulkan] "<<data->pMessage<<"\n";return VK_FALSE;
}
static bool layerAvailable(const char* name){
    uint32_t n=0;vkEnumerateInstanceLayerProperties(&n,nullptr);
    std::vector<VkLayerProperties> p(n);vkEnumerateInstanceLayerProperties(&n,p.data());
    return std::any_of(p.begin(),p.end(),[&](auto& l){return std::strcmp(l.layerName,name)==0;});
}
Context::Context(Window& w,bool validate){
  try{
    validation=validate;
    const char* layer="VK_LAYER_KHRONOS_validation";
    if(validate&&!layerAvailable(layer))throw std::runtime_error("Requested Vulkan validation layer is not installed");
    auto extensions=w.instanceExtensions();
    if(validate)extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    uint32_t loaderVersion=VK_API_VERSION_1_0;
    check(vkEnumerateInstanceVersion(&loaderVersion),"Vulkan loader version");
    if(loaderVersion<VK_API_VERSION_1_4)throw std::runtime_error("Veyra requires a Vulkan 1.4 loader");
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName="Veyra";app.applicationVersion=VK_MAKE_API_VERSION(0,0,3,0);
    app.pEngineName="Veyra Engine";app.apiVersion=VK_API_VERSION_1_4;
    VkDebugUtilsMessengerCreateInfoEXT debugInfo{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
    debugInfo.messageSeverity=VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT|VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    debugInfo.messageType=VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT|VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT|VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
    debugInfo.pfnUserCallback=callback;debugInfo.pUserData=this;
    VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    info.pApplicationInfo=&app;info.enabledExtensionCount=extensions.size();info.ppEnabledExtensionNames=extensions.data();
    if(validate){info.enabledLayerCount=1;info.ppEnabledLayerNames=&layer;info.pNext=&debugInfo;}
    check(vkCreateInstance(&info,nullptr,&instance),"vkCreateInstance");
    if(validate){
        auto create=reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(vkGetInstanceProcAddr(instance,"vkCreateDebugUtilsMessengerEXT"));
        if(create)check(create(instance,&debugInfo,nullptr,&debug),"debug messenger");
    }
    surface=w.surface(instance);
    uint32_t n=0;check(vkEnumeratePhysicalDevices(instance,&n,nullptr),"enumerate GPUs");
    std::vector<VkPhysicalDevice> devices(n);check(vkEnumeratePhysicalDevices(instance,&n,devices.data()),"enumerate GPUs");
    int best=-1;
    for(auto gpu:devices){
        VkPhysicalDeviceProperties props{};vkGetPhysicalDeviceProperties(gpu,&props);
        if(props.apiVersion<VK_API_VERSION_1_4)continue;
        VkPhysicalDeviceVulkan13Features v13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
        VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};features.pNext=&v13;
        vkGetPhysicalDeviceFeatures2(gpu,&features);
        if(!v13.dynamicRendering||!v13.synchronization2)continue;
        bool sampledDepth=false;
        for(auto fmt:{VK_FORMAT_D32_SFLOAT,VK_FORMAT_D16_UNORM}){
            VkFormatProperties fp{};vkGetPhysicalDeviceFormatProperties(gpu,fmt,&fp);
            auto required=VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT|VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
            sampledDepth|=(fp.optimalTilingFeatures&required)==required;
        }
        if(!sampledDepth)continue;
        uint32_t en=0;vkEnumerateDeviceExtensionProperties(gpu,nullptr,&en,nullptr);
        std::vector<VkExtensionProperties> ex(en);vkEnumerateDeviceExtensionProperties(gpu,nullptr,&en,ex.data());
        if(!std::any_of(ex.begin(),ex.end(),[](auto& e){return std::strcmp(e.extensionName,VK_KHR_SWAPCHAIN_EXTENSION_NAME)==0;}))continue;
        uint32_t qn=0;vkGetPhysicalDeviceQueueFamilyProperties(gpu,&qn,nullptr);
        std::vector<VkQueueFamilyProperties> q(qn);vkGetPhysicalDeviceQueueFamilyProperties(gpu,&qn,q.data());
        std::optional<uint32_t> g,p;
        for(uint32_t i=0;i<qn;++i){
            VkBool32 supported=0;vkGetPhysicalDeviceSurfaceSupportKHR(gpu,i,surface,&supported);
            bool graphical=q[i].queueCount&&(q[i].queueFlags&VK_QUEUE_GRAPHICS_BIT);
            if(graphical&&supported){g=p=i;break;}
            if(graphical&&!g)g=i;
            if(supported&&q[i].queueCount&&!p)p=i;
        }
        if(!g||!p)continue;
        uint32_t formats=0,modes=0;
        vkGetPhysicalDeviceSurfaceFormatsKHR(gpu,surface,&formats,nullptr);
        vkGetPhysicalDeviceSurfacePresentModesKHR(gpu,surface,&modes,nullptr);
        if(!formats||!modes)continue;
        int score=props.deviceType==VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU?300:
            props.deviceType==VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU?200:50;
        if(*g==*p)score+=20;
        if(score>best){best=score;physical=gpu;properties=props;graphicsFamily=*g;presentFamily=*p;}
    }
    if(!physical)throw std::runtime_error("No Vulkan 1.4 device with dynamic rendering, synchronization2 and presentation");
    float priority=1;
    std::vector<VkDeviceQueueCreateInfo> queueInfos;
    for(auto q:{graphicsFamily,presentFamily}){
        if(!queueInfos.empty()&&queueInfos.front().queueFamilyIndex==q)continue;
        VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        qi.queueFamilyIndex=q;qi.queueCount=1;qi.pQueuePriorities=&priority;queueInfos.push_back(qi);
    }
    VkPhysicalDeviceVulkan13Features f13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    f13.dynamicRendering=VK_TRUE;f13.synchronization2=VK_TRUE;
    const char* devExt=VK_KHR_SWAPCHAIN_EXTENSION_NAME;
    VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    di.pNext=&f13;di.queueCreateInfoCount=queueInfos.size();di.pQueueCreateInfos=queueInfos.data();
    di.enabledExtensionCount=1;di.ppEnabledExtensionNames=&devExt;
    check(vkCreateDevice(physical,&di,nullptr,&device),"vkCreateDevice");
    vkGetDeviceQueue(device,graphicsFamily,0,&graphics);vkGetDeviceQueue(device,presentFamily,0,&present);
    VmaAllocatorCreateInfo ai{};ai.instance=instance;ai.physicalDevice=physical;ai.device=device;ai.vulkanApiVersion=VK_API_VERSION_1_4;
    check(vmaCreateAllocator(&ai,&allocator),"vmaCreateAllocator");
    VkCommandPoolCreateInfo cp{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    cp.queueFamilyIndex=graphicsFamily;cp.flags=VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    check(vkCreateCommandPool(device,&cp,nullptr,&uploadPool),"upload command pool");
    std::cout<<"Vulkan GPU: "<<properties.deviceName<<" | API "<<VK_API_VERSION_MAJOR(properties.apiVersion)<<"."<<VK_API_VERSION_MINOR(properties.apiVersion)<<"."<<VK_API_VERSION_PATCH(properties.apiVersion)<<"\n";
  }catch(...){destroy();throw;}
}
Context::~Context(){destroy();}
void Context::destroy()noexcept{
    if(device)vkDeviceWaitIdle(device);
    if(uploadPool)vkDestroyCommandPool(device,uploadPool,nullptr);
    if(allocator)vmaDestroyAllocator(allocator);
    if(device)vkDestroyDevice(device,nullptr);
    if(surface)vkDestroySurfaceKHR(instance,surface,nullptr);
    if(debug){
        auto fn=reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(vkGetInstanceProcAddr(instance,"vkDestroyDebugUtilsMessengerEXT"));
        if(fn)fn(instance,debug,nullptr);
    }
    if(instance)vkDestroyInstance(instance,nullptr);
}
VkFormat Context::depthFormat()const{
    for(auto format:{VK_FORMAT_D32_SFLOAT,VK_FORMAT_D16_UNORM}){
        VkFormatProperties p{};vkGetPhysicalDeviceFormatProperties(physical,format,&p);
        if(p.optimalTilingFeatures&VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT)return format;
    }
    throw std::runtime_error("No supported depth format");
}
void Context::submitImmediate(const std::function<void(VkCommandBuffer)>& fn){
    VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ai.commandPool=uploadPool;ai.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;ai.commandBufferCount=1;
    VkCommandBuffer cb{};check(vkAllocateCommandBuffers(device,&ai,&cb),"allocate upload command");
    VkFence fence{};
    try{
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};bi.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        check(vkBeginCommandBuffer(cb,&bi),"begin upload");
        fn(cb);check(vkEndCommandBuffer(cb),"end upload");
        VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};check(vkCreateFence(device,&fi,nullptr,&fence),"upload fence");
        VkCommandBufferSubmitInfo cbi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};cbi.commandBuffer=cb;
        VkSubmitInfo2 si{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};si.commandBufferInfoCount=1;si.pCommandBufferInfos=&cbi;
        check(vkQueueSubmit2(graphics,1,&si,fence),"submit upload");
        check(vkWaitForFences(device,1,&fence,VK_TRUE,UINT64_MAX),"wait upload");
    }catch(...){if(fence)vkDestroyFence(device,fence,nullptr);vkFreeCommandBuffers(device,uploadPool,1,&cb);throw;}
    vkDestroyFence(device,fence,nullptr);vkFreeCommandBuffers(device,uploadPool,1,&cb);
}
}
