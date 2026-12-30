#pragma once
#include "render/vulkan/context.hpp"
#include <vector>
namespace veyra::vk {
struct Swapchain {
    Context& ctx;
    VkSwapchainKHR handle{};
    VkFormat format{};
    VkExtent2D extent{};
    bool canCapture=false;
    std::vector<VkImage> images;
    std::vector<VkImageView> views;
    // Present-wait semaphore belongs to swapchain image, not frame.
    std::vector<VkSemaphore> finished;
    explicit Swapchain(Context& c):ctx(c){}
    ~Swapchain(){clear();}
    void create(Window& window);
    void clear()noexcept;
};
}
