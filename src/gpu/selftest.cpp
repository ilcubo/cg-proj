#include "gpu/selftest.hpp"

#include "gpu/context.hpp"
#include "gpu/timer.hpp"

#include <ckmpm/shaders.hpp>

#include <cstdint>
#include <cstdio>
#include <exception>
#include <format>
#include <print>
#include <stdexcept>

namespace ckmpm {

namespace {

constexpr uint32_t kCount = 1'048'576;
constexpr uint32_t kLocalSize = 64; // shaders/selftest.comp local_size_x
constexpr VkDeviceSize kBytes = VkDeviceSize{kCount} * sizeof(uint32_t);

void check(VkResult r, const char *what) {
    if (r != VK_SUCCESS) {
        throw std::runtime_error(std::format("{} failed ({})", what, vk_result_name(r)));
    }
}

struct Buffer {
    VmaAllocator allocator = VK_NULL_HANDLE;
    VkBuffer buffer = VK_NULL_HANDLE;
    VmaAllocation allocation = VK_NULL_HANDLE;
    VmaAllocationInfo info{};

    Buffer(VmaAllocator a, VkBufferUsageFlags usage, VmaAllocationCreateFlags flags)
        : allocator(a) {
        VkBufferCreateInfo buffer_info{};
        buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        buffer_info.size = kBytes;
        buffer_info.usage = usage;
        VmaAllocationCreateInfo alloc_info{};
        alloc_info.usage = VMA_MEMORY_USAGE_AUTO;
        alloc_info.flags = flags;
        check(vmaCreateBuffer(allocator, &buffer_info, &alloc_info, &buffer, &allocation, &info),
              "vmaCreateBuffer");
    }
    ~Buffer() { vmaDestroyBuffer(allocator, buffer, allocation); }
    Buffer(const Buffer &) = delete;
    Buffer &operator=(const Buffer &) = delete;
};

// Everything the dispatch needs, destroyed in reverse order (null handles are ignored by
// vkDestroy*).
struct Resources {
    VkDevice device;
    VkShaderModule shader = VK_NULL_HANDLE;
    VkDescriptorSetLayout set_layout = VK_NULL_HANDLE;
    VkPipelineLayout pipeline_layout = VK_NULL_HANDLE;
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkDescriptorPool descriptor_pool = VK_NULL_HANDLE;
    VkCommandPool command_pool = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;

    explicit Resources(VkDevice d) : device(d) {}
    ~Resources() {
        vkDestroyFence(device, fence, nullptr);
        vkDestroyCommandPool(device, command_pool, nullptr);
        vkDestroyDescriptorPool(device, descriptor_pool, nullptr);
        vkDestroyPipeline(device, pipeline, nullptr);
        vkDestroyPipelineLayout(device, pipeline_layout, nullptr);
        vkDestroyDescriptorSetLayout(device, set_layout, nullptr);
        vkDestroyShaderModule(device, shader, nullptr);
    }
    Resources(const Resources &) = delete;
    Resources &operator=(const Resources &) = delete;
};

// Returns the number of wrong elements and the "selftest_fill" time in ms.
std::pair<uint32_t, double> run_fill(GpuContext &ctx) {
    const VkDevice device = ctx.device();
    Resources res(device);

    const Buffer gpu(ctx.allocator(),
                     VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, 0);
    const Buffer readback(ctx.allocator(), VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                          VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT |
                              VMA_ALLOCATION_CREATE_MAPPED_BIT);

    const auto spirv = shaders::selftest_comp;
    VkShaderModuleCreateInfo shader_info{};
    shader_info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    shader_info.codeSize = spirv.size_bytes();
    shader_info.pCode = spirv.data();
    check(vkCreateShaderModule(device, &shader_info, nullptr, &res.shader), "vkCreateShaderModule");

    VkDescriptorSetLayoutBinding binding{};
    binding.binding = 0;
    binding.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    binding.descriptorCount = 1;
    binding.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    VkDescriptorSetLayoutCreateInfo set_layout_info{};
    set_layout_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    set_layout_info.bindingCount = 1;
    set_layout_info.pBindings = &binding;
    check(vkCreateDescriptorSetLayout(device, &set_layout_info, nullptr, &res.set_layout),
          "vkCreateDescriptorSetLayout");

    const VkPushConstantRange push_range{
        .stageFlags = VK_SHADER_STAGE_COMPUTE_BIT, .offset = 0, .size = sizeof(uint32_t)};
    VkPipelineLayoutCreateInfo layout_info{};
    layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layout_info.setLayoutCount = 1;
    layout_info.pSetLayouts = &res.set_layout;
    layout_info.pushConstantRangeCount = 1;
    layout_info.pPushConstantRanges = &push_range;
    check(vkCreatePipelineLayout(device, &layout_info, nullptr, &res.pipeline_layout),
          "vkCreatePipelineLayout");

    VkComputePipelineCreateInfo pipeline_info{};
    pipeline_info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    pipeline_info.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    pipeline_info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    pipeline_info.stage.module = res.shader;
    pipeline_info.stage.pName = "main";
    pipeline_info.layout = res.pipeline_layout;
    check(
        vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &pipeline_info, nullptr, &res.pipeline),
        "vkCreateComputePipelines");

    const VkDescriptorPoolSize pool_size{.type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                                         .descriptorCount = 1};
    VkDescriptorPoolCreateInfo pool_info{};
    pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pool_info.maxSets = 1;
    pool_info.poolSizeCount = 1;
    pool_info.pPoolSizes = &pool_size;
    check(vkCreateDescriptorPool(device, &pool_info, nullptr, &res.descriptor_pool),
          "vkCreateDescriptorPool");

    VkDescriptorSet set = VK_NULL_HANDLE;
    VkDescriptorSetAllocateInfo set_info{};
    set_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    set_info.descriptorPool = res.descriptor_pool;
    set_info.descriptorSetCount = 1;
    set_info.pSetLayouts = &res.set_layout;
    check(vkAllocateDescriptorSets(device, &set_info, &set), "vkAllocateDescriptorSets");
    const VkDescriptorBufferInfo buffer_desc{
        .buffer = gpu.buffer, .offset = 0, .range = VK_WHOLE_SIZE};
    VkWriteDescriptorSet write{};
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = set;
    write.dstBinding = 0;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    write.pBufferInfo = &buffer_desc;
    vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);

    VkCommandPoolCreateInfo command_pool_info{};
    command_pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    command_pool_info.queueFamilyIndex = ctx.queue_family();
    check(vkCreateCommandPool(device, &command_pool_info, nullptr, &res.command_pool),
          "vkCreateCommandPool");
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkCommandBufferAllocateInfo cmd_info{};
    cmd_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cmd_info.commandPool = res.command_pool;
    cmd_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cmd_info.commandBufferCount = 1;
    check(vkAllocateCommandBuffers(device, &cmd_info, &cmd), "vkAllocateCommandBuffers");

    VkFenceCreateInfo fence_info{};
    fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    check(vkCreateFence(device, &fence_info, nullptr, &res.fence), "vkCreateFence");

    GpuTimer timer(ctx, 1);

    VkCommandBufferBeginInfo begin_info{};
    begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    check(vkBeginCommandBuffer(cmd, &begin_info), "vkBeginCommandBuffer");

    timer.reset(cmd);
    const uint32_t scope = timer.begin(cmd, "selftest_fill");
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, res.pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, res.pipeline_layout, 0, 1, &set, 0,
                            nullptr);
    const uint32_t count = kCount;
    vkCmdPushConstants(cmd, res.pipeline_layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(count),
                       &count);
    vkCmdDispatch(cmd, (kCount + kLocalSize - 1) / kLocalSize, 1, 1);
    timer.end(cmd, scope);

    VkBufferMemoryBarrier2 to_copy{};
    to_copy.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
    to_copy.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    to_copy.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    to_copy.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    to_copy.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
    to_copy.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    to_copy.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    to_copy.buffer = gpu.buffer;
    to_copy.size = VK_WHOLE_SIZE;
    VkDependencyInfo dep{};
    dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dep.bufferMemoryBarrierCount = 1;
    dep.pBufferMemoryBarriers = &to_copy;
    vkCmdPipelineBarrier2(cmd, &dep);

    const VkBufferCopy region{.srcOffset = 0, .dstOffset = 0, .size = kBytes};
    vkCmdCopyBuffer(cmd, gpu.buffer, readback.buffer, 1, &region);

    VkBufferMemoryBarrier2 to_host = to_copy;
    to_host.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    to_host.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    to_host.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    to_host.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    to_host.buffer = readback.buffer;
    dep.pBufferMemoryBarriers = &to_host;
    vkCmdPipelineBarrier2(cmd, &dep);

    check(vkEndCommandBuffer(cmd), "vkEndCommandBuffer");

    VkCommandBufferSubmitInfo cmd_submit{};
    cmd_submit.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO;
    cmd_submit.commandBuffer = cmd;
    VkSubmitInfo2 submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
    submit.commandBufferInfoCount = 1;
    submit.pCommandBufferInfos = &cmd_submit;
    check(vkQueueSubmit2(ctx.queue(), 1, &submit, res.fence), "vkQueueSubmit2");
    check(vkWaitForFences(device, 1, &res.fence, VK_TRUE, UINT64_MAX), "vkWaitForFences");

    check(vmaInvalidateAllocation(ctx.allocator(), readback.allocation, 0, VK_WHOLE_SIZE),
          "vmaInvalidateAllocation");
    const auto *values = static_cast<const uint32_t *>(readback.info.pMappedData);
    uint32_t wrong = 0;
    for (uint32_t i = 0; i < kCount; ++i) {
        if (values[i] != 2U * i) {
            if (wrong < 5) {
                std::println(stderr, "selftest: out[{}] = {}, expected {}", i, values[i], 2U * i);
            }
            ++wrong;
        }
    }

    double ms = 0.0;
    for (const auto &t : timer.resolve()) {
        if (t.name == "selftest_fill") {
            ms = t.ms;
        }
    }
    return {wrong, ms};
}

} // namespace

int run_selftest(const Options &options) {
#ifdef NDEBUG
    constexpr bool debug_build = false;
#else
    constexpr bool debug_build = true;
#endif
    GpuContextDesc desc{};
    desc.enable_validation = debug_build || options.require_validation;
    desc.require_validation = options.require_validation;
    desc.headless = true;
    desc.adapter_substring = options.adapter;

    auto ctx = GpuContext::create(desc);
    if (!ctx) {
        std::println(stderr, "ckmpm: {}", ctx.error());
        return 3;
    }
    GpuContext &gpu = **ctx;
    std::println("device: {}", gpu.device_name());
    std::println("driver: {}", gpu.driver_info());

    uint32_t wrong = 0;
    try {
        const auto [bad, ms] = run_fill(gpu);
        wrong = bad;
        std::println("selftest_fill ms: {:.4f}", ms);
    } catch (const std::exception &e) {
        std::println(stderr, "selftest: {}", e.what());
        return 1;
    }
    vkDeviceWaitIdle(gpu.device());

    const uint32_t errors = gpu.validation_error_count();
    std::println("validation: {}",
                 gpu.validation_enabled() ? "on (with synchronization validation)" : "off");
    std::println("validation errors: {}", errors);
    if (wrong != 0) {
        std::println(stderr, "selftest: FAIL ({} of {} values wrong)", wrong, kCount);
        return 1;
    }
    if (errors != 0) {
        std::println(stderr, "selftest: FAIL ({} validation errors)", errors);
        return 1;
    }
    std::println("selftest: PASS ({} values)", kCount);
    return 0;
}

} // namespace ckmpm
