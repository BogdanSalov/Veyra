#include "render/vulkan/swapchain.hpp"
#include <algorithm>
namespace veyra::vk {
void Swapchain::clear()noexcept{
    for(auto s:finished)vkDestroySemaphore(ctx.device,s,nullptr);
    for(auto v:views)vkDestroyImageView(ctx.device,v,nullptr);
    if(handle)vkDestroySwapchainKHR(ctx.device,handle,nullptr);
    handle={};images.clear();views.clear();finished.clear();
}
void Swapchain::create(Window& window){
    clear();
    VkSurfaceCapabilitiesKHR caps{};
    check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(ctx.physical,ctx.surface,&caps),"surface capabilities");
    uint32_t n=0;check(vkGetPhysicalDeviceSurfaceFormatsKHR(ctx.physical,ctx.surface,&n,nullptr),"surface formats");
    std::vector<VkSurfaceFormatKHR> formats(n);
    check(vkGetPhysicalDeviceSurfaceFormatsKHR(ctx.physical,ctx.surface,&n,formats.data()),"surface formats");
    if(formats.empty())throw std::runtime_error("surface has no formats");
    auto selected=formats.front();
    for(auto f:formats)
        if((f.format==VK_FORMAT_B8G8R8A8_SRGB||f.format==VK_FORMAT_R8G8B8A8_SRGB)&&f.colorSpace==VK_COLOR_SPACE_SRGB_NONLINEAR_KHR){selected=f;break;}
    if(selected.format==VK_FORMAT_UNDEFINED)selected.format=VK_FORMAT_B8G8R8A8_SRGB;
    format=selected.format;
    extent=caps.currentExtent;
    if(extent.width==UINT32_MAX){
        auto [w,h]=window.pixelSize();
        extent={std::clamp(uint32_t(std::max(w,1)),caps.minImageExtent.width,caps.maxImageExtent.width),
            std::clamp(uint32_t(std::max(h,1)),caps.minImageExtent.height,caps.maxImageExtent.height)};
    }
    uint32_t count=caps.minImageCount+1;
    if(caps.maxImageCount)count=std::min(count,caps.maxImageCount);
    canCapture=bool(caps.supportedUsageFlags&VK_IMAGE_USAGE_TRANSFER_SRC_BIT)&&
       (format==VK_FORMAT_B8G8R8A8_SRGB||format==VK_FORMAT_R8G8B8A8_SRGB||format==VK_FORMAT_B8G8R8A8_UNORM||format==VK_FORMAT_R8G8B8A8_UNORM);
    VkSwapchainCreateInfoKHR ci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    ci.surface=ctx.surface;ci.minImageCount=count;ci.imageFormat=format;ci.imageColorSpace=selected.colorSpace;
    ci.imageExtent=extent;ci.imageArrayLayers=1;
    ci.imageUsage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|(canCapture?VK_IMAGE_USAGE_TRANSFER_SRC_BIT:0);
    uint32_t families[]={ctx.graphicsFamily,ctx.presentFamily};
    if(families[0]!=families[1]){ci.imageSharingMode=VK_SHARING_MODE_CONCURRENT;ci.queueFamilyIndexCount=2;ci.pQueueFamilyIndices=families;}
    else ci.imageSharingMode=VK_SHARING_MODE_EXCLUSIVE;
    ci.preTransform=caps.currentTransform;
    for(auto a:{VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR,VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR})
        if(caps.supportedCompositeAlpha&a){ci.compositeAlpha=a;break;}
    ci.presentMode=VK_PRESENT_MODE_FIFO_KHR;ci.clipped=VK_TRUE;
    check(vkCreateSwapchainKHR(ctx.device,&ci,nullptr,&handle),"vkCreateSwapchainKHR");
    check(vkGetSwapchainImagesKHR(ctx.device,handle,&n,nullptr),"swapchain images");
    images.resize(n);check(vkGetSwapchainImagesKHR(ctx.device,handle,&n,images.data()),"swapchain images");
    for(auto im:images){
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image=im;vi.viewType=VK_IMAGE_VIEW_TYPE_2D;vi.format=format;
        vi.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
        VkImageView view{};check(vkCreateImageView(ctx.device,&vi,nullptr,&view),"swapchain view");views.push_back(view);
        VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        VkSemaphore sem{};check(vkCreateSemaphore(ctx.device,&si,nullptr,&sem),"present semaphore");finished.push_back(sem);
    }
}
}
