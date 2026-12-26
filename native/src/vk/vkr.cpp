// Premium Engine's Vulkan renderer: see vkr.h.
#define VMA_IMPLEMENTATION
#define VMA_STATIC_VULKAN_FUNCTIONS 0
#define VMA_DYNAMIC_VULKAN_FUNCTIONS 1
#include "volk.h"
#include "vk_mem_alloc.h"

#include "vkr.h"

#include <SDL_vulkan.h>
#include <imgui_impl_sdl2.h>
#include <imgui_impl_vulkan.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <unordered_map>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>

#include "app.h"
#include "log.h"
#include "ui_style.h"
#include "vk_shaders.h"

namespace pge { bool writeBMP(const std::string& file, int w, int h, const unsigned char* bgrBottomUp); }

namespace pge { namespace vkr {
namespace {
constexpr int FRAMES = 2;
struct Buf { VkBuffer b = VK_NULL_HANDLE; VmaAllocation a = nullptr; void* map = nullptr; VkDeviceSize size = 0; VkDeviceAddress addr = 0; };
struct Img { VkImage i = VK_NULL_HANDLE; VkImageView v = VK_NULL_HANDLE; VmaAllocation a = nullptr; VkFormat f = VK_FORMAT_UNDEFINED; uint32_t w = 0, h = 0, mips = 1; };
struct Mesh { Buf vb, ib; uint32_t count = 0; bool dynamic = false; Buf blasBuf; VkAccelerationStructureKHR blas = VK_NULL_HANDLE; VkDeviceAddress blasAddr = 0; };
struct FrameRes {
  VkCommandPool pool = VK_NULL_HANDLE; VkCommandBuffer cmd = VK_NULL_HANDLE; VkFence fence = VK_NULL_HANDLE; VkSemaphore acquired = VK_NULL_HANDLE;
  Buf ubo, inst, tlasBuf, scratch; VkAccelerationStructureKHR tlas = VK_NULL_HANDLE; VkDescriptorSet worldSet = VK_NULL_HANDLE, postSet = VK_NULL_HANDLE;
  std::vector<std::pair<Buf, VkAccelerationStructureKHR>> trash; std::vector<Buf> trashBufs; VkQueryPool qp = VK_NULL_HANDLE; bool qUsed = false;
};
struct State {
  float exposure = 0.85f; bool ok = false, rt = false, vsync = true; SDL_Window* win = nullptr;
  VkInstance inst = VK_NULL_HANDLE; VkPhysicalDevice phys = VK_NULL_HANDLE; VkDevice dev = VK_NULL_HANDLE; VkQueue q = VK_NULL_HANDLE; uint32_t qf = 0; VkSurfaceKHR surf = VK_NULL_HANDLE;
  VmaAllocator vma = nullptr; std::string name; float tsPeriod = 1;
  VkSwapchainKHR sc = VK_NULL_HANDLE; VkFormat scFmt = VK_FORMAT_B8G8R8A8_UNORM; VkExtent2D ext{0, 0}; std::vector<VkImage> scImgs; std::vector<VkImageView> scViews; std::vector<VkSemaphore> scDone;
  FrameRes fr[FRAMES]; int cur = 0; uint32_t img = 0; bool inFrame = false, worldDrawn = false; uint64_t frameNo = 0;
  Img hdr, depth; VkSampler linear = VK_NULL_HANDLE, atlasSampler = VK_NULL_HANDLE; Img atlas; int tiles = 0;
  VkDescriptorSetLayout worldLayout = VK_NULL_HANDLE, postLayout = VK_NULL_HANDLE; VkDescriptorPool pool = VK_NULL_HANDLE, imguiPool = VK_NULL_HANDLE;
  VkPipelineLayout worldPL = VK_NULL_HANDLE, postPL = VK_NULL_HANDLE; VkPipeline sky = VK_NULL_HANDLE, voxel = VK_NULL_HANDLE, water = VK_NULL_HANDLE, post = VK_NULL_HANDLE;
  VkCommandPool oncePool = VK_NULL_HANDLE; std::unordered_map<uint32_t, Mesh> meshes; uint32_t nextId = 1; float gpuMs = 0;
  std::vector<std::pair<Buf, VkAccelerationStructureKHR>> lateTrash; std::vector<Buf> lateBufs;
};
State S;

void fail(const std::string& m) { logMsg("error: Vulkan: " + m, LogKind::Error); }
#define VKC(x) do { VkResult r_ = (x); if (r_ != VK_SUCCESS) { fail(std::string(#x) + " = " + std::to_string((int)r_)); } } while (0)

Buf makeBuf(VkDeviceSize size, VkBufferUsageFlags usage, bool host) {
  Buf b; b.size = size; VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO}; bi.size = std::max<VkDeviceSize>(size, 16); bi.usage = usage | (S.rt ? VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT : 0);
  VmaAllocationCreateInfo ai{}; ai.usage = VMA_MEMORY_USAGE_AUTO; if (host) ai.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
  VmaAllocationInfo inf{}; if (vmaCreateBuffer(S.vma, &bi, &ai, &b.b, &b.a, &inf) != VK_SUCCESS) { fail("buffer"); return Buf(); } b.map = inf.pMappedData;
  if (S.rt) { VkBufferDeviceAddressInfo di{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO}; di.buffer = b.b; b.addr = vkGetBufferDeviceAddress(S.dev, &di); }
  return b;
}
void freeBuf(Buf& b) { if (b.b) vmaDestroyBuffer(S.vma, b.b, b.a); b = Buf(); }
VkCommandBuffer onceBegin() {
  VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO}; ai.commandPool = S.oncePool; ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; ai.commandBufferCount = 1;
  VkCommandBuffer c; vkAllocateCommandBuffers(S.dev, &ai, &c); VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT; vkBeginCommandBuffer(c, &bi); return c;
}
void onceEnd(VkCommandBuffer c) {
  vkEndCommandBuffer(c); VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO}; si.commandBufferCount = 1; si.pCommandBuffers = &c;
  VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; VkFence f; vkCreateFence(S.dev, &fi, nullptr, &f); vkQueueSubmit(S.q, 1, &si, f); vkWaitForFences(S.dev, 1, &f, VK_TRUE, UINT64_MAX);
  vkDestroyFence(S.dev, f, nullptr); vkFreeCommandBuffers(S.dev, S.oncePool, 1, &c);
}
void barrier(VkCommandBuffer c, VkImage img, VkImageLayout from, VkImageLayout to, VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT, uint32_t mip0 = 0, uint32_t mips = VK_REMAINING_MIP_LEVELS) {
  VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2}; b.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT; b.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
  b.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT; b.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT; b.oldLayout = from; b.newLayout = to; b.image = img;
  b.subresourceRange = {aspect, mip0, mips, 0, 1}; VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO}; d.imageMemoryBarrierCount = 1; d.pImageMemoryBarriers = &b; vkCmdPipelineBarrier2(c, &d);
}
void memBarrier(VkCommandBuffer c) {
  VkMemoryBarrier2 b{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2}; b.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT; b.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
  b.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT; b.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
  VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO}; d.memoryBarrierCount = 1; d.pMemoryBarriers = &b; vkCmdPipelineBarrier2(c, &d);
}
Img makeImg(uint32_t w, uint32_t h, VkFormat f, VkImageUsageFlags usage, VkImageAspectFlags aspect, uint32_t mips = 1) {
  Img im; im.w = w; im.h = h; im.f = f; im.mips = mips; VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO}; ii.imageType = VK_IMAGE_TYPE_2D; ii.format = f; ii.extent = {w, h, 1}; ii.mipLevels = mips; ii.arrayLayers = 1;
  ii.samples = VK_SAMPLE_COUNT_1_BIT; ii.tiling = VK_IMAGE_TILING_OPTIMAL; ii.usage = usage; VmaAllocationCreateInfo ai{}; ai.usage = VMA_MEMORY_USAGE_AUTO;
  if (vmaCreateImage(S.vma, &ii, &ai, &im.i, &im.a, nullptr) != VK_SUCCESS) { fail("image"); return Img(); }
  VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO}; vi.image = im.i; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = f; vi.subresourceRange = {aspect, 0, mips, 0, 1}; vkCreateImageView(S.dev, &vi, nullptr, &im.v);
  return im;
}
void freeImg(Img& im) { if (im.v) vkDestroyImageView(S.dev, im.v, nullptr); if (im.i) vmaDestroyImage(S.vma, im.i, im.a); im = Img(); }
VkShaderModule module(const uint32_t* code, size_t bytes) { VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO}; ci.codeSize = bytes; ci.pCode = code; VkShaderModule m; vkCreateShaderModule(S.dev, &ci, nullptr, &m); return m; }

// ---------------------------------------------------------------- the swap chain and the screen-sized pictures
void destroySwapchain() {
  for (auto v : S.scViews) vkDestroyImageView(S.dev, v, nullptr); S.scViews.clear(); for (auto s : S.scDone) vkDestroySemaphore(S.dev, s, nullptr); S.scDone.clear();
  if (S.sc) vkDestroySwapchainKHR(S.dev, S.sc, nullptr); S.sc = VK_NULL_HANDLE; freeImg(S.hdr); freeImg(S.depth);
}
bool createSwapchain() {
  VkSurfaceCapabilitiesKHR caps; vkGetPhysicalDeviceSurfaceCapabilitiesKHR(S.phys, S.surf, &caps);
  int w, h; SDL_Vulkan_GetDrawableSize(S.win, &w, &h); if (w <= 0 || h <= 0) return false;
  S.ext = caps.currentExtent.width != 0xFFFFFFFF ? caps.currentExtent : VkExtent2D{(uint32_t)w, (uint32_t)h}; if (!S.ext.width || !S.ext.height) return false;
  uint32_t n = 0; vkGetPhysicalDeviceSurfaceFormatsKHR(S.phys, S.surf, &n, nullptr); std::vector<VkSurfaceFormatKHR> fm(n); vkGetPhysicalDeviceSurfaceFormatsKHR(S.phys, S.surf, &n, fm.data());
  VkSurfaceFormatKHR pick = fm[0]; for (auto& f : fm) if (f.format == VK_FORMAT_B8G8R8A8_UNORM || f.format == VK_FORMAT_R8G8B8A8_UNORM) { pick = f; break; } S.scFmt = pick.format;
  uint32_t pn = 0; vkGetPhysicalDeviceSurfacePresentModesKHR(S.phys, S.surf, &pn, nullptr); std::vector<VkPresentModeKHR> pm(pn); vkGetPhysicalDeviceSurfacePresentModesKHR(S.phys, S.surf, &pn, pm.data());
  VkPresentModeKHR mode = VK_PRESENT_MODE_FIFO_KHR; if (!S.vsync) for (auto p : pm) { if (p == VK_PRESENT_MODE_MAILBOX_KHR) mode = p; if (p == VK_PRESENT_MODE_IMMEDIATE_KHR && mode != VK_PRESENT_MODE_MAILBOX_KHR) mode = p; }
  VkSwapchainCreateInfoKHR ci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR}; ci.surface = S.surf; ci.minImageCount = std::max(caps.minImageCount, 2u) + 1; if (caps.maxImageCount) ci.minImageCount = std::min(ci.minImageCount, caps.maxImageCount);
  ci.imageFormat = pick.format; ci.imageColorSpace = pick.colorSpace; ci.imageExtent = S.ext; ci.imageArrayLayers = 1; ci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE; ci.preTransform = caps.currentTransform; ci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR; ci.presentMode = mode; ci.clipped = VK_TRUE;
  if (vkCreateSwapchainKHR(S.dev, &ci, nullptr, &S.sc) != VK_SUCCESS) { fail("swapchain"); return false; }
  uint32_t ni = 0; vkGetSwapchainImagesKHR(S.dev, S.sc, &ni, nullptr); S.scImgs.resize(ni); vkGetSwapchainImagesKHR(S.dev, S.sc, &ni, S.scImgs.data());
  for (auto im : S.scImgs) { VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO}; vi.image = im; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = S.scFmt; vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    VkImageView v; vkCreateImageView(S.dev, &vi, nullptr, &v); S.scViews.push_back(v); VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO}; VkSemaphore s; vkCreateSemaphore(S.dev, &si, nullptr, &s); S.scDone.push_back(s); }
  S.hdr = makeImg(S.ext.width, S.ext.height, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
  S.depth = makeImg(S.ext.width, S.ext.height, VK_FORMAT_D32_SFLOAT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
  for (auto& f : S.fr) { VkDescriptorImageInfo ii{S.linear, S.hdr.v, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}; VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w.dstSet = f.postSet; w.dstBinding = 0; w.descriptorCount = 1; w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w.pImageInfo = &ii; vkUpdateDescriptorSets(S.dev, 1, &w, 0, nullptr); }
  return true;
}
void recreate() { vkDeviceWaitIdle(S.dev); destroySwapchain(); createSwapchain(); }

// ---------------------------------------------------------------- pipelines
VkPipeline makePipeline(VkPipelineLayout pl, const uint32_t* vs, size_t vsz, const uint32_t* fs, size_t fsz, bool vertexInput, bool depthTest, bool depthWrite, bool blend, VkFormat color, bool hasDepth) {
  VkShaderModule v = module(vs, vsz), f = module(fs, fsz); VkPipelineShaderStageCreateInfo st[2]{};
  st[0] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, v, "main", nullptr}; st[1] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, f, "main", nullptr};
  VkVertexInputBindingDescription bd{0, 32, VK_VERTEX_INPUT_RATE_VERTEX};
  VkVertexInputAttributeDescription at[5] = {{0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0}, {1, 0, VK_FORMAT_R32G32_SFLOAT, 12}, {2, 0, VK_FORMAT_R8G8B8A8_UNORM, 20}, {3, 0, VK_FORMAT_R8G8B8A8_SNORM, 24}, {4, 0, VK_FORMAT_R16G16_UINT, 28}};
  VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO}; if (vertexInput) { vi.vertexBindingDescriptionCount = 1; vi.pVertexBindingDescriptions = &bd; vi.vertexAttributeDescriptionCount = 5; vi.pVertexAttributeDescriptions = at; }
  VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO}; ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO}; vp.viewportCount = 1; vp.scissorCount = 1;
  VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO}; rs.polygonMode = VK_POLYGON_MODE_FILL; rs.cullMode = VK_CULL_MODE_NONE; rs.lineWidth = 1;
  VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO}; ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
  VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO}; ds.depthTestEnable = depthTest; ds.depthWriteEnable = depthWrite; ds.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
  VkPipelineColorBlendAttachmentState cb{}; cb.colorWriteMask = 0xF; if (blend) { cb.blendEnable = VK_TRUE; cb.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA; cb.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA; cb.colorBlendOp = VK_BLEND_OP_ADD;
    cb.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE; cb.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA; cb.alphaBlendOp = VK_BLEND_OP_ADD; }
  VkPipelineColorBlendStateCreateInfo cbs{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO}; cbs.attachmentCount = 1; cbs.pAttachments = &cb;
  VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR}; VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO}; dy.dynamicStateCount = 2; dy.pDynamicStates = dyn;
  VkPipelineRenderingCreateInfo ri{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO}; ri.colorAttachmentCount = 1; ri.pColorAttachmentFormats = &color; if (hasDepth) ri.depthAttachmentFormat = VK_FORMAT_D32_SFLOAT;
  VkGraphicsPipelineCreateInfo pi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO}; pi.pNext = &ri; pi.stageCount = 2; pi.pStages = st; pi.pVertexInputState = &vi; pi.pInputAssemblyState = &ia; pi.pViewportState = &vp;
  pi.pRasterizationState = &rs; pi.pMultisampleState = &ms; pi.pDepthStencilState = &ds; pi.pColorBlendState = &cbs; pi.pDynamicState = &dy; pi.layout = pl;
  VkPipeline p = VK_NULL_HANDLE; VKC(vkCreateGraphicsPipelines(S.dev, VK_NULL_HANDLE, 1, &pi, nullptr, &p)); vkDestroyShaderModule(S.dev, v, nullptr); vkDestroyShaderModule(S.dev, f, nullptr); return p;
}

struct FrameUBO { glm::mat4 viewProj, invViewProj; glm::vec4 camPos, sunDir, sunColor, skyColor, fogColor, horizon, misc; };

void deferFree(Buf b, VkAccelerationStructureKHR as = VK_NULL_HANDLE) { if (!b.b && !as) return; if (S.inFrame || true) S.fr[S.cur].trash.push_back({b, as}); }
void emptyTrash(FrameRes& f) { for (auto& [b, as] : f.trash) { if (as) vkDestroyAccelerationStructureKHR(S.dev, as, nullptr); freeBuf(b); } f.trash.clear(); }

// the bottom level structure of a mesh: its triangles, for ray tracing
void buildBlas(Mesh& m, uint32_t nverts) {
  if (!S.rt || !m.count) return;
  VkAccelerationStructureGeometryKHR g{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR}; g.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR; g.flags = VK_GEOMETRY_OPAQUE_BIT_KHR;
  auto& t = g.geometry.triangles; t.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR; t.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT; t.vertexData.deviceAddress = m.vb.addr; t.vertexStride = 32; t.maxVertex = nverts ? nverts - 1 : 0;
  t.indexType = VK_INDEX_TYPE_UINT32; t.indexData.deviceAddress = m.ib.addr;
  VkAccelerationStructureBuildGeometryInfoKHR bi{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR}; bi.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR; bi.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
  bi.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR; bi.geometryCount = 1; bi.pGeometries = &g; const uint32_t prims = m.count / 3;
  VkAccelerationStructureBuildSizesInfoKHR sz{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR}; vkGetAccelerationStructureBuildSizesKHR(S.dev, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &bi, &prims, &sz);
  m.blasBuf = makeBuf(sz.accelerationStructureSize, VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR, false);
  VkAccelerationStructureCreateInfoKHR ci{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR}; ci.buffer = m.blasBuf.b; ci.size = sz.accelerationStructureSize; ci.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
  VKC(vkCreateAccelerationStructureKHR(S.dev, &ci, nullptr, &m.blas));
  Buf scratch = makeBuf(sz.buildScratchSize, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, false); bi.dstAccelerationStructure = m.blas; bi.scratchData.deviceAddress = scratch.addr;
  VkAccelerationStructureBuildRangeInfoKHR range{prims, 0, 0, 0}; const VkAccelerationStructureBuildRangeInfoKHR* pr = &range;
  VkCommandBuffer c = onceBegin(); vkCmdBuildAccelerationStructuresKHR(c, 1, &bi, &pr); onceEnd(c); freeBuf(scratch);
  VkAccelerationStructureDeviceAddressInfoKHR ai{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR}; ai.accelerationStructure = m.blas; m.blasAddr = vkGetAccelerationStructureDeviceAddressKHR(S.dev, &ai);
}

void rebuildFonts() { ImGui_ImplVulkan_DestroyFontsTexture(); ImGui_ImplVulkan_CreateFontsTexture(); }
}  // namespace

// ---------------------------------------------------------------- start up
bool openWindow(SDL_Window*& win, const std::string& title, int width, int height, float& dpi) {
  SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2"); SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON, "1"); SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON_SMALL, "1");
  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_GAMECONTROLLER) != 0) { fail(SDL_GetError()); return false; }
  if (volkInitialize() != VK_SUCCESS) { fail("no Vulkan on this computer"); return false; }
  win = SDL_CreateWindow(title.c_str(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, width, height, SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
  if (!win) { fail(SDL_GetError()); return false; } S.win = win;
  unsigned ne = 0; SDL_Vulkan_GetInstanceExtensions(win, &ne, nullptr); std::vector<const char*> ext(ne); SDL_Vulkan_GetInstanceExtensions(win, &ne, ext.data());
  VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO}; app.pApplicationName = title.c_str(); app.pEngineName = "Premium Engine"; app.apiVersion = VK_API_VERSION_1_3;
  VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO}; ici.pApplicationInfo = &app; ici.enabledExtensionCount = (uint32_t)ext.size(); ici.ppEnabledExtensionNames = ext.data();
  if (vkCreateInstance(&ici, nullptr, &S.inst) != VK_SUCCESS) { fail("instance (Vulkan 1.3)"); return false; }
  volkLoadInstance(S.inst);
  if (!SDL_Vulkan_CreateSurface(win, S.inst, &S.surf)) { fail(SDL_GetError()); return false; }
  // the card: a discrete one first, ray tracing if it has it
  uint32_t np = 0; vkEnumeratePhysicalDevices(S.inst, &np, nullptr); std::vector<VkPhysicalDevice> ps(np); vkEnumeratePhysicalDevices(S.inst, &np, ps.data());
  int best = -1;
  for (auto p : ps) { VkPhysicalDeviceProperties pr; vkGetPhysicalDeviceProperties(p, &pr); if (pr.apiVersion < VK_API_VERSION_1_3) continue;
    uint32_t nq = 0; vkGetPhysicalDeviceQueueFamilyProperties(p, &nq, nullptr); std::vector<VkQueueFamilyProperties> qs(nq); vkGetPhysicalDeviceQueueFamilyProperties(p, &nq, qs.data());
    int qf = -1; for (uint32_t i = 0; i < nq; i++) { VkBool32 pres = 0; vkGetPhysicalDeviceSurfaceSupportKHR(p, i, S.surf, &pres); if ((qs[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && pres) { qf = (int)i; break; } } if (qf < 0) continue;
    uint32_t ne2 = 0; vkEnumerateDeviceExtensionProperties(p, nullptr, &ne2, nullptr); std::vector<VkExtensionProperties> ex(ne2); vkEnumerateDeviceExtensionProperties(p, nullptr, &ne2, ex.data());
    auto has = [&](const char* n) { for (auto& e : ex) if (!std::strcmp(e.extensionName, n)) return true; return false; };
    const bool rt = has(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME) && has(VK_KHR_RAY_QUERY_EXTENSION_NAME) && has(VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME);
    const int score = (pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 1000 : pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 500 : 0) + (rt ? 100 : 0);
    if (score > best) { best = score; S.phys = p; S.qf = (uint32_t)qf; S.rt = rt; S.name = pr.deviceName; S.tsPeriod = pr.limits.timestampPeriod; } }
  if (!S.phys) { fail("no graphics card with Vulkan 1.3"); return false; }
  if (const char* e = std::getenv("PREMIUM_VK_NO_RT")) if (*e == '1') S.rt = false;
  float prio = 1; VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO}; qci.queueFamilyIndex = S.qf; qci.queueCount = 1; qci.pQueuePriorities = &prio;
  std::vector<const char*> dext = {VK_KHR_SWAPCHAIN_EXTENSION_NAME}; if (S.rt) { dext.push_back(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME); dext.push_back(VK_KHR_RAY_QUERY_EXTENSION_NAME); dext.push_back(VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME); }
  VkPhysicalDeviceRayQueryFeaturesKHR rq{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR}; rq.rayQuery = VK_TRUE;
  VkPhysicalDeviceAccelerationStructureFeaturesKHR asf{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR}; asf.accelerationStructure = VK_TRUE; asf.pNext = &rq;
  VkPhysicalDeviceVulkan13Features f13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES}; f13.dynamicRendering = VK_TRUE; f13.synchronization2 = VK_TRUE; if (S.rt) f13.pNext = &asf;
  VkPhysicalDeviceVulkan12Features f12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES}; f12.bufferDeviceAddress = S.rt; f12.hostQueryReset = VK_TRUE; f12.pNext = &f13;
  VkPhysicalDeviceFeatures2 f2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2}; f2.pNext = &f12;
  VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO}; dci.pNext = &f2; dci.queueCreateInfoCount = 1; dci.pQueueCreateInfos = &qci; dci.enabledExtensionCount = (uint32_t)dext.size(); dci.ppEnabledExtensionNames = dext.data();
  if (vkCreateDevice(S.phys, &dci, nullptr, &S.dev) != VK_SUCCESS) { fail("device"); return false; }
  volkLoadDevice(S.dev); vkGetDeviceQueue(S.dev, S.qf, 0, &S.q);
  VmaVulkanFunctions vf{}; vf.vkGetInstanceProcAddr = vkGetInstanceProcAddr; vf.vkGetDeviceProcAddr = vkGetDeviceProcAddr;
  VmaAllocatorCreateInfo ac{}; ac.physicalDevice = S.phys; ac.device = S.dev; ac.instance = S.inst; ac.vulkanApiVersion = VK_API_VERSION_1_3; ac.pVulkanFunctions = &vf; if (S.rt) ac.flags = VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT;
  if (vmaCreateAllocator(&ac, &S.vma) != VK_SUCCESS) { fail("memory"); return false; }
  { VkCommandPoolCreateInfo pc{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; pc.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT; pc.queueFamilyIndex = S.qf; vkCreateCommandPool(S.dev, &pc, nullptr, &S.oncePool); }
  // samplers, layouts, the frames' things
  { VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO}; si.magFilter = si.minFilter = VK_FILTER_LINEAR; si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE; si.maxLod = 0; vkCreateSampler(S.dev, &si, nullptr, &S.linear);
    si.magFilter = VK_FILTER_NEAREST; si.minFilter = VK_FILTER_NEAREST; si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR; si.maxLod = 16; vkCreateSampler(S.dev, &si, nullptr, &S.atlasSampler); }
  { VkDescriptorSetLayoutBinding b[3] = {{0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
                                         {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}, {2, VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};
    VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO}; li.bindingCount = S.rt ? 3 : 2; li.pBindings = b; vkCreateDescriptorSetLayout(S.dev, &li, nullptr, &S.worldLayout);
    VkDescriptorSetLayoutBinding pb{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}; li.bindingCount = 1; li.pBindings = &pb; vkCreateDescriptorSetLayout(S.dev, &li, nullptr, &S.postLayout);
    VkDescriptorPoolSize sz[3] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 8}, {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 16}, {VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 8}};
    VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO}; pi.maxSets = 16; pi.poolSizeCount = S.rt ? 3 : 2; pi.pPoolSizes = sz; vkCreateDescriptorPool(S.dev, &pi, nullptr, &S.pool);
    VkPushConstantRange pr{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 80}; VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO}; pl.setLayoutCount = 1; pl.pSetLayouts = &S.worldLayout; pl.pushConstantRangeCount = 1; pl.pPushConstantRanges = &pr;
    vkCreatePipelineLayout(S.dev, &pl, nullptr, &S.worldPL); VkPushConstantRange pr2{VK_SHADER_STAGE_FRAGMENT_BIT, 0, 16}; pl.pSetLayouts = &S.postLayout; pl.pPushConstantRanges = &pr2; vkCreatePipelineLayout(S.dev, &pl, nullptr, &S.postPL); }
  for (auto& f : S.fr) {
    VkCommandPoolCreateInfo pc{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; pc.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT; pc.queueFamilyIndex = S.qf; vkCreateCommandPool(S.dev, &pc, nullptr, &f.pool);
    VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO}; ai.commandPool = f.pool; ai.commandBufferCount = 1; vkAllocateCommandBuffers(S.dev, &ai, &f.cmd);
    VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; fi.flags = VK_FENCE_CREATE_SIGNALED_BIT; vkCreateFence(S.dev, &fi, nullptr, &f.fence); VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO}; vkCreateSemaphore(S.dev, &si, nullptr, &f.acquired);
    f.ubo = makeBuf(sizeof(FrameUBO), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
    VkDescriptorSetAllocateInfo da{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO}; da.descriptorPool = S.pool; da.descriptorSetCount = 1; da.pSetLayouts = &S.worldLayout; vkAllocateDescriptorSets(S.dev, &da, &f.worldSet);
    da.pSetLayouts = &S.postLayout; vkAllocateDescriptorSets(S.dev, &da, &f.postSet);
    VkDescriptorBufferInfo bi{f.ubo.b, 0, sizeof(FrameUBO)}; VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}; w.dstSet = f.worldSet; w.dstBinding = 0; w.descriptorCount = 1; w.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER; w.pBufferInfo = &bi; vkUpdateDescriptorSets(S.dev, 1, &w, 0, nullptr);
    VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO}; qi.queryType = VK_QUERY_TYPE_TIMESTAMP; qi.queryCount = 2; vkCreateQueryPool(S.dev, &qi, nullptr, &f.qp); vkResetQueryPool(S.dev, f.qp, 0, 2); }
  if (!createSwapchain()) { fail("swapchain"); return false; }
  const VkFormat hdrF = VK_FORMAT_R16G16B16A16_SFLOAT;
  S.sky = makePipeline(S.worldPL, SPV_full_vert, sizeof SPV_full_vert, SPV_sky_frag, sizeof SPV_sky_frag, false, false, false, false, hdrF, true);
  S.voxel = S.rt ? makePipeline(S.worldPL, SPV_voxel_vert, sizeof SPV_voxel_vert, SPV_voxel_frag_rt, sizeof SPV_voxel_frag_rt, true, true, true, false, hdrF, true)
                 : makePipeline(S.worldPL, SPV_voxel_vert, sizeof SPV_voxel_vert, SPV_voxel_frag, sizeof SPV_voxel_frag, true, true, true, false, hdrF, true);
  S.water = makePipeline(S.worldPL, SPV_voxel_vert, sizeof SPV_voxel_vert, SPV_water_frag, sizeof SPV_water_frag, true, true, false, true, hdrF, true);
  S.post = makePipeline(S.postPL, SPV_full_vert, sizeof SPV_full_vert, SPV_post_frag, sizeof SPV_post_frag, false, false, false, false, S.scFmt, false);
  // a 1 x 1 atlas until the game gives its own
  { const uint8_t w4[4] = {255, 255, 255, 255}; setAtlas(w4, 1, 1, 0); }
  // Dear ImGui on Vulkan
  { VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 256}; VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO}; pi.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT; pi.maxSets = 256; pi.poolSizeCount = 1; pi.pPoolSizes = &ps;
    vkCreateDescriptorPool(S.dev, &pi, nullptr, &S.imguiPool); }
  float ddpi = 96; if (SDL_GetDisplayDPI(SDL_GetWindowDisplayIndex(win), &ddpi, nullptr, nullptr) == 0 && ddpi > 0) dpi = std::max(1.f, ddpi / 96.f);
  IMGUI_CHECKVERSION(); ImGui::CreateContext(); ImGui::GetIO().IniFilename = nullptr; applyEditorStyle(dpi); loadFonts(assetsDir(), dpi);
  ImGui_ImplSDL2_InitForVulkan(win);
  ImGui_ImplVulkan_InitInfo ii{}; ii.Instance = S.inst; ii.PhysicalDevice = S.phys; ii.Device = S.dev; ii.QueueFamily = S.qf; ii.Queue = S.q; ii.DescriptorPool = S.imguiPool;
  ii.MinImageCount = 2; ii.ImageCount = (uint32_t)S.scImgs.size(); ii.MSAASamples = VK_SAMPLE_COUNT_1_BIT; ii.UseDynamicRendering = true;
  ii.PipelineRenderingCreateInfo = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO}; ii.PipelineRenderingCreateInfo.colorAttachmentCount = 1; ii.PipelineRenderingCreateInfo.pColorAttachmentFormats = &S.scFmt;
  if (!ImGui_ImplVulkan_Init(&ii)) { fail("Dear ImGui"); return false; }
  g_rebuildFontTexture = rebuildFonts;
  S.ok = true; logMsg(std::string("Vulkan: ") + S.name + (S.rt ? " (ray tracing)" : " (no ray tracing)"), LogKind::Info);
  return true;
}
void closeWindow(SDL_Window*& win) {
  if (S.dev) vkDeviceWaitIdle(S.dev);
  if (S.ok) { ImGui_ImplVulkan_Shutdown(); ImGui_ImplSDL2_Shutdown(); ImGui::DestroyContext(); g_rebuildFontTexture = nullptr; }
  if (S.dev) {
    for (auto& [id, m] : S.meshes) { if (m.blas) vkDestroyAccelerationStructureKHR(S.dev, m.blas, nullptr); freeBuf(m.blasBuf); freeBuf(m.vb); freeBuf(m.ib); } S.meshes.clear();
    for (auto& f : S.fr) { emptyTrash(f); if (f.tlas) vkDestroyAccelerationStructureKHR(S.dev, f.tlas, nullptr); freeBuf(f.tlasBuf); freeBuf(f.scratch); freeBuf(f.inst); freeBuf(f.ubo);
      vkDestroyQueryPool(S.dev, f.qp, nullptr); vkDestroyFence(S.dev, f.fence, nullptr); vkDestroySemaphore(S.dev, f.acquired, nullptr); vkDestroyCommandPool(S.dev, f.pool, nullptr); }
    destroySwapchain(); freeImg(S.atlas);
    for (VkPipeline p : {S.sky, S.voxel, S.water, S.post}) if (p) vkDestroyPipeline(S.dev, p, nullptr);
    vkDestroyPipelineLayout(S.dev, S.worldPL, nullptr); vkDestroyPipelineLayout(S.dev, S.postPL, nullptr); vkDestroyDescriptorSetLayout(S.dev, S.worldLayout, nullptr); vkDestroyDescriptorSetLayout(S.dev, S.postLayout, nullptr);
    vkDestroyDescriptorPool(S.dev, S.pool, nullptr); vkDestroyDescriptorPool(S.dev, S.imguiPool, nullptr); vkDestroySampler(S.dev, S.linear, nullptr); vkDestroySampler(S.dev, S.atlasSampler, nullptr);
    vkDestroyCommandPool(S.dev, S.oncePool, nullptr); vmaDestroyAllocator(S.vma); vkDestroyDevice(S.dev, nullptr); }
  if (S.surf) vkDestroySurfaceKHR(S.inst, S.surf, nullptr); if (S.inst) vkDestroyInstance(S.inst, nullptr);
  if (win) SDL_DestroyWindow(win); win = nullptr; SDL_Quit(); S = State();
}
bool ready() { return S.ok; }
bool rtSupported() { return S.rt; }
std::string gpuName() { return S.name; }
void setVsync(bool on) { if (S.vsync == on || !S.ok) return; S.vsync = on; recreate(); }
float gpuMs() { return S.gpuMs; }

// ---------------------------------------------------------------- meshes and pictures
uint32_t meshUpload(uint32_t id, const void* verts, size_t nv, const uint32_t* idx, size_t ni, bool dynamic) {
  if (!S.ok) return 0;
  if (id) meshFree(id); if (!nv || !ni) return 0;
  Mesh m; m.count = (uint32_t)ni; m.dynamic = dynamic; const VkDeviceSize vs = nv * 32, is = ni * 4;
  const VkBufferUsageFlags asIn = S.rt ? VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR : 0;
  if (dynamic) { m.vb = makeBuf(vs, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, true); m.ib = makeBuf(is, VK_BUFFER_USAGE_INDEX_BUFFER_BIT, true); std::memcpy(m.vb.map, verts, vs); std::memcpy(m.ib.map, idx, is); }
  else {   // the world's chunks: in the card's own memory, through a staging copy
    m.vb = makeBuf(vs, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | asIn, false); m.ib = makeBuf(is, VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | asIn, false);
    Buf st = makeBuf(vs + is, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true); std::memcpy(st.map, verts, vs); std::memcpy((char*)st.map + vs, idx, is);
    VkCommandBuffer c = onceBegin(); VkBufferCopy a{0, 0, vs}, b{vs, 0, is}; vkCmdCopyBuffer(c, st.b, m.vb.b, 1, &a); vkCmdCopyBuffer(c, st.b, m.ib.b, 1, &b); memBarrier(c); onceEnd(c); freeBuf(st);
    buildBlas(m, (uint32_t)nv); }
  const uint32_t nid = S.nextId++; S.meshes[nid] = m; return nid;
}
void meshFree(uint32_t id) {
  auto it = S.meshes.find(id); if (it == S.meshes.end()) return; Mesh& m = it->second;
  deferFree(m.vb); deferFree(m.ib); deferFree(m.blasBuf, m.blas); S.meshes.erase(it);
}
void setAtlas(const uint8_t* rgba, int w, int h, int tiles) {
  if (!S.dev) return; vkDeviceWaitIdle(S.dev); freeImg(S.atlas);
  uint32_t mips = 1; { int m = std::max(w, h); while (m > 1 && mips < 8) { m >>= 1; mips++; } }
  S.atlas = makeImg(w, h, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_IMAGE_ASPECT_COLOR_BIT, mips); S.tiles = tiles;
  Buf st = makeBuf((VkDeviceSize)w * h * 4, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true); std::memcpy(st.map, rgba, (size_t)w * h * 4);
  VkCommandBuffer c = onceBegin(); barrier(c, S.atlas.i, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
  VkBufferImageCopy r{}; r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; r.imageExtent = {(uint32_t)w, (uint32_t)h, 1}; vkCmdCopyBufferToImage(c, st.b, S.atlas.i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
  int mw = w, mh = h;   // smaller copies (mip maps), each from the one before
  for (uint32_t i = 1; i < mips; i++) { barrier(c, S.atlas.i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT, i - 1, 1);
    VkImageBlit b{}; b.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, i - 1, 0, 1}; b.srcOffsets[1] = {mw, mh, 1}; mw = std::max(1, mw / 2); mh = std::max(1, mh / 2);
    b.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, i, 0, 1}; b.dstOffsets[1] = {mw, mh, 1}; vkCmdBlitImage(c, S.atlas.i, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, S.atlas.i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &b, VK_FILTER_LINEAR);
    barrier(c, S.atlas.i, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT, i - 1, 1); }
  barrier(c, S.atlas.i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT, mips - 1, 1); onceEnd(c); freeBuf(st);
  for (auto& f : S.fr) { VkDescriptorImageInfo ii{S.atlasSampler, S.atlas.v, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}; VkWriteDescriptorSet wr{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    wr.dstSet = f.worldSet; wr.dstBinding = 1; wr.descriptorCount = 1; wr.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; wr.pImageInfo = &ii; vkUpdateDescriptorSets(S.dev, 1, &wr, 0, nullptr); }
}
ImTextureID uiTexture(const uint8_t* rgba, int w, int h, bool smooth) {
  if (!S.ok) return (ImTextureID)0;
  static std::vector<Img> keep; static VkSampler nearest = VK_NULL_HANDLE;
  if (!nearest) { VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO}; si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE; vkCreateSampler(S.dev, &si, nullptr, &nearest); }
  Img im = makeImg(w, h, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
  Buf st = makeBuf((VkDeviceSize)w * h * 4, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true); std::memcpy(st.map, rgba, (size_t)w * h * 4);
  VkCommandBuffer c = onceBegin(); barrier(c, im.i, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
  VkBufferImageCopy r{}; r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; r.imageExtent = {(uint32_t)w, (uint32_t)h, 1}; vkCmdCopyBufferToImage(c, st.b, im.i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
  barrier(c, im.i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL); onceEnd(c); freeBuf(st); keep.push_back(im);
  return (ImTextureID)ImGui_ImplVulkan_AddTexture(smooth ? S.linear : nearest, im.v, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

// ---------------------------------------------------------------- a frame
bool beginFrame(int& w, int& h) {
  if (!S.ok) return false; FrameRes& f = S.fr[S.cur];
  vkWaitForFences(S.dev, 1, &f.fence, VK_TRUE, UINT64_MAX);
  if (f.qUsed) { uint64_t ts[2] = {0, 0}; if (vkGetQueryPoolResults(S.dev, f.qp, 0, 2, sizeof ts, ts, 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) S.gpuMs = S.gpuMs * 0.85f + (float)((ts[1] - ts[0]) * S.tsPeriod / 1e6) * 0.15f; }
  emptyTrash(f);
  int dw, dh; SDL_Vulkan_GetDrawableSize(S.win, &dw, &dh); if (dw <= 0 || dh <= 0) return false;
  if ((uint32_t)dw != S.ext.width || (uint32_t)dh != S.ext.height || !S.sc) recreate(); if (!S.sc) return false;
  VkResult r = vkAcquireNextImageKHR(S.dev, S.sc, UINT64_MAX, f.acquired, VK_NULL_HANDLE, &S.img);
  if (r == VK_ERROR_OUT_OF_DATE_KHR) { recreate(); return false; }
  vkResetFences(S.dev, 1, &f.fence); vkResetCommandBuffer(f.cmd, 0); VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; vkBeginCommandBuffer(f.cmd, &bi);
  vkCmdResetQueryPool(f.cmd, f.qp, 0, 2); vkCmdWriteTimestamp2(f.cmd, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, f.qp, 0); f.qUsed = true;
  S.inFrame = true; S.worldDrawn = false; w = (int)S.ext.width; h = (int)S.ext.height; S.frameNo++;
  return true;
}

void drawWorld(const Frame& fr, const Camera& cam, const Options& o) {
  if (!S.inFrame) return; FrameRes& f = S.fr[S.cur]; VkCommandBuffer c = f.cmd;
  // the frame's values
  FrameUBO u{}; glm::mat4 proj = cam.proj; proj[1][1] *= -1;   // Vulkan's y goes down
  u.viewProj = proj * cam.view; u.invViewProj = glm::inverse(u.viewProj); u.camPos = glm::vec4(cam.pos, fr.time);
  glm::vec3 sunD(0.45f, 0.85f, 0.3f), sunC(1); float sunI = 2.4f; for (auto& l : fr.lights) if (l.type == 0) { sunD = -glm::normalize(l.dir); sunC = l.color; sunI = l.intensity; break; }
  auto lin = [](glm::vec3 c) { return glm::pow(c, glm::vec3(2.2f)); };
  u.sunDir = glm::vec4(sunD, o.shadows ? 1.f : 0.f); u.sunColor = glm::vec4(lin(sunC), sunI * 0.75f);
  const glm::vec3 sky = lin(fr.world.sky); u.skyColor = glm::vec4(glm::vec3(0.22f, 0.36f, 0.62f) * 0.9f + sky * 0.1f, (o.rt && S.rt) ? 1.f : 0.f); u.fogColor = glm::vec4(lin(fr.world.fogColor), fr.world.fog ? fr.world.fogDensity * 1.4f : 0.f);
  u.horizon = glm::vec4(lin(glm::mix(fr.world.sky, glm::vec3(1), 0.25f)), (float)(S.atlas.w > 1 ? S.tiles : 0)); u.misc = glm::vec4(o.exposure, 1, fr.world.clouds, (float)(S.frameNo % 1024));
  std::memcpy(f.ubo.map, &u, sizeof u); S.exposure = 0.72f * o.exposure;
  // the top level structure: every chunk (and model) that throws a shadow, where it is
  if (S.rt) {
    std::vector<VkAccelerationStructureInstanceKHR> inst;
    for (const auto& v : fr.voxels) { if (!v.castShadow) continue; auto it = S.meshes.find(v.vao); if (it == S.meshes.end() || !it->second.blas) continue;
      VkAccelerationStructureInstanceKHR in{}; const glm::mat4 M = glm::translate(glm::mat4(1), v.offset) * v.model;
      for (int r = 0; r < 3; r++) for (int cc = 0; cc < 4; cc++) in.transform.matrix[r][cc] = M[cc][r];
      in.mask = 0xFF; in.flags = VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR; in.accelerationStructureReference = it->second.blasAddr; inst.push_back(in); }
    if (inst.empty()) { VkAccelerationStructureInstanceKHR in{}; in.mask = 0; inst.push_back(in); }   // an empty world still needs one (it hits nothing)
    const VkDeviceSize isz = inst.size() * sizeof(VkAccelerationStructureInstanceKHR);
    if (f.inst.size < isz) { deferFree(f.inst); f.inst = makeBuf(std::max<VkDeviceSize>(isz, 64 * 1024), VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR, true); }
    std::memcpy(f.inst.map, inst.data(), isz);
    if (inst.size() == 1 && inst[0].mask == 0) { /* keep the 1 instance; its BLAS address is 0 so give it any existing BLAS */ for (auto& [id, m] : S.meshes) if (m.blas) { ((VkAccelerationStructureInstanceKHR*)f.inst.map)[0].accelerationStructureReference = m.blasAddr; break; } }
    VkAccelerationStructureGeometryKHR g{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR}; g.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
    g.geometry.instances.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR; g.geometry.instances.data.deviceAddress = f.inst.addr;
    VkAccelerationStructureBuildGeometryInfoKHR bi{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR}; bi.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR; bi.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_BUILD_BIT_KHR;
    bi.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR; bi.geometryCount = 1; bi.pGeometries = &g; const uint32_t n = (uint32_t)inst.size();
    VkAccelerationStructureBuildSizesInfoKHR sz{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR}; vkGetAccelerationStructureBuildSizesKHR(S.dev, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &bi, &n, &sz);
    if (f.tlasBuf.size < sz.accelerationStructureSize) { deferFree(f.tlasBuf, f.tlas); f.tlas = VK_NULL_HANDLE; f.tlasBuf = makeBuf(sz.accelerationStructureSize * 2, VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR, false);
      VkAccelerationStructureCreateInfoKHR ci{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR}; ci.buffer = f.tlasBuf.b; ci.size = f.tlasBuf.size; ci.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR; VKC(vkCreateAccelerationStructureKHR(S.dev, &ci, nullptr, &f.tlas));
      VkWriteDescriptorSetAccelerationStructureKHR wa{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR}; wa.accelerationStructureCount = 1; wa.pAccelerationStructures = &f.tlas;
      VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}; w.pNext = &wa; w.dstSet = f.worldSet; w.dstBinding = 2; w.descriptorCount = 1; w.descriptorType = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR; vkUpdateDescriptorSets(S.dev, 1, &w, 0, nullptr); }
    if (f.scratch.size < sz.buildScratchSize) { deferFree(f.scratch); f.scratch = makeBuf(sz.buildScratchSize * 2, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, false); }
    bi.dstAccelerationStructure = f.tlas; bi.scratchData.deviceAddress = f.scratch.addr; VkAccelerationStructureBuildRangeInfoKHR range{n, 0, 0, 0}; const VkAccelerationStructureBuildRangeInfoKHR* pr = &range;
    vkCmdBuildAccelerationStructuresKHR(c, 1, &bi, &pr); memBarrier(c);
  }
  // the world into the HDR picture
  barrier(c, S.hdr.i, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL); barrier(c, S.depth.i, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_ASPECT_DEPTH_BIT);
  VkRenderingAttachmentInfo ca{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO}; ca.imageView = S.hdr.v; ca.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL; ca.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO}; da.imageView = S.depth.v; da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL; da.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; da.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE; da.clearValue.depthStencil = {1.f, 0};
  VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO}; ri.renderArea = {{0, 0}, S.ext}; ri.layerCount = 1; ri.colorAttachmentCount = 1; ri.pColorAttachments = &ca; ri.pDepthAttachment = &da;
  vkCmdBeginRendering(c, &ri);
  VkViewport vp{0, 0, (float)S.ext.width, (float)S.ext.height, 0, 1}; VkRect2D sc{{0, 0}, S.ext}; vkCmdSetViewport(c, 0, 1, &vp); vkCmdSetScissor(c, 0, 1, &sc);
  vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_GRAPHICS, S.worldPL, 0, 1, &f.worldSet, 0, nullptr);
  vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, S.sky); vkCmdDraw(c, 3, 1, 0, 0);
  struct PC { glm::mat4 model; glm::vec4 tint; } pc;
  auto drawList = [&](const std::vector<VoxelDraw>& list, bool onlyVisible) {
    for (const auto& v : list) { if (onlyVisible && !v.visible) continue; auto it = S.meshes.find(v.vao); if (it == S.meshes.end()) continue; const Mesh& m = it->second;
      pc.model = glm::translate(glm::mat4(1), v.offset) * v.model; pc.tint = glm::vec4(v.tint, 1); vkCmdPushConstants(c, S.worldPL, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
      VkDeviceSize off = 0; vkCmdBindVertexBuffers(c, 0, 1, &m.vb.b, &off); vkCmdBindIndexBuffer(c, m.ib.b, 0, VK_INDEX_TYPE_UINT32); vkCmdDrawIndexed(c, m.count, 1, 0, 0, 0); } };
  vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, S.voxel); drawList(fr.voxels, true);
  vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, S.water); drawList(fr.voxelWater, false);
  vkCmdEndRendering(c); S.worldDrawn = true;
  (void)o;
}

void uiNewFrame() { applyGameFonts(); ImGui_ImplVulkan_NewFrame(); ImGui_ImplSDL2_NewFrame(); ImGui::NewFrame(); }

void endFrame(const std::string& shot) {
  if (!S.inFrame) { ImGui::Render(); return; }
  FrameRes& f = S.fr[S.cur]; VkCommandBuffer c = f.cmd; const VkImage scImg = S.scImgs[S.img];
  ImGui::Render();
  barrier(c, scImg, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
  VkRenderingAttachmentInfo ca{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO}; ca.imageView = S.scViews[S.img]; ca.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL; ca.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO}; ri.renderArea = {{0, 0}, S.ext}; ri.layerCount = 1; ri.colorAttachmentCount = 1; ri.pColorAttachments = &ca;
  if (S.worldDrawn) barrier(c, S.hdr.i, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  vkCmdBeginRendering(c, &ri);
  VkViewport vp{0, 0, (float)S.ext.width, (float)S.ext.height, 0, 1}; VkRect2D sc{{0, 0}, S.ext}; vkCmdSetViewport(c, 0, 1, &vp); vkCmdSetScissor(c, 0, 1, &sc);
  if (S.worldDrawn) { vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, S.post); vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_GRAPHICS, S.postPL, 0, 1, &f.postSet, 0, nullptr);
    const float p[4] = {S.exposure, 0, 0, 0}; vkCmdPushConstants(c, S.postPL, VK_SHADER_STAGE_FRAGMENT_BIT, 0, 16, p); vkCmdDraw(c, 3, 1, 0, 0); }
  ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), c);
  vkCmdEndRendering(c);
  Buf rb; if (!shot.empty()) {   // the frame read back (tests)
    rb = makeBuf((VkDeviceSize)S.ext.width * S.ext.height * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    VmaAllocationInfo inf; vmaGetAllocationInfo(S.vma, rb.a, &inf); (void)inf;
    barrier(c, scImg, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL); VkBufferImageCopy r{}; r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; r.imageExtent = {S.ext.width, S.ext.height, 1};
    vkCmdCopyImageToBuffer(c, scImg, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rb.b, 1, &r); barrier(c, scImg, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR); }
  else barrier(c, scImg, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
  vkCmdWriteTimestamp2(c, VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT, f.qp, 1);
  vkEndCommandBuffer(c);
  VkPipelineStageFlags ws = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT; VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO}; si.waitSemaphoreCount = 1; si.pWaitSemaphores = &f.acquired; si.pWaitDstStageMask = &ws;
  si.commandBufferCount = 1; si.pCommandBuffers = &c; si.signalSemaphoreCount = 1; si.pSignalSemaphores = &S.scDone[S.img]; VKC(vkQueueSubmit(S.q, 1, &si, f.fence));
  if (rb.b) { vkWaitForFences(S.dev, 1, &f.fence, VK_TRUE, UINT64_MAX); vmaInvalidateAllocation(S.vma, rb.a, 0, VK_WHOLE_SIZE);
    const uint8_t* px = (const uint8_t*)rb.map; const int W = (int)S.ext.width, H = (int)S.ext.height; std::vector<uint8_t> bgr((size_t)W * H * 3); const bool bgra = S.scFmt == VK_FORMAT_B8G8R8A8_UNORM;
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { const uint8_t* s = px + ((size_t)y * W + x) * 4; uint8_t* d = &bgr[((size_t)(H - 1 - y) * W + x) * 3]; d[0] = bgra ? s[0] : s[2]; d[1] = s[1]; d[2] = bgra ? s[2] : s[0]; }
    writeBMP(shot, W, H, bgr.data()); freeBuf(rb); }
  VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR}; pi.waitSemaphoreCount = 1; pi.pWaitSemaphores = &S.scDone[S.img]; pi.swapchainCount = 1; pi.pSwapchains = &S.sc; pi.pImageIndices = &S.img;
  VkResult r = vkQueuePresentKHR(S.q, &pi); if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR) recreate();
  S.inFrame = false; S.cur = (S.cur + 1) % FRAMES; windowShown();
}
}}  // namespace pge::vkr
