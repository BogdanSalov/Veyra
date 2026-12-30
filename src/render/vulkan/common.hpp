#pragma once
#include <vulkan/vulkan.h>
#include <stdexcept>
#include <string>
namespace veyra::vk {
inline void check(VkResult r,const char* operation){
    if(r!=VK_SUCCESS)throw std::runtime_error(std::string(operation)+" failed: VkResult="+std::to_string(int(r)));
}
}
