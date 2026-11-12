#include "vulkan/vulkan.hpp"
#include <vector>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <vulkan/vulkan.hpp>

#include <iostream>
#include <cassert>

#define VK_CHECK(x) \
    do { \
        vk::Result err = x; \
        assert(err == vk::Result::eSuccess); \
    } while (0)



vk::PhysicalDevice pickPhysicalDevice(const std::vector<vk::PhysicalDevice>& physicalDevices) {
    for (auto& device : physicalDevices) {
        vk::PhysicalDeviceProperties properties = device.getProperties();
        if (properties.deviceType == vk::PhysicalDeviceType::eDiscreteGpu) {
            std::cout << "Picked discrete GPU: " << properties.deviceName << std::endl;
            return device;
        }
    }
    if (physicalDevices.empty()) {
        std::cerr << "No physical devices found!" << std::endl;
        return VK_NULL_HANDLE;
    }
    std::cout << "Picked first physical device: " << physicalDevices[0].getProperties().deviceName << std::endl;
    return physicalDevices[0];
}

vk::Instance createInstance() {
    // Should probably check if 1.4 is available via vkEnumerateInstanceVersion.
    vk::ApplicationInfo appInfo = {};
    appInfo.apiVersion = VK_API_VERSION_1_4;

    // Enable validation layers for debugging.
    // Should enable it in debug builds only but for now it is always enabled.
    const char* debugLayers[] = {
        "VK_LAYER_KHRONOS_validation"
    };

    vk::InstanceCreateInfo createInfo = {};
    createInfo.pApplicationInfo = &appInfo;
    createInfo.enabledLayerCount = sizeof(debugLayers) / sizeof(debugLayers[0]);
    createInfo.ppEnabledLayerNames = debugLayers;

    const char* extensions[] = {
        VK_KHR_SURFACE_EXTENSION_NAME,
        VK_EXT_DEBUG_UTILS_EXTENSION_NAME
    };

    createInfo.enabledExtensionCount = sizeof(extensions) / sizeof(extensions[0]);
    createInfo.ppEnabledExtensionNames = extensions;

    vk::Instance instance = nullptr;
    // probably shouldn't assert here as this can fail if the user doesn't have a vulkan driver installed.
    VK_CHECK(vk::createInstance(&createInfo, nullptr, &instance));

    return instance;
}

int main() {

    std::cout << "Hello wyre!" << std::endl;

    int rc = glfwInit();
    assert(rc == GLFW_TRUE);

    vk::Instance instance = createInstance();

    std::vector<vk::PhysicalDevice> physicalDevices = instance.enumeratePhysicalDevices();

    vk::PhysicalDevice physicalDevice = pickPhysicalDevice(physicalDevices);
    assert(physicalDevice);

    float queuePriorities[] = { 1.0f };

    // std::vector<vk::QueueFamilyProperties> queueFamilyProperties = physicalDevice.getQueueFamilyProperties();

    vk::DeviceQueueCreateInfo queueCreateInfo = {};
    queueCreateInfo.queueFamilyIndex = 0; // needs to be computed from queue properties.
    queueCreateInfo.queueCount = 1;
    queueCreateInfo.pQueuePriorities = queuePriorities;

    vk::DeviceCreateInfo createInfo = {};
    createInfo.queueCreateInfoCount = 1;
    createInfo.pQueueCreateInfos = &queueCreateInfo;

    vk::Device device;
    VK_CHECK(physicalDevice.createDevice(&createInfo, nullptr, &device));

    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);

    GLFWwindow* window = glfwCreateWindow(1024, 768, "wyre", NULL, NULL);
    assert(window);

    while (!glfwWindowShouldClose(window)) {

        glfwPollEvents();
    }

    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
