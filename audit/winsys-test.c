/* SPDX-License-Identifier: MIT
 * Exercise the real static winsys entry points with zero-initialized devices.
 * No GPU is opened. A call across either import boundary fails the test.
 */
#ifdef TEST_RADV
#include <amd/vulkan/winsys/amdgpu/radv_amdgpu_bo.c>
#include "radv_physical_device.h"
#include "radv_entrypoints.h"
#else
#include <gallium/winsys/amdgpu/drm/amdgpu_bo.c>
#endif
#include <fcntl.h>
#include <stdlib.h>
#include <unistd.h>

#define REQUIRE(test) do { if (!(test)) { \
   fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); exit(1); \
} } while (0)

int __wrap_amdgpu_bo_import(amdgpu_device_handle, enum amdgpu_bo_handle_type,
                            uint32_t, struct amdgpu_bo_import_result *);
int __wrap_drmPrimeFDToHandle(int, int, uint32_t *);

int
__wrap_amdgpu_bo_import(amdgpu_device_handle dev, enum amdgpu_bo_handle_type type,
                        uint32_t handle, struct amdgpu_bo_import_result *result)
{
   fprintf(stderr, "Unexpected libdrm import\n");
   exit(2);
}

int
__wrap_drmPrimeFDToHandle(int fd, int dma_fd, uint32_t *handle)
{
   fprintf(stderr, "Unexpected PRIME conversion\n");
   exit(2);
}

int main(void)
{
   int fds[2];
   REQUIRE(pipe(fds) == 0);
#ifdef TEST_RADV
   static struct radv_amdgpu_winsys ws;
   ws.info.xclipse_model = AC_XCLIPSE_530;
   struct radeon_winsys_bo *bo = (void *)&ws;
   uint64_t size = 0;
   REQUIRE(radv_amdgpu_winsys_bo_from_fd(&ws.base, fds[0], 0, &bo, &size)
           == VK_ERROR_INVALID_EXTERNAL_HANDLE);
   REQUIRE(!bo);
   enum radeon_bo_domain domains = RADEON_DOMAIN_GTT;
   enum radeon_bo_flag flags = RADEON_FLAG_NO_CPU_ACCESS;
   REQUIRE(!radv_amdgpu_bo_get_flags_from_fd(&ws.base, fds[0], &domains, &flags));
   REQUIRE(!domains && !flags);
   static struct radv_physical_device pdev;
   pdev.info.xclipse_model = AC_XCLIPSE_530;
   const VkExternalMemoryHandleTypeFlagBits types[] = {
      VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT,
      VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT,
      VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT,
   };
   for (unsigned i = 0; i < ARRAY_SIZE(types); i++) {
      VkPhysicalDeviceExternalBufferInfo query = {
         .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_BUFFER_INFO,
         .handleType = types[i],
      };
      VkExternalBufferProperties props = {
         .sType = VK_STRUCTURE_TYPE_EXTERNAL_BUFFER_PROPERTIES,
      };
      if (i == 2)
         pdev.info.has_userptr = true;
      radv_GetPhysicalDeviceExternalBufferProperties(radv_physical_device_to_handle(&pdev),
                                                     &query, &props);
      VkExternalMemoryProperties m = props.externalMemoryProperties;
      REQUIRE(!!(m.externalMemoryFeatures & VK_EXTERNAL_MEMORY_FEATURE_IMPORTABLE_BIT) == (i == 2));
      if (i != 2) {
         REQUIRE(m.externalMemoryFeatures & VK_EXTERNAL_MEMORY_FEATURE_EXPORTABLE_BIT);
         REQUIRE(!m.exportFromImportedHandleTypes);
      }
   }
   puts("PASS: RADV import, FD flags, external buffer capabilities");
#else
   static struct amdgpu_winsys aws;
   struct amdgpu_screen_winsys sws = {.aws = &aws, .fd = fds[0]};
   aws.fd = fds[1];
   aws.info.xclipse_model = AC_XCLIPSE_530;
   struct winsys_handle h = {.type = WINSYS_HANDLE_TYPE_FD, .handle = fds[0]};
   REQUIRE(!amdgpu_bo_from_handle(&sws.base, &h, 0, false));
   h.type = WINSYS_HANDLE_TYPE_SHARED;
   REQUIRE(!amdgpu_bo_from_handle(&sws.base, &h, 0, false));
   struct amdgpu_bo_real bo = {0};
   bo.b.type = AMDGPU_BO_REAL_REUSABLE;
   REQUIRE(!amdgpu_bo_get_handle(&sws.base, &bo.b.base, &h));
   h.type = WINSYS_HANDLE_TYPE_KMS;
   REQUIRE(!amdgpu_bo_get_handle(&sws.base, &bo.b.base, &h));
   REQUIRE(bo.b.type == AMDGPU_BO_REAL_REUSABLE && h.handle == (unsigned)fds[0]);
   sws.fd = aws.fd;
   bo.is_shared = true;
   bo.kms_handle = 17;
   REQUIRE(amdgpu_bo_get_handle(&sws.base, &bo.b.base, &h) && h.handle == 17);
   puts("PASS: Gallium FD and flink imports, flink export, KMS cross-fd rejection and same-fd reuse");
#endif
   REQUIRE(fcntl(fds[0], F_GETFD) >= 0);
   close(fds[0]);
   close(fds[1]);
   return 0;
}
