// SPDX-License-Identifier: MIT
// Vulkan scenario tests. Usage: scenarios <name> <spv dir>
#include <vulkan/vulkan.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define C(x)                                                                             \
   do {                                                                                  \
      VkResult r_ = (x);                                                                 \
      if (r_) {                                                                          \
         printf("FAIL %s = %d (line %d)\n", #x, r_, __LINE__);                           \
         exit(1);                                                                        \
      }                                                                                  \
   } while (0)
#define ST(n) VK_STRUCTURE_TYPE_##n
static double now() {
   struct timespec t;
   clock_gettime(CLOCK_MONOTONIC, &t);
   return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}
VkPhysicalDevice P;
VkDevice D;
VkQueue Q;
VkCommandPool CP;
VkPhysicalDeviceMemoryProperties mp;
typedef struct {
   VkBuffer b;
   VkDeviceMemory m;
   uint32_t *p;
} Buf;
static uint32_t mt(uint32_t bits) {
   for (uint32_t t = 0; t < mp.memoryTypeCount; t++)
      if ((bits >> t & 1) && (mp.memoryTypes[t].propertyFlags & 6) == 6)
         return t;
   exit(2);
}
static Buf mk(uint64_t s) {
   Buf r;
   VkBufferCreateInfo bi = {ST(BUFFER_CREATE_INFO), .size = s,
         .usage = 0x23 | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT};
   C(vkCreateBuffer(D, &bi, 0, &r.b));
   VkMemoryRequirements q;
   vkGetBufferMemoryRequirements(D, r.b, &q);
   VkMemoryAllocateInfo a = {ST(MEMORY_ALLOCATE_INFO), .allocationSize = q.size,
         .memoryTypeIndex = mt(q.memoryTypeBits)};
   C(vkAllocateMemory(D, &a, 0, &r.m));
   C(vkBindBufferMemory(D, r.b, r.m, 0));
   C(vkMapMemory(D, r.m, 0, VK_WHOLE_SIZE, 0, (void **)&r.p));
   return r;
}
static void rm(Buf b) {
   vkDestroyBuffer(D, b.b, 0);
   vkFreeMemory(D, b.m, 0);
}
static VkCommandBuffer cb() {
   VkCommandBufferAllocateInfo ca = {
         ST(COMMAND_BUFFER_ALLOCATE_INFO), .commandPool = CP, .commandBufferCount = 1};
   VkCommandBuffer B;
   C(vkAllocateCommandBuffers(D, &ca, &B));
   VkCommandBufferBeginInfo bg = {ST(COMMAND_BUFFER_BEGIN_INFO)};
   C(vkBeginCommandBuffer(B, &bg));
   return B;
}
static void go(VkCommandBuffer B) {
   C(vkEndCommandBuffer(B));
   VkSubmitInfo s = {ST(SUBMIT_INFO), .commandBufferCount = 1, .pCommandBuffers = &B};
   VkFenceCreateInfo fi = {ST(FENCE_CREATE_INFO)};
   VkFence F;
   C(vkCreateFence(D, &fi, 0, &F));
   C(vkQueueSubmit(Q, 1, &s, F));
   C(vkWaitForFences(D, 1, &F, 1, 8000000000ull));
   vkDestroyFence(D, F, 0);
   vkFreeCommandBuffers(D, CP, 1, &B);
}
static void bar(VkCommandBuffer B) {
   VkMemoryBarrier m = {ST(MEMORY_BARRIER), .srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT,
         .dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT};
   vkCmdPipelineBarrier(B, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
         VK_PIPELINE_STAGE_ALL_COMMANDS_BIT | VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &m, 0, 0,
         0, 0);
}
static VkShaderModule sh(const char *d, const char *n) {
   char p[512];
   snprintf(p, 512, "%s/%s.spv", d, n);
   FILE *f = fopen(p, "rb");
   static uint32_t s[16384];
   size_t l = fread(s, 1, sizeof s, f);
   fclose(f);
   VkShaderModuleCreateInfo si = {
         ST(SHADER_MODULE_CREATE_INFO), .codeSize = l, .pCode = s};
   VkShaderModule S;
   C(vkCreateShaderModule(D, &si, 0, &S));
   return S;
}
static VkImage img(uint32_t w, uint32_t h, VkFormat f, VkImageUsageFlags u,
      VkDeviceMemory *m, VkImageView *v, int depth) {
   VkImageCreateInfo ii = {ST(IMAGE_CREATE_INFO), .imageType = VK_IMAGE_TYPE_2D,
         .format = f, .extent = {w, h, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = 1,
         .usage = u};
   VkImage I;
   C(vkCreateImage(D, &ii, 0, &I));
   VkMemoryRequirements q;
   vkGetImageMemoryRequirements(D, I, &q);
   VkMemoryAllocateInfo a = {ST(MEMORY_ALLOCATE_INFO), .allocationSize = q.size,
         .memoryTypeIndex = mt(q.memoryTypeBits)};
   C(vkAllocateMemory(D, &a, 0, m));
   C(vkBindImageMemory(D, I, *m, 0));
   if (v) {
      VkImageViewCreateInfo vi = {ST(IMAGE_VIEW_CREATE_INFO), .image = I,
            .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = f,
            .subresourceRange = {depth ? 2 : 1, 0, 1, 0, 1}};
      C(vkCreateImageView(D, &vi, 0, v));
   }
   return I;
}
static void lay(VkCommandBuffer B, VkImage I, int d, VkImageLayout o, VkImageLayout n) {
   VkImageMemoryBarrier m = {ST(IMAGE_MEMORY_BARRIER),
         .srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT,
         .dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT,
         .oldLayout = o, .newLayout = n, .image = I,
         .subresourceRange = {d ? 2 : 1, 0, 1, 0, 1}};
   vkCmdPipelineBarrier(B, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
         VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, 0, 0, 0, 1, &m);
}
static void res(const char *n, int ok, const char *x, double t) {
   printf("%-5s %-10s %s (%.0f ms)\n", ok ? "PASS" : "FAIL", n, x, t);
}
int main(int c, char **v) {
   setvbuf(stdout, 0, _IONBF, 0);
   const char *w = v[1], *sd = v[2];
   char x[256] = "";
   VkApplicationInfo ai = {ST(APPLICATION_INFO), .apiVersion = VK_API_VERSION_1_3};
   VkInstanceCreateInfo ici = {ST(INSTANCE_CREATE_INFO), .pApplicationInfo = &ai};
   VkInstance I;
   C(vkCreateInstance(&ici, 0, &I));
   uint32_t pc = 1;
   vkEnumeratePhysicalDevices(I, &pc, &P);
   if (!pc) {
      puts("no dev");
      return 1;
   }
   vkGetPhysicalDeviceMemoryProperties(P, &mp);
   VkPhysicalDeviceVulkan13Features f3 = {
         ST(PHYSICAL_DEVICE_VULKAN_1_3_FEATURES), .dynamicRendering = 1};
   VkPhysicalDeviceVulkan12Features f2 = {ST(PHYSICAL_DEVICE_VULKAN_1_2_FEATURES), &f3,
         .timelineSemaphore = 1, .shaderInt8 = 1, .storageBuffer8BitAccess = 1};
   float pr = 1;
   VkDeviceQueueCreateInfo q = {
         ST(DEVICE_QUEUE_CREATE_INFO), .queueCount = 1, .pQueuePriorities = &pr};
   VkDeviceCreateInfo d = {
         ST(DEVICE_CREATE_INFO), &f2, .queueCreateInfoCount = 1, .pQueueCreateInfos = &q};
   C(vkCreateDevice(P, &d, 0, &D));
   vkGetDeviceQueue(D, 0, 0, &Q);
   VkCommandPoolCreateInfo cpi = {ST(COMMAND_POOL_CREATE_INFO), .flags = 2};
   C(vkCreateCommandPool(D, &cpi, 0, &CP));
   double t0 = now();
   if (!strcmp(w, "copy")) {
      uint32_t W = 1021, H = 777;
      Buf a = mk(W * H * 4), b = mk(W * H * 4), e = mk(W * H * 4);
      for (uint32_t i = 0; i < W * H; i++)
         a.p[i] = i * 2654435761u;
      VkDeviceMemory m[2];
      VkImage im[2];
      for (int i = 0; i < 2; i++)
         im[i] = img(W, H, VK_FORMAT_R8G8B8A8_UNORM, 3 | VK_IMAGE_USAGE_SAMPLED_BIT,
               &m[i], 0, 0);
      int bad = 0;
      for (int k = 0; k < 50; k++) {
         memset(b.p, 0, W * H * 4);
         VkCommandBuffer B = cb();
         for (int i = 0; i < 2; i++)
            lay(B, im[i], 0, 0, 1);
         VkBufferImageCopy r = {
               .imageSubresource = {1, 0, 0, 1}, .imageExtent = {W, H, 1}};
         vkCmdCopyBufferToImage(B, a.b, im[0], 1, 1, &r);
         bar(B);
         VkImageCopy ic = {{1, 0, 0, 1}, {0}, {1, 0, 0, 1}, {0}, {W, H, 1}};
         vkCmdCopyImage(B, im[0], 1, im[1], 1, 1, &ic);
         bar(B);
         vkCmdCopyImageToBuffer(B, im[1], 1, b.b, 1, &r);
         vkCmdFillBuffer(B, e.b, 0, VK_WHOLE_SIZE, k + 1);
         bar(B);
         go(B);
         bad += !!memcmp(a.p, b.p, W * H * 4);
         for (uint32_t i = 0; i < W * H; i++)
            if (e.p[i] != k + 1) {
               bad++;
               break;
            }
      }
      snprintf(x, 256, "buffer->image->image->buffer + fill, 50 rounds, bad=%d", bad);
      res(w, !bad, x, now() - t0);
      return bad;
   }
   if (!strcmp(w, "gfx")) {
      uint32_t W = 1920, H = 1080;
      VkDeviceMemory m, dm;
      VkImageView vw, dv;
      VkImage im = img(W, H, VK_FORMAT_R8G8B8A8_UNORM,
                    1 | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, &m, &vw, 0),
              di = img(W, H, VK_FORMAT_D32_SFLOAT,
                    VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, &dm, &dv, 1);
      Buf o = mk(W * H * 4);
      VkPushConstantRange pcr = {1, 0, 12};
      VkPipelineLayoutCreateInfo pl = {ST(PIPELINE_LAYOUT_CREATE_INFO),
            .pushConstantRangeCount = 1, .pPushConstantRanges = &pcr};
      VkPipelineLayout L;
      C(vkCreatePipelineLayout(D, &pl, 0, &L));
      VkPipelineShaderStageCreateInfo ss[2] = {
            {ST(PIPELINE_SHADER_STAGE_CREATE_INFO), .stage = 1,
                  .module = sh(sd, "tri.vert"), .pName = "main"},
            {ST(PIPELINE_SHADER_STAGE_CREATE_INFO), .stage = 16,
                  .module = sh(sd, "tri.frag"), .pName = "main"}};
      VkPipelineVertexInputStateCreateInfo vi = {
            ST(PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO)};
      VkPipelineInputAssemblyStateCreateInfo ia = {
            ST(PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO), .topology = 3};
      VkViewport vp = {0, 0, W, H, 0, 1};
      VkRect2D sc = {{0, 0}, {W, H}};
      VkPipelineViewportStateCreateInfo vs = {ST(PIPELINE_VIEWPORT_STATE_CREATE_INFO),
            .viewportCount = 1, .pViewports = &vp, .scissorCount = 1, .pScissors = &sc};
      VkPipelineRasterizationStateCreateInfo rs = {
            ST(PIPELINE_RASTERIZATION_STATE_CREATE_INFO), .lineWidth = 1};
      VkPipelineMultisampleStateCreateInfo ms = {
            ST(PIPELINE_MULTISAMPLE_STATE_CREATE_INFO), .rasterizationSamples = 1};
      VkPipelineDepthStencilStateCreateInfo ds = {
            ST(PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO), .depthTestEnable = 1,
            .depthWriteEnable = 1, .depthCompareOp = VK_COMPARE_OP_LESS};
      VkPipelineColorBlendAttachmentState ba = {.colorWriteMask = 15};
      VkPipelineColorBlendStateCreateInfo bs = {
            ST(PIPELINE_COLOR_BLEND_STATE_CREATE_INFO), .attachmentCount = 1,
            .pAttachments = &ba};
      VkFormat cf = VK_FORMAT_R8G8B8A8_UNORM;
      VkPipelineRenderingCreateInfo rc = {ST(PIPELINE_RENDERING_CREATE_INFO),
            .colorAttachmentCount = 1, .pColorAttachmentFormats = &cf,
            .depthAttachmentFormat = VK_FORMAT_D32_SFLOAT};
      VkGraphicsPipelineCreateInfo gp = {ST(GRAPHICS_PIPELINE_CREATE_INFO), &rc,
            .stageCount = 2, .pStages = ss, .pVertexInputState = &vi,
            .pInputAssemblyState = &ia, .pViewportState = &vs, .pRasterizationState = &rs,
            .pMultisampleState = &ms, .pDepthStencilState = &ds, .pColorBlendState = &bs,
            .layout = L};
      VkPipeline X;
      C(vkCreateGraphicsPipelines(D, 0, 1, &gp, 0, &X));
      int bad = 0;
      uint32_t fb = 0;
      double gt = 0;
      for (int k = 0; k < 30; k++) {
         memset(o.p, 0, W * H * 4);
         VkCommandBuffer B = cb();
         lay(B, im, 0, 0, 1);
         lay(B, di, 1, 0, 1);
         VkRenderingAttachmentInfo ca = {ST(RENDERING_ATTACHMENT_INFO), .imageView = vw,
                                         .imageLayout = 1, .loadOp = 1, .storeOp = 0,
                                         .clearValue.color.float32 = {0, 0, 0, 1}},
                                   da = {ST(RENDERING_ATTACHMENT_INFO), .imageView = dv,
                                         .imageLayout = 1, .loadOp = 1, .storeOp = 1,
                                         .clearValue.depthStencil.depth = 1};
         VkRenderingInfo ri = {ST(RENDERING_INFO), .renderArea = sc, .layerCount = 1,
               .colorAttachmentCount = 1, .pColorAttachments = &ca,
               .pDepthAttachment = &da};
         vkCmdBeginRendering(B, &ri);
         vkCmdBindPipeline(B, 0, X);
         float p1[3] = {0.3f, 1.f, 1}, p2[3] = {0.7f, 0.f, 1};
         vkCmdPushConstants(B, L, 1, 0, 12, p1);
         vkCmdDraw(B, 3, 1, 0, 0);
         vkCmdPushConstants(B, L, 1, 0, 12, p2);
         for (int j = 0; j < 50; j++)
            vkCmdDraw(B, 3, 1, 0, 0);
         vkCmdEndRendering(B);
         bar(B);
         VkBufferImageCopy r = {
               .imageSubresource = {1, 0, 0, 1}, .imageExtent = {W, H, 1}};
         vkCmdCopyImageToBuffer(B, im, 1, o.b, 1, &r);
         bar(B);
         double t = now();
         go(B);
         gt += now() - t;
         uint32_t e = 0;
         for (uint32_t y = 0; y < H; y++)
            for (uint32_t i = 0; i < W; i++) {
               uint32_t ex = 0xff0000ffu | (i & 255) << 8 | (y & 255) << 16;
               if (o.p[y * W + i] != ex) {
                  if (!e && !bad)
                     fb = o.p[y * W + i];
                  e++;
               }
            }
         bad += !!e;
      }
      snprintf(x, 256, "1080p colour+depth, 30 frames, bad=%d first=%08x, %.2f ms/frame",
            bad, fb, gt / 30);
      res(w, !bad, x, now() - t0);
      return bad;
   }
   if (!strcmp(w, "manycb") || !strcmp(w, "timeline") || !strcmp(w, "indirect")) {
      VkDescriptorSetLayoutBinding lb = {0, 7, 1, 32};
      VkDescriptorSetLayoutCreateInfo li = {
            ST(DESCRIPTOR_SET_LAYOUT_CREATE_INFO), .bindingCount = 1, .pBindings = &lb};
      VkDescriptorSetLayout L;
      C(vkCreateDescriptorSetLayout(D, &li, 0, &L));
      VkPipelineLayoutCreateInfo pl = {
            ST(PIPELINE_LAYOUT_CREATE_INFO), .setLayoutCount = 1, .pSetLayouts = &L};
      VkPipelineLayout PL;
      C(vkCreatePipelineLayout(D, &pl, 0, &PL));
      VkComputePipelineCreateInfo ci = {ST(COMPUTE_PIPELINE_CREATE_INFO),
            .stage = {ST(PIPELINE_SHADER_STAGE_CREATE_INFO), .stage = 32,
                  .module = sh(sd, "inc.comp"), .pName = "main"},
            .layout = PL};
      VkPipeline X;
      C(vkCreateComputePipelines(D, 0, 1, &ci, 0, &X));
      VkDescriptorPoolSize ps = {7, 1};
      VkDescriptorPoolCreateInfo dp = {ST(DESCRIPTOR_POOL_CREATE_INFO), .maxSets = 1,
            .poolSizeCount = 1, .pPoolSizes = &ps};
      VkDescriptorPool DP;
      C(vkCreateDescriptorPool(D, &dp, 0, &DP));
      VkDescriptorSetAllocateInfo da = {ST(DESCRIPTOR_SET_ALLOCATE_INFO),
            .descriptorPool = DP, .descriptorSetCount = 1, .pSetLayouts = &L};
      VkDescriptorSet S;
      C(vkAllocateDescriptorSets(D, &da, &S));
      Buf b = mk(4096), ind = mk(4096);
      ind.p[0] = 3;
      ind.p[1] = 5;
      ind.p[2] = 7;
      b.p[0] = 0;
      VkDescriptorBufferInfo bi = {b.b, 0, VK_WHOLE_SIZE};
      VkWriteDescriptorSet wr = {ST(WRITE_DESCRIPTOR_SET), .dstSet = S,
            .descriptorCount = 1, .descriptorType = 7, .pBufferInfo = &bi};
      vkUpdateDescriptorSets(D, 1, &wr, 0, 0);
      int N = !strcmp(w, "manycb") ? 700 : !strcmp(w, "timeline") ? 300 : 20;
      static VkCommandBuffer B[700];
      int in = w[0] == 'i';
      for (int i = 0; i < N; i++) {
         B[i] = cb();
         vkCmdBindPipeline(B[i], 1, X);
         vkCmdBindDescriptorSets(B[i], 1, PL, 0, 1, &S, 0, 0);
         if (in)
            vkCmdDispatchIndirect(B[i], ind.b, 0);
         else
            vkCmdDispatch(B[i], 1, 1, 1);
         bar(B[i]);
         C(vkEndCommandBuffer(B[i]));
      }
      if (w[0] == 't') {
         VkSemaphoreTypeCreateInfo ty = {
               ST(SEMAPHORE_TYPE_CREATE_INFO), .semaphoreType = 1};
         VkSemaphoreCreateInfo si = {ST(SEMAPHORE_CREATE_INFO), &ty};
         VkSemaphore s;
         C(vkCreateSemaphore(D, &si, 0, &s));
         for (uint64_t i = 0; i < N; i++) {
            uint64_t wv = i + 1, sv = i + 2;
            VkTimelineSemaphoreSubmitInfo ts = {ST(TIMELINE_SEMAPHORE_SUBMIT_INFO),
                  .waitSemaphoreValueCount = 1, .pWaitSemaphoreValues = &wv,
                  .signalSemaphoreValueCount = 1, .pSignalSemaphoreValues = &sv};
            VkPipelineStageFlags st = 0x10000;
            VkSubmitInfo su = {ST(SUBMIT_INFO), &ts, 1, &s, &st, 1, &B[i], 1, &s};
            C(vkQueueSubmit(Q, 1, &su, 0));
         }
         struct timespec z = {0, 50000000};
         nanosleep(&z, 0);
         uint32_t before = ((volatile uint32_t *)b.p)[0];
         VkSemaphoreSignalInfo sg = {
               ST(SEMAPHORE_SIGNAL_INFO), .semaphore = s, .value = 1};
         C(vkSignalSemaphore(D, &sg));
         uint64_t lv = N + 1;
         VkSemaphoreWaitInfo wi = {ST(SEMAPHORE_WAIT_INFO), .semaphoreCount = 1,
               .pSemaphores = &s, .pValues = &lv};
         C(vkWaitSemaphores(D, &wi, 8000000000ull));
         int ok = before == 0 && b.p[0] == N * 64;
         snprintf(x, 256,
               "300 chained submits behind a host signal, before=%u after=%u want %d",
               before, b.p[0], N * 64);
         res(w, ok, x, now() - t0);
         return !ok;
      }
      VkSubmitInfo su = {ST(SUBMIT_INFO), .commandBufferCount = N, .pCommandBuffers = B};
      VkFenceCreateInfo fi = {ST(FENCE_CREATE_INFO)};
      VkFence F;
      C(vkCreateFence(D, &fi, 0, &F));
      C(vkQueueSubmit(Q, 1, &su, F));
      C(vkWaitForFences(D, 1, &F, 1, 8000000000ull));
      uint32_t want = N * 64 * (in ? 105 : 1);
      snprintf(x, 256, "%d command buffers in one submit, count=%u want %u", N, b.p[0],
            want);
      res(w, b.p[0] == want, x, now() - t0);
      return b.p[0] != want;
   }
   if (!strcmp(w, "churn")) {
      int bad = 0;
      srand(1);
      for (int i = 0; i < 300; i++) {
         uint64_t s = (uint64_t)(rand() % (i % 10 ? 64 : 65536) + 1) * 1024;
         Buf b = mk(s);
         b.p[0] = 0;
         VkCommandBuffer B = cb();
         vkCmdFillBuffer(B, b.b, 0, VK_WHOLE_SIZE, i ^ 0x5a5a);
         bar(B);
         go(B);
         if (b.p[0] != (i ^ 0x5a5a) || b.p[s / 4 - 1] != (i ^ 0x5a5a))
            bad++;
         rm(b);
      }
      snprintf(x, 256, "300 alloc/fill/free cycles up to 64 MiB, bad=%d", bad);
      res(w, !bad, x, now() - t0);
      return bad;
   }
   if (!strcmp(w, "big")) {
      int n = 0, bad = 0;
      Buf b[8];
      uint64_t s = 512ull << 20;
      for (; n < 6; n++) {
         b[n] = mk(s);
         VkCommandBuffer B = cb();
         vkCmdFillBuffer(B, b[n].b, 0, VK_WHOLE_SIZE, n + 77);
         bar(B);
         go(B);
      }
      for (int i = 0; i < n; i++)
         for (uint64_t j = 0; j < s / 4; j += 4099)
            if (b[i].p[j] != i + 77) {
               bad++;
               break;
            }
      for (int i = 0; i < n; i++)
         rm(b[i]);
      snprintf(x, 256, "%d x 512 MiB live at once, bad=%d", n, bad);
      res(w, !bad, x, now() - t0);
      return bad;
   }
   if (!strcmp(w, "bytes")) {
      /* Byte loads and stores at every alignment, with descriptor ranges that end exactly
       * at the last byte. Bytes around the target must survive. */
      VkDescriptorSetLayoutBinding lb[2] = {{0, 7, 1, 32}, {1, 7, 1, 32}};
      VkDescriptorSetLayoutCreateInfo li = {
            ST(DESCRIPTOR_SET_LAYOUT_CREATE_INFO), .bindingCount = 2, .pBindings = lb};
      VkDescriptorSetLayout L;
      C(vkCreateDescriptorSetLayout(D, &li, 0, &L));
      VkPushConstantRange pr = {32, 0, 12};
      VkPipelineLayoutCreateInfo pl = {ST(PIPELINE_LAYOUT_CREATE_INFO),
            .setLayoutCount = 1, .pSetLayouts = &L, .pushConstantRangeCount = 1,
            .pPushConstantRanges = &pr};
      VkPipelineLayout PL;
      C(vkCreatePipelineLayout(D, &pl, 0, &PL));
      VkComputePipelineCreateInfo ci = {ST(COMPUTE_PIPELINE_CREATE_INFO),
            .stage = {ST(PIPELINE_SHADER_STAGE_CREATE_INFO), .stage = 32,
                  .module = sh(sd, "bytes.comp"), .pName = "main"},
            .layout = PL};
      VkPipeline X;
      C(vkCreateComputePipelines(D, 0, 1, &ci, 0, &X));
      VkDescriptorPoolSize ps = {7, 2};
      VkDescriptorPoolCreateInfo pi = {ST(DESCRIPTOR_POOL_CREATE_INFO), .maxSets = 1,
            .poolSizeCount = 1, .pPoolSizes = &ps};
      VkDescriptorPool DP;
      C(vkCreateDescriptorPool(D, &pi, 0, &DP));
      VkDescriptorSetAllocateInfo sa = {ST(DESCRIPTOR_SET_ALLOCATE_INFO),
            .descriptorPool = DP, .descriptorSetCount = 1, .pSetLayouts = &L};
      VkDescriptorSet S;
      C(vkAllocateDescriptorSets(D, &sa, &S));
      enum { M = 8192 };
      Buf ba = mk(M), bb = mk(M);
      uint8_t *pa = (uint8_t *)ba.p, *pb = (uint8_t *)bb.p;
      uint32_t sizes[] = {1, 2, 3, 4, 5, 7, 8, 9, 63, 64, 65, 127, 1021, 4099};
      int bad = 0, cases = 0;
      for (int k = 0; k < 14; k++)
         for (uint32_t so = 0; so < 4; so++)
            for (uint32_t d0 = 0; d0 < 4; d0++) {
               uint32_t n = sizes[k], pc3[3] = {n, so, d0};
               for (int i = 0; i < M; i++) {
                  pa[i] = i * 37 + k + 1;
                  pb[i] = 0xc3;
               }
               VkDescriptorBufferInfo di[2] = {{ba.b, 0, so + n}, {bb.b, 0, d0 + n}};
               VkWriteDescriptorSet wr[2] = {
                     {ST(WRITE_DESCRIPTOR_SET), .dstSet = S, .dstBinding = 0,
                           .descriptorCount = 1, .descriptorType = 7, .pBufferInfo = di},
                     {ST(WRITE_DESCRIPTOR_SET), .dstSet = S, .dstBinding = 1,
                           .descriptorCount = 1, .descriptorType = 7,
                           .pBufferInfo = di + 1}};
               vkUpdateDescriptorSets(D, 2, wr, 0, 0);
               VkCommandBuffer B = cb();
               vkCmdBindPipeline(B, 1, X);
               vkCmdBindDescriptorSets(B, 1, PL, 0, 1, &S, 0, 0);
               vkCmdPushConstants(B, PL, 32, 0, 12, pc3);
               vkCmdDispatch(B, (n + 63) / 64, 1, 1);
               bar(B);
               go(B);
               int e = 0;
               for (uint32_t i = 0; i < M; i++) {
                  uint8_t want = i >= d0 && i < d0 + n
                                       ? (uint8_t)(pa[so + n - 1 - (i - d0)] ^ 0x5a)
                                       : 0xc3;
                  e += pb[i] != want;
               }
               cases++;
               if (e && !bad++)
                  snprintf(x, 128, "first failure: n=%u src+%u dst+%u, %d wrong bytes; ",
                        n, so, d0, e);
            }
      char y[300];
      snprintf(y, 300, "%s%d of %d cases wrong", x, bad, cases);
      res(w, !bad, y, now() - t0);
      return !!bad;
   }
   return 9;
}
