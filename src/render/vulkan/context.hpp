#pragma once
#include "render/vulkan/common.hpp"
#include "platform/window.hpp"
#include <vk_mem_alloc.h>
#include <functional>
#include <atomic>
namespace veyra::vk {
struct Context {
    VkInstance instance{};
    VkDebugUtilsMessengerEXT debug{};
    VkSurfaceKHR surface{};
    VkPhysicalDevice physical{};
    VkDevice device{};
    VkQueue graphics{},present{};
    uint32_t graphicsFamily{},presentFamily{};
    VmaAllocator allocator{};
    VkCommandPool uploadPool{};
    VkPhysicalDeviceProperties properties{};
    bool validation=false;
    std::atomic<unsigned> validationErrors{0};
    Context(Window& window,bool validate);
    ~Context();
    Context(const Context&)=delete;
    void submitImmediate(const std::function<void(VkCommandBuffer)>& fn);
    VkFormat depthFormat()const;
private:
    void destroy()noexcept;
};
}
