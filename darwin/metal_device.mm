#include "metal_device.h"

#if !__has_feature(objc_arc)
#error "Objective-C++ sources must be built with -fobjc-arc"
#endif

#import <Metal/Metal.h>
#include <string>

namespace darwin {

host_result<uint64_t> recommended_working_set_bytes(uint64_t registry_id)
{
   @autoreleasepool {
      NSArray<id<MTLDevice>>* devices = MTLCopyAllDevices();
      for (id<MTLDevice> device in devices) {
         if (device.registryID == registry_id)
            return static_cast<uint64_t>(device.recommendedMaxWorkingSetSize);
      }
   }
   return host_error{"MTLCopyAllDevices", 0, "no Metal device has registry ID " + std::to_string(registry_id)};
}

}
