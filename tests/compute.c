// SPDX-License-Identifier: MIT
// Checks a hash compute shader against the CPU. Usage: SPV=t.spv compute <elements>
// <loops>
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
static double now() {
   struct timespec t;
   clock_gettime(CLOCK_MONOTONIC, &t);
   return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}
int main(int c, char **v) {
   setvbuf(stdout, 0, _IONBF, 0);
   uint32_t n = c > 1 ? atoi(v[1]) : 65536;
   int loops = c > 2 ? atoi(v[2]) : 3;
   VkApplicationInfo ai = {
         VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_1};
   VkInstanceCreateInfo ici = {
         VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai};
   VkInstance I;
   C(vkCreateInstance(&ici, 0, &I));
   uint32_t pc = 1;
   VkPhysicalDevice P;
   vkEnumeratePhysicalDevices(I, &pc, &P);
   if (!pc) {
      puts("no device");
      return 1;
   }
   VkPhysicalDeviceProperties pp;
   vkGetPhysicalDeviceProperties(P, &pp);
   printf("device: %s\n", pp.deviceName);
   float pr = 1;
   VkDeviceQueueCreateInfo q = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
         .queueCount = 1, .pQueuePriorities = &pr};
   VkDeviceCreateInfo d = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
         .queueCreateInfoCount = 1, .pQueueCreateInfos = &q};
   VkDevice D;
   C(vkCreateDevice(P, &d, 0, &D));
   puts("device created");
   VkQueue Q;
   vkGetDeviceQueue(D, 0, 0, &Q);
   VkBuffer b[2];
   uint32_t *m[2];
   VkDeviceMemory M[2];
   for (int i = 0; i < 2; i++) {
      VkBufferCreateInfo bi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = n * 4ull,
            .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT};
      C(vkCreateBuffer(D, &bi, 0, &b[i]));
      VkMemoryRequirements r;
      vkGetBufferMemoryRequirements(D, b[i], &r);
      VkPhysicalDeviceMemoryProperties mp;
      vkGetPhysicalDeviceMemoryProperties(P, &mp);
      uint32_t t = 0;
      while (!((r.memoryTypeBits >> t & 1) && (mp.memoryTypes[t].propertyFlags & 6) == 6))
         t++;
      VkMemoryAllocateInfo a = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
            .allocationSize = r.size, .memoryTypeIndex = t};
      C(vkAllocateMemory(D, &a, 0, &M[i]));
      C(vkBindBufferMemory(D, b[i], M[i], 0));
      C(vkMapMemory(D, M[i], 0, VK_WHOLE_SIZE, 0, (void **)&m[i]));
   }
   VkDescriptorSetLayoutBinding lb[2] = {
         {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT},
         {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT}};
   VkDescriptorSetLayoutCreateInfo li = {
         VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = 2,
         .pBindings = lb};
   VkDescriptorSetLayout L;
   C(vkCreateDescriptorSetLayout(D, &li, 0, &L));
   VkPushConstantRange pcr = {VK_SHADER_STAGE_COMPUTE_BIT, 0, 8};
   VkPipelineLayoutCreateInfo pl = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
         .setLayoutCount = 1, .pSetLayouts = &L, .pushConstantRangeCount = 1,
         .pPushConstantRanges = &pcr};
   VkPipelineLayout PL;
   C(vkCreatePipelineLayout(D, &pl, 0, &PL));
   FILE *f = fopen(getenv("SPV"), "rb");
   static uint32_t s[16384];
   size_t l = fread(s, 1, sizeof s, f);
   VkShaderModuleCreateInfo si = {
         VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = l, .pCode = s};
   VkShaderModule S;
   C(vkCreateShaderModule(D, &si, 0, &S));
   VkComputePipelineCreateInfo ci = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
         .stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
               .stage = VK_SHADER_STAGE_COMPUTE_BIT, .module = S, .pName = "main"},
         .layout = PL};
   VkPipeline X;
   C(vkCreateComputePipelines(D, 0, 1, &ci, 0, &X));
   puts("pipeline created");
   VkDescriptorPoolSize ps = {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2};
   VkDescriptorPoolCreateInfo dp = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
         .maxSets = 1, .poolSizeCount = 1, .pPoolSizes = &ps};
   VkDescriptorPool DP;
   C(vkCreateDescriptorPool(D, &dp, 0, &DP));
   VkDescriptorSetAllocateInfo da = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
         .descriptorPool = DP, .descriptorSetCount = 1, .pSetLayouts = &L};
   VkDescriptorSet DS;
   C(vkAllocateDescriptorSets(D, &da, &DS));
   for (int i = 0; i < 2; i++) {
      VkDescriptorBufferInfo bi = {b[i], 0, VK_WHOLE_SIZE};
      VkWriteDescriptorSet w = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = DS,
            .dstBinding = i, .descriptorCount = 1,
            .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .pBufferInfo = &bi};
      vkUpdateDescriptorSets(D, 1, &w, 0, 0);
   }
   VkCommandPoolCreateInfo cp = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .flags = 2};
   VkCommandPool CP;
   C(vkCreateCommandPool(D, &cp, 0, &CP));
   VkCommandBufferAllocateInfo ca = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
         .commandPool = CP, .commandBufferCount = 1};
   VkCommandBuffer B;
   C(vkAllocateCommandBuffers(D, &ca, &B));
   VkFenceCreateInfo fi = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
   VkFence F;
   C(vkCreateFence(D, &fi, 0, &F));
   int bad = 0;
   for (int k = 0; k < loops; k++) {
      uint32_t pu[2] = {n, 0x1234567u * (k + 1)};
      for (uint32_t i = 0; i < n; i++) {
         m[0][i] = i * 7 + k;
         m[1][i] = 0xdeadbeef;
      }
      VkCommandBufferBeginInfo bg = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
      C(vkBeginCommandBuffer(B, &bg));
      vkCmdBindPipeline(B, VK_PIPELINE_BIND_POINT_COMPUTE, X);
      vkCmdBindDescriptorSets(B, VK_PIPELINE_BIND_POINT_COMPUTE, PL, 0, 1, &DS, 0, 0);
      vkCmdPushConstants(B, PL, VK_SHADER_STAGE_COMPUTE_BIT, 0, 8, pu);
      vkCmdDispatch(B, (n + 63) / 64, 1, 1);
      VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER,
            .srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT,
            .dstAccessMask = VK_ACCESS_HOST_READ_BIT};
      vkCmdPipelineBarrier(B, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &mb, 0, 0, 0, 0);
      C(vkEndCommandBuffer(B));
      VkSubmitInfo su = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1,
            .pCommandBuffers = &B};
      double t = now();
      C(vkQueueSubmit(Q, 1, &su, F));
      C(vkWaitForFences(D, 1, &F, 1, 5000000000ull));
      double e = now() - t;
      C(vkResetFences(D, 1, &F));
      uint32_t er = 0, fst = 0;
      for (uint32_t i = 0; i < n; i++) {
         uint32_t x = (i * 7 + k) ^ pu[1];
         for (int j = 0; j < 16; j++) {
            x ^= x << 13;
            x ^= x >> 17;
            x ^= x << 5;
            x += i * 2654435761u;
         }
         float g = (i & 1023) * 0.5f;
         uint32_t u;
         memcpy(&u, &g, 4);
         x += u;
         if (m[1][i] != x) {
            if (!er++)
               fst = i;
         }
      }
      if (er || k < 3 || k == loops - 1)
         printf("loop %d: %.2f ms, mismatches %u/%u%s\n", k, e, er, n,
               er ? "  <-- BAD" : "");
      if (er) {
         printf(" first bad %u got %08x\n", fst, m[1][fst]);
         if (++bad > 2)
            break;
      }
   }
   vkDestroyFence(D, F, 0);
   vkDestroyCommandPool(D, CP, 0);
   vkDestroyDescriptorPool(D, DP, 0);
   vkDestroyPipeline(D, X, 0);
   vkDestroyShaderModule(D, S, 0);
   vkDestroyPipelineLayout(D, PL, 0);
   vkDestroyDescriptorSetLayout(D, L, 0);
   for (int i = 0; i < 2; i++) {
      vkDestroyBuffer(D, b[i], 0);
      vkFreeMemory(D, M[i], 0);
   }
   vkDestroyDevice(D, 0);
   vkDestroyInstance(I, 0);
   puts(bad ? "RESULT FAIL" : "RESULT PASS");
   return bad;
}
