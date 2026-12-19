// Avoid probing render nodes during software renderer discovery.
#include <xf86drm.h>
int drmGetDevices2(uint32_t flags, drmDevicePtr devices[], int max_devices) { return 0; }
int drmGetDevices(drmDevicePtr devices[], int max_devices) { return 0; }
