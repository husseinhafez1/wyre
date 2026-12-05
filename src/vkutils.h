#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>
#include <array>
#include <cassert>
#include <iostream>

#include <volk.h>
#include <vulkan/vulkan_core.h>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wnullability-extension"
#endif
#include <vk_mem_alloc.h>
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#include <VkBootstrap.h>
#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#include "utils.h"

#define VK_CHECK(x) \
    do { \
        VkResult err = x; \
        assert(err == VK_SUCCESS); \
    } while (0)

constexpr int MAX_FRAMES_IN_FLIGHT = 2;
constexpr VkFormat TEXTURE_FORMAT = VK_FORMAT_R8G8B8A8_SRGB;

extern bool g_framebuffer_resized;
void framebuffer_resize_callback(GLFWwindow*, int, int);

struct FrameData {
    VkCommandBuffer command_buffer = VK_NULL_HANDLE;
    VkSemaphore image_available    = VK_NULL_HANDLE;
    VkFence in_flight              = VK_NULL_HANDLE;
};

struct SwapchainImageData {
    VkImage image               = VK_NULL_HANDLE;
    VkImageView view            = VK_NULL_HANDLE;
    VkSemaphore render_finished = VK_NULL_HANDLE;
};

struct UniformBufferObject {
    glm::mat4 model;
    glm::mat4 view;
    glm::mat4 proj;
};

static_assert(sizeof(UniformBufferObject) == 192);
static_assert(offsetof(UniformBufferObject, model) == 0);
static_assert(offsetof(UniformBufferObject, view) == 64);
static_assert(offsetof(UniformBufferObject, proj) == 128);

// INSTANCE / DEVICE
vkb::Instance create_instance();
vkb::PhysicalDevice create_physical_device(vkb::Instance instance, VkSurfaceKHR surface);
vkb::Device create_device(vkb::PhysicalDevice physical_device);
int get_queues(vkb::Device device, VkQueue& gq, VkQueue& pq);
VmaAllocator create_allocator(vkb::Instance instance, vkb::PhysicalDevice physical_device, vkb::Device device);

// WINDOW / SURFACE
GLFWwindow* create_window_glfw(const char* name = "", bool resize = true);
void destroy_window_glfw(GLFWwindow* window);
VkSurfaceKHR create_surface_glfw(VkInstance instance, GLFWwindow* window, VkAllocationCallbacks* allocator = nullptr);

// SWAPCHAIN
VkExtent2D choose_swap_extent(const VkSurfaceCapabilitiesKHR& capabilities, GLFWwindow* window);
uint32_t choose_swap_image_count(const VkSurfaceCapabilitiesKHR& capabilities);
int create_swapchain(vkb::Device device, vkb::Swapchain& swapchain, GLFWwindow* window);
bool create_swapchain_image_data(VmaAllocator allocator, vkb::Swapchain& swapchain, VkSampleCountFlagBits msaa, const vkb::DispatchTable& disp, VkImage& msaa_image, VmaAllocation& msaa_allocation, VkImageView& msaa_view, std::vector<SwapchainImageData>& sc_images);
void destroy_swapchain_image_data(VmaAllocator allocator, const vkb::DispatchTable& disp, std::vector<SwapchainImageData>& sc_images, VkImage& msaa_image, VmaAllocation& msaa_allocation, VkImageView& msaa_view);
int recreate_swapchain(VmaAllocator allocator, vkb::Device device, vkb::Swapchain& swapchain, GLFWwindow* window, VkSampleCountFlagBits msaa, VkFormat depth_format, const vkb::DispatchTable& disp, std::vector<SwapchainImageData>& sc_images, VkImage& msaa_image, VmaAllocation& msaa_allocation, VkImageView& msaa_view, VkImage& depth_image, VmaAllocation& depth_allocation, VkImageView& depth_view);

// DESCRIPTOR SETS / PIPELINE
VkDescriptorSetLayout create_descriptor_set_layout(const vkb::DispatchTable& disp);
VkPipeline create_graphics_pipeline(vkb::Swapchain swapchain, vkb::DispatchTable disp, VkSampleCountFlagBits msaa, VkFormat depth_format, VkDescriptorSetLayout descriptor_set_layout, VkPipelineLayout& pipeline_layout);
VkDescriptorPool create_descriptor_pool(const vkb::DispatchTable& disp);
bool create_descriptor_sets(const vkb::DispatchTable& disp, VkDescriptorPool descriptor_pool, VkDescriptorSetLayout descriptor_set_layout, const std::vector<VkBuffer>& uniform_buffers, VkImageView texture_image_view, VkSampler texture_sampler, std::vector<VkDescriptorSet>& descriptor_sets);

// COMMANDS AND SYNCHRONIZATION
VkCommandPool create_command_pool(vkb::Device device, vkb::DispatchTable disp);
std::vector<FrameData> create_frame_data(VkCommandPool command_pool, vkb::DispatchTable disp);
bool begin_single_time_commands(const vkb::DispatchTable& disp, VkCommandPool command_pool, VkCommandBuffer& command_buffer);
bool end_single_time_commands(const vkb::DispatchTable& disp, VkCommandPool command_pool, VkQueue graphics_queue, VkCommandBuffer command_buffer);
void abort_single_time_commands(const vkb::DispatchTable& disp, VkCommandPool command_pool, VkCommandBuffer& command_buffer);

// BUFFERS
bool create_buffer(VmaAllocator allocator, VkDeviceSize size, VkBufferUsageFlags usage, const VmaAllocationCreateInfo& alloc_info, VkBuffer& buffer, VmaAllocation& allocation, VmaAllocationInfo* allocation_info = nullptr);
bool create_image(VmaAllocator allocator, uint32_t width, uint32_t height, VkFormat format, VkImageTiling tiling, VkImageUsageFlags usage, VkImage& image, VmaAllocation& allocation, VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT);
bool create_image_view(const vkb::DispatchTable& disp, VkImage image, VkFormat format, VkImageAspectFlags aspect_flags, VkImageView& image_view);
bool transition_image_layout(const vkb::DispatchTable& disp, VkCommandBuffer command_buffer, VkImage image, VkImageLayout old_layout, VkImageLayout new_layout, VkImageAspectFlags aspect_flags);
void copy_buffer_to_image(const vkb::DispatchTable& disp, VkCommandBuffer command_buffer, VkBuffer buffer, VkImage image, uint32_t width, uint32_t height);
bool copy_buffer(const vkb::DispatchTable& disp, VkCommandPool command_pool, VkQueue graphics_queue, VkBuffer src_buffer, VkBuffer dst_buffer, VkDeviceSize size);

// TEXTURE
bool create_texture_image(VmaAllocator allocator, const vkb::DispatchTable& disp, VkCommandPool command_pool, VkQueue graphics_queue, const char* path, VkImage& texture_image, VmaAllocation& texture_image_allocation);
bool create_texture_image_view(const vkb::DispatchTable& disp, VkImage texture_image, VkImageView& texture_image_view);
VkSampler create_texture_sampler(const vkb::PhysicalDevice& physical_device, const vkb::DispatchTable& disp);
void destroy_texture_image(VmaAllocator allocator, VkImage& texture_image, VmaAllocation& texture_image_allocation);

// GEOMETRY
bool create_vertex_buffer(VmaAllocator allocator, const vkb::DispatchTable& disp, VkCommandPool command_pool, VkQueue graphics_queue, const std::vector<Vertex>& vertex_data, VkBuffer& vertex_buffer, VmaAllocation& vertex_buffer_allocation);
bool create_index_buffer(VmaAllocator allocator, const vkb::DispatchTable& disp, VkCommandPool command_pool, VkQueue graphics_queue, const std::vector<uint32_t>& index_data, VkBuffer& index_buffer, VmaAllocation& index_buffer_allocation);
void destroy_vertex_buffer(VmaAllocator allocator, VkBuffer& vertex_buffer, VmaAllocation& vertex_buffer_allocation);
void destroy_index_buffer(VmaAllocator allocator, VkBuffer& index_buffer, VmaAllocation& index_buffer_allocation);
bool create_uniform_buffers(VmaAllocator allocator, std::vector<VkBuffer>& uniform_buffers, std::vector<VmaAllocation>& uniform_buffer_allocations, std::vector<void*>& uniform_buffers_mapped);
void destroy_uniform_buffers(VmaAllocator allocator, std::vector<VkBuffer>& uniform_buffers, std::vector<VmaAllocation>& uniform_buffer_allocations);
void update_uniform_buffer(uint32_t current_frame, VmaAllocator allocator, const std::vector<VmaAllocation>& uniform_buffer_allocations, const std::vector<void*>& uniform_buffers_mapped, VkExtent2D extent);

// DEPTH / MSAA
VkFormat find_supported_format(VkPhysicalDevice physical_device, const std::vector<VkFormat>& candidates, VkImageTiling tiling, VkFormatFeatureFlags features);
VkFormat find_depth_format(VkPhysicalDevice physical_device);
bool create_depth_resources(VmaAllocator allocator, const vkb::Swapchain& swapchain, VkSampleCountFlagBits msaa, const vkb::DispatchTable& disp, VkFormat depth_format, VkImage& depth_image, VmaAllocation& depth_allocation, VkImageView& depth_view);
void destroy_depth_resources(VmaAllocator allocator, const vkb::DispatchTable& disp, VkImage& depth_image, VmaAllocation& depth_allocation, VkImageView& depth_view);
VkSampleCountFlagBits pick_msaa_sample_count(vkb::PhysicalDevice physical_device);
bool create_msaa_resources(VmaAllocator allocator, const vkb::Swapchain& swapchain, VkSampleCountFlagBits msaa, const vkb::DispatchTable& disp, VkImage& msaa_image, VmaAllocation& msaa_allocation, VkImageView& msaa_view);
void destroy_msaa_resources(VmaAllocator allocator, const vkb::DispatchTable& disp, VkImage& msaa_image, VmaAllocation& msaa_allocation, VkImageView& msaa_view);

// RENDERING
int record_command_buffer(const vkb::DispatchTable& disp, VkCommandBuffer command_buffer, VkPipeline graphics_pipeline, VkPipelineLayout pipeline_layout, VkDescriptorSet descriptor_set, VkBuffer vertex_buffer, VkBuffer index_buffer, uint32_t index_count, VkExtent2D extent, const std::vector<SwapchainImageData>& swapchain_images, VkImage msaa_image, VkImageView msaa_view, VkImage depth_image, VkImageView depth_view, uint32_t image_index);
int draw_frame(const vkb::DispatchTable& disp, vkb::Swapchain& swapchain, std::vector<FrameData>& frames, std::vector<SwapchainImageData>& sc_images, uint32_t& current_frame, VkQueue gq, VkQueue pq, VkPipeline graphics_pipeline, VkPipelineLayout pipeline_layout, const std::vector<VkDescriptorSet>& descriptor_sets, VkBuffer vertex_buffer, VkBuffer index_buffer, uint32_t index_count, VmaAllocator allocator, const std::vector<VmaAllocation>& uniform_buffer_allocations, const std::vector<void*>& uniform_buffers_mapped, VkImage msaa_image, VkImageView msaa_view, VkImage depth_image, VkImageView depth_view);

void cleanup(VmaAllocator allocator, vkb::Device device, vkb::Swapchain& swapchain, vkb::Instance instance, VkSurfaceKHR surface, GLFWwindow* window, const vkb::DispatchTable& disp, std::vector<FrameData>& frames, VkCommandPool command_pool, VkPipeline graphics_pipeline, VkDescriptorSetLayout& descriptor_set_layout, VkPipelineLayout& pipeline_layout, VkDescriptorPool& descriptor_pool, VkBuffer& vertex_buffer, VmaAllocation& vertex_buffer_allocation, VkBuffer& index_buffer, VmaAllocation& index_buffer_allocation, VkImage& texture_image, VmaAllocation& texture_image_allocation, VkImageView& texture_image_view, VkSampler& texture_sampler, std::vector<VkBuffer>& uniform_buffers, std::vector<VmaAllocation>& uniform_buffer_allocations, std::vector<SwapchainImageData>& sc_images, VkImage& msaa_image, VmaAllocation& msaa_allocation, VkImageView& msaa_view, VkImage& depth_image, VmaAllocation& depth_allocation, VkImageView& depth_view);