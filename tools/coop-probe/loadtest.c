#include <vulkan/vulkan.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
static void die(const char* m, VkResult r){ printf("FAIL %s res=%d\n", m, (int)r); fflush(stdout); exit(1); }
int main(int argc, char** argv){
  setvbuf(stdout, NULL, _IONBF, 0);
  FILE* f = fopen(argv[1], "rb"); if(!f){ printf("cannot open spv\n"); return 1; }
  fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
  uint32_t* code = malloc(sz); if(fread(code, 1, sz, f) != (size_t)sz){ printf("read fail\n"); return 1; } fclose(f);
  VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO};
  app.pApplicationName = "loadtest"; app.apiVersion = VK_API_VERSION_1_3;
  VkInstanceCreateInfo ici = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO}; ici.pApplicationInfo = &app;
  VkInstance inst; VkResult r = vkCreateInstance(&ici, NULL, &inst); if(r) die("instance", r);
  uint32_t ndev = 0; vkEnumeratePhysicalDevices(inst, &ndev, NULL);
  VkPhysicalDevice* devs = malloc(sizeof(VkPhysicalDevice)*ndev);
  vkEnumeratePhysicalDevices(inst, &ndev, devs);
  VkPhysicalDevice phys = devs[0];
  for(uint32_t i=0;i<ndev;i++){ VkPhysicalDeviceProperties p; vkGetPhysicalDeviceProperties(devs[i], &p);
    if(p.vendorID==0x1002 && p.deviceType==VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU){ phys = devs[i]; break; } }
  VkPhysicalDeviceCooperativeMatrixFeaturesKHR cmf = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COOPERATIVE_MATRIX_FEATURES_KHR};
  cmf.cooperativeMatrix = VK_TRUE;
  VkPhysicalDeviceShaderFloat16Int8FeaturesKHR f16f = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT16_INT8_FEATURES_KHR};
  f16f.shaderFloat16 = VK_TRUE; f16f.shaderInt8 = VK_TRUE; cmf.pNext = &f16f;
  VkPhysicalDeviceFeatures2 feats = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
  feats.pNext = &cmf;
  uint32_t nqf=0; vkGetPhysicalDeviceQueueFamilyProperties(phys, &nqf, NULL);
  VkQueueFamilyProperties* qfs = malloc(sizeof(VkQueueFamilyProperties)*nqf);
  vkGetPhysicalDeviceQueueFamilyProperties(phys, &nqf, qfs);
  uint32_t qf=0; for(uint32_t i=0;i<nqf;i++) if((qfs[i].queueFlags & VK_QUEUE_COMPUTE_BIT) && !(qfs[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)){ qf=i; break; }
  float prio=1.0f;
  VkDeviceQueueCreateInfo qci = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
  qci.queueFamilyIndex=qf; qci.queueCount=1; qci.pQueuePriorities=&prio;
  const char* exts[] = {VK_KHR_COOPERATIVE_MATRIX_EXTENSION_NAME};
  VkDeviceCreateInfo dci = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
  dci.pNext = &feats; dci.queueCreateInfoCount=1; dci.pQueueCreateInfos=&qci;
  dci.enabledExtensionCount=1; dci.ppEnabledExtensionNames=exts;
  VkDevice dev; r = vkCreateDevice(phys, &dci, NULL, &dev); if(r) die("device", r);
  VkQueue q; vkGetDeviceQueue(dev, qf, 0, &q);
  uint64_t sizes[4] = {256, 256, 1024, 1024};
  VkBuffer bufs[4]; VkDeviceMemory mems[4];
  VkPhysicalDeviceMemoryProperties mp; vkGetPhysicalDeviceMemoryProperties(phys, &mp);
  for(int i=0;i<4;i++){
    VkBufferCreateInfo bci = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bci.size=sizes[i]; bci.usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT; bci.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
    r = vkCreateBuffer(dev, &bci, NULL, &bufs[i]); if(r) die("buffer", r);
    VkMemoryRequirements mr; vkGetBufferMemoryRequirements(dev, bufs[i], &mr);
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize=mr.size;
    uint32_t mt=0;
    for(uint32_t m=0;m<mp.memoryTypeCount;m++) if((mr.memoryTypeBits>>m & 1) && (mp.memoryTypes[m].propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)){ mt=m; break; }
    ai.memoryTypeIndex=mt;
    r = vkAllocateMemory(dev, &ai, NULL, &mems[i]); if(r) die("alloc", r);
    vkBindBufferMemory(dev, bufs[i], mems[i], 0);
  }
  unsigned char* data[4];
  for(int i=0;i<4;i++){ vkMapMemory(dev, mems[i], 0, sizes[i], 0, (void**)&data[i]); memset(data[i], 0, sizes[i]); }
  int mode = argc > 2 ? atoi(argv[2]) : 0;
  if(mode == 1){ data[0][0] = 1; data[1][0] = 1; }
  else if(mode == 2){ data[0][0] = 1; data[1][3] = 1; }
  else if(mode == 3){ data[0][0] = 1; data[1][48] = 1; }
  else { data[0][5] = 1; data[1][5*16 + 3] = 1; }
  for(int i=0;i<4;i++) vkUnmapMemory(dev, mems[i]);
  VkShaderModuleCreateInfo sci = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  sci.codeSize=sz; sci.pCode=code;
  VkShaderModule mod; r = vkCreateShaderModule(dev, &sci, NULL, &mod); if(r) die("shader module", r);
  VkDescriptorSetLayoutBinding binds[4];
  for(int i=0;i<4;i++){ binds[i].binding=i; binds[i].descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; binds[i].descriptorCount=1; binds[i].stageFlags=VK_SHADER_STAGE_COMPUTE_BIT; }
  VkDescriptorSetLayoutCreateInfo dsli = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  dsli.bindingCount=4; dsli.pBindings=binds;
  VkDescriptorSetLayout dsl; r = vkCreateDescriptorSetLayout(dev, &dsli, NULL, &dsl); if(r) die("dsl", r);
  VkPipelineLayoutCreateInfo plci = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  plci.setLayoutCount=1; plci.pSetLayouts=&dsl;
  VkPipelineLayout pl; r = vkCreatePipelineLayout(dev, &plci, NULL, &pl); if(r) die("pipeline layout", r);
  VkPipelineShaderStageCreateInfo stg = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
  stg.stage=VK_SHADER_STAGE_COMPUTE_BIT; stg.module=mod; stg.pName="main";
  VkComputePipelineCreateInfo cpci = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
  cpci.stage=stg; cpci.layout=pl;
  printf("creating pipeline...\n");
  VkPipeline pipe; r = vkCreateComputePipelines(dev, VK_NULL_HANDLE, 1, &cpci, NULL, &pipe); if(r) die("compute pipeline", r);
  printf("pipeline created\n");
  VkDescriptorPoolCreateInfo dpci = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  dpci.maxSets=1; dpci.poolSizeCount=1;
  VkDescriptorPoolSize dps = {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 4};
  dpci.pPoolSizes=&dps;
  VkDescriptorPool pool; r = vkCreateDescriptorPool(dev, &dpci, NULL, &pool); if(r) die("pool", r);
  VkDescriptorSetAllocateInfo dsai = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  dsai.descriptorPool=pool; dsai.descriptorSetCount=1; dsai.pSetLayouts=&dsl;
  VkDescriptorSet ds; r = vkAllocateDescriptorSets(dev, &dsai, &ds); if(r) die("sets", r);
  for(int i=0;i<4;i++){
    VkDescriptorBufferInfo dbi = {bufs[i], 0, sizes[i]};
    VkWriteDescriptorSet w = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w.dstSet=ds; w.dstBinding=i; w.descriptorCount=1; w.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; w.pBufferInfo=&dbi;
    vkUpdateDescriptorSets(dev, 1, &w, 0, NULL);
  }
  VkCommandPoolCreateInfo cp = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  cp.queueFamilyIndex=qf;
  VkCommandPool cpool; r = vkCreateCommandPool(dev, &cp, NULL, &cpool); if(r) die("cmdpool", r);
  VkCommandBufferAllocateInfo cbai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  cbai.commandPool=cpool; cbai.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY; cbai.commandBufferCount=1;
  VkCommandBuffer cmd; vkAllocateCommandBuffers(dev, &cbai, &cmd);
  VkCommandBufferBeginInfo cbbi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  vkBeginCommandBuffer(cmd, &cbbi);
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pl, 0, 1, &ds, 0, NULL);
  vkCmdDispatch(cmd, 1, 1, 1);
  vkEndCommandBuffer(cmd);
  VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO}; si.commandBufferCount=1; si.pCommandBuffers=&cmd;
  r = vkQueueSubmit(q, 1, &si, VK_NULL_HANDLE); if(r) die("submit", r);
  r = vkQueueWaitIdle(q); if(r) die("waitidle", r);
  int32_t* out; vkMapMemory(dev, mems[2], 0, 1024, 0, (void**)&out);
  printf("C nonzero:");
  for(int i=0;i<256;i++) if(out[i]) printf(" [%d]=%d", i, out[i]);
  printf("\nDONE\n");
  vkUnmapMemory(dev, mems[2]);
  return 0;
}
