#include "viewer/point_renderer.hpp"

#include "gpu/buffer.hpp"
#include "gpu/context.hpp"
#include "gpu/vk_check.hpp"

#include <ckmpm/shaders.hpp>

#include <glm/vec2.hpp>
#include <glm/vec4.hpp>

#include <array>
#include <cstdint>
#include <span>

namespace ckmpm {

namespace {

constexpr uint32_t kBoxVertices = 24;
constexpr uint32_t kBoxWithFloorVertices = 52;

struct PointPush {
  glm::mat4 view_proj;
  glm::vec4 color_lo;
  glm::vec4 color_hi;
  glm::vec2 half_size_ndc;
  glm::vec2 pad{};
};
static_assert(sizeof(PointPush) == 112);

struct BoxPush {
  glm::mat4 view_proj;
  glm::vec4 box_lo;
  glm::vec4 box_hi;
};
static_assert(sizeof(BoxPush) == 96);

VkShaderModule make_module(VkDevice device, std::span<const uint32_t> spirv) {
  VkShaderModuleCreateInfo info{};
  info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
  info.codeSize = spirv.size_bytes();
  info.pCode = spirv.data();
  VkShaderModule module = VK_NULL_HANDLE;
  vk_check(vkCreateShaderModule(device, &info, nullptr, &module),
           "vkCreateShaderModule");
  return module;
}

// Destroys the module at scope exit, so a later failure cannot leak it.
struct ShaderModule {
  VkDevice device;
  VkShaderModule handle;
  ShaderModule(VkDevice d, std::span<const uint32_t> spirv)
      : device(d), handle(make_module(d, spirv)) {}
  ~ShaderModule() { vkDestroyShaderModule(device, handle, nullptr); }
  ShaderModule(const ShaderModule&) = delete;
  ShaderModule& operator=(const ShaderModule&) = delete;
};

std::array<BindingDesc, 1> position_binding(const Buffer& positions) {
  return {{{.binding = 0,
            .type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
            .buffer = &positions}}};
}

VkPipeline build_pipeline(VkDevice device, VkFormat color_format,
                          VkPipelineLayout layout, VkPrimitiveTopology topology,
                          bool alpha_mask_blend,
                          std::span<const uint32_t> vert_spirv,
                          std::span<const uint32_t> frag_spirv) {
  const ShaderModule vert(device, vert_spirv);
  const ShaderModule frag(device, frag_spirv);
  std::array<VkPipelineShaderStageCreateInfo, 2> stages{};
  for (auto& stage : stages) {
    stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stage.pName = "main";
  }
  stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
  stages[0].module = vert.handle;
  stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
  stages[1].module = frag.handle;

  VkPipelineVertexInputStateCreateInfo vertex_input{};
  vertex_input.sType =
      VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
  VkPipelineInputAssemblyStateCreateInfo assembly{};
  assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
  assembly.topology = topology;
  VkPipelineViewportStateCreateInfo viewport{};
  viewport.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
  viewport.viewportCount = 1;
  viewport.scissorCount = 1;
  VkPipelineRasterizationStateCreateInfo raster{};
  raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
  raster.polygonMode = VK_POLYGON_MODE_FILL;
  raster.cullMode = VK_CULL_MODE_NONE;
  raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
  raster.lineWidth = 1.0F;
  VkPipelineMultisampleStateCreateInfo multisample{};
  multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
  multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
  VkPipelineColorBlendAttachmentState blend_attachment{};
  blend_attachment.blendEnable = alpha_mask_blend ? VK_TRUE : VK_FALSE;
  blend_attachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
  blend_attachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
  blend_attachment.colorBlendOp = VK_BLEND_OP_ADD;
  blend_attachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
  blend_attachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
  blend_attachment.alphaBlendOp = VK_BLEND_OP_ADD;
  blend_attachment.colorWriteMask =
      VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
      VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
  VkPipelineColorBlendStateCreateInfo blend{};
  blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
  blend.attachmentCount = 1;
  blend.pAttachments = &blend_attachment;
  const std::array<VkDynamicState, 2> dynamic_states{VK_DYNAMIC_STATE_VIEWPORT,
                                                     VK_DYNAMIC_STATE_SCISSOR};
  VkPipelineDynamicStateCreateInfo dynamic{};
  dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
  dynamic.dynamicStateCount = static_cast<uint32_t>(dynamic_states.size());
  dynamic.pDynamicStates = dynamic_states.data();
  VkPipelineRenderingCreateInfo rendering{};
  rendering.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
  rendering.colorAttachmentCount = 1;
  rendering.pColorAttachmentFormats = &color_format;

  VkGraphicsPipelineCreateInfo info{};
  info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
  info.pNext = &rendering;
  info.stageCount = static_cast<uint32_t>(stages.size());
  info.pStages = stages.data();
  info.pVertexInputState = &vertex_input;
  info.pInputAssemblyState = &assembly;
  info.pViewportState = &viewport;
  info.pRasterizationState = &raster;
  info.pMultisampleState = &multisample;
  info.pColorBlendState = &blend;
  info.pDynamicState = &dynamic;
  info.layout = layout;
  VkPipeline pipeline = VK_NULL_HANDLE;
  vk_check(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &info, nullptr,
                                     &pipeline),
           "vkCreateGraphicsPipelines");
  return pipeline;
}

}  // namespace

PointRenderer::PointRenderer(GpuContext& context, VkFormat color_format,
                             const Buffer& positions)
    : device_(context.device()),
      set_(context, position_binding(positions), VK_SHADER_STAGE_VERTEX_BIT) {
  const VkPushConstantRange push{
      .stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
      .offset = 0,
      .size = sizeof(PointPush)};
  const VkDescriptorSetLayout set_layout = set_.layout();
  VkPipelineLayoutCreateInfo layout_info{};
  layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
  layout_info.setLayoutCount = 1;
  layout_info.pSetLayouts = &set_layout;
  layout_info.pushConstantRangeCount = 1;
  layout_info.pPushConstantRanges = &push;
  vk_check(vkCreatePipelineLayout(device_, &layout_info, nullptr, &layout_),
           "vkCreatePipelineLayout");

  try {
    const VkPushConstantRange box_push{.stageFlags = VK_SHADER_STAGE_VERTEX_BIT,
                                       .offset = 0,
                                       .size = sizeof(BoxPush)};
    VkPipelineLayoutCreateInfo box_layout_info{};
    box_layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    box_layout_info.pushConstantRangeCount = 1;
    box_layout_info.pPushConstantRanges = &box_push;
    vk_check(vkCreatePipelineLayout(device_, &box_layout_info, nullptr,
                                    &box_layout_),
             "vkCreatePipelineLayout");
    create_pipelines(color_format);
  } catch (...) {
    // The destructor does not run for a constructor that throws.
    vkDestroyPipeline(device_, box_pipeline_, nullptr);
    vkDestroyPipeline(device_, pipeline_, nullptr);
    vkDestroyPipelineLayout(device_, box_layout_, nullptr);
    vkDestroyPipelineLayout(device_, layout_, nullptr);
    throw;
  }
}

void PointRenderer::create_pipelines(VkFormat color_format) {
  pipeline_ = build_pipeline(device_, color_format, layout_,
                             VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, true,
                             shaders::points_vert, shaders::points_frag);
  box_pipeline_ = build_pipeline(device_, color_format, box_layout_,
                                 VK_PRIMITIVE_TOPOLOGY_LINE_LIST, false,
                                 shaders::box_vert, shaders::box_frag);
}

PointRenderer::~PointRenderer() {
  vkDestroyPipeline(device_, box_pipeline_, nullptr);
  vkDestroyPipeline(device_, pipeline_, nullptr);
  vkDestroyPipelineLayout(device_, box_layout_, nullptr);
  vkDestroyPipelineLayout(device_, layout_, nullptr);
}

void PointRenderer::record(VkCommandBuffer cmd, uint32_t count,
                           const glm::mat4& view_proj, VkExtent2D extent,
                           glm::vec3 box_lo, glm::vec3 box_hi,
                           float point_pixels, const PointStyle& style) const {
  const VkViewport viewport{.x = 0.0F,
                            .y = 0.0F,
                            .width = static_cast<float>(extent.width),
                            .height = static_cast<float>(extent.height),
                            .minDepth = 0.0F,
                            .maxDepth = 1.0F};
  const VkRect2D scissor{.offset = {.x = 0, .y = 0}, .extent = extent};
  vkCmdSetViewport(cmd, 0, 1, &viewport);
  vkCmdSetScissor(cmd, 0, 1, &scissor);

  // Domain-wall wireframe (and optional floor grid) first, then particles.
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, box_pipeline_);
  const BoxPush box_push{
      .view_proj = view_proj,
      .box_lo = glm::vec4(box_lo, style.floor_grid ? 1.0F : 0.0F),
      .box_hi = glm::vec4(box_hi, 0.0F)};
  vkCmdPushConstants(cmd, box_layout_, VK_SHADER_STAGE_VERTEX_BIT, 0,
                     sizeof(box_push), &box_push);
  vkCmdDraw(cmd, style.floor_grid ? kBoxWithFloorVertices : kBoxVertices, 1, 0,
            0);

  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
  const VkDescriptorSet set = set_.set();
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1,
                          &set, 0, nullptr);
  // Half the quad in NDC: NDC spans 2 units over the extent.
  const PointPush push{
      .view_proj = view_proj,
      .color_lo = glm::vec4(style.color_lo, style.shaded_spheres ? 1.0F : 0.0F),
      .color_hi = glm::vec4(style.color_hi, 1.0F),
      .half_size_ndc = {point_pixels / static_cast<float>(extent.width),
                        point_pixels / static_cast<float>(extent.height)}};
  vkCmdPushConstants(cmd, layout_,
                     VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                     0, sizeof(push), &push);
  vkCmdDraw(cmd, 6 * count, 1, 0, 0);
}

}  // namespace ckmpm
