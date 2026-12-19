/* SPDX-License-Identifier: MIT
 * Compile the real common import path with the build's Mesa types. No DRM
 * device is opened. Both Android properties and libdrm are linker doubles.
 */
#include <ac_linux_drm.c>
#include <fcntl.h>
#include <string.h>

#define REQUIRE(test) do { if (!(test)) { \
   fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); exit(1); \
} } while (0)

static const char *soc, *hardware, *board;
static unsigned imports;

int __wrap___system_property_get(const char *key, char *out);
int __wrap_amdgpu_bo_import(amdgpu_device_handle device, enum amdgpu_bo_handle_type type,
                            uint32_t handle, struct amdgpu_bo_import_result *out);

int
__wrap___system_property_get(const char *key, char *out)
{
   const char *value = !strcmp(key, "ro.soc.model") ? soc :
                       !strcmp(key, "ro.hardware") ? hardware :
                       !strcmp(key, "ro.board.platform") ? board : "";
   strcpy(out, value);
   return strlen(value);
}

int
__wrap_amdgpu_bo_import(amdgpu_device_handle device, enum amdgpu_bo_handle_type type,
                        uint32_t handle, struct amdgpu_bo_import_result *out)
{
   imports++;
   out->buf_handle = NULL;
   out->alloc_size = 1024;
   return 0;
}

int main(void)
{
   static const struct {
      enum ac_xclipse_model model;
      const char *soc, *hardware, *board;
      bool blocked;
   } cases[] = {
      {AC_XCLIPSE_530, "", "", "", true},
      {AC_XCLIPSE_UNKNOWN, "", "", "", true},
      {AC_XCLIPSE_NONE, "s5e8845", "", "", true},
      {AC_XCLIPSE_NONE, "unknown", "s5e8845", "", true},
      {AC_XCLIPSE_NONE, "", "", "erd8845", true},
      {AC_XCLIPSE_530, "s5e9925", "", "", true},
      {AC_XCLIPSE_920, "s5e9925", "", "", false},
      {AC_XCLIPSE_NONE, "s5e88450", "", "", false},
      {AC_XCLIPSE_NONE, "", "", "", false},
   };
   const enum amdgpu_bo_handle_type types[] = {
      amdgpu_bo_handle_type_dma_buf_fd, amdgpu_bo_handle_type_gem_flink_name
   };
   ac_drm_device dev = {0};
   struct radeon_info gpu = {0};
   int fds[2];
   REQUIRE(pipe(fds) == 0);
   unsigned refused = 0, passed = 0;
   for (unsigned i = 0; i < ARRAY_SIZE(cases); i++) {
      gpu.xclipse_model = cases[i].model;
      soc = cases[i].soc;
      hardware = cases[i].hardware;
      board = cases[i].board;
      REQUIRE(ac_drm_block_prime_import(&gpu) == cases[i].blocked);
      for (unsigned j = 0; j < ARRAY_SIZE(types); j++) {
         struct ac_drm_bo_import_result result;
         memset(&result, 0xff, sizeof(result));
         imports = 0;
         int rc = ac_drm_bo_import(&dev, &gpu, types[j], fds[0], &result);
         REQUIRE(fcntl(fds[0], F_GETFD) >= 0);
         if (cases[i].blocked) {
            REQUIRE(rc == -EOPNOTSUPP && imports == 0);
            REQUIRE(!result.bo.abo && !result.alloc_size);
            refused++;
         } else {
            REQUIRE(rc == 0 && imports == 1 && result.alloc_size == 1024);
            passed++;
         }
      }
   }
   close(fds[0]);
   close(fds[1]);
   printf("PASS: %u blocked before libdrm, %u control imports via mock, fd retained\n",
          refused, passed);
   return 0;
}
