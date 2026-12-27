#include "gpu_spin.h"

#if !__has_feature(objc_arc)
#error "Objective-C++ sources must be built with -fobjc-arc"
#endif

#import <Metal/Metal.h>
#include <cstdio>

namespace {

constexpr NSUInteger grid_size = 1 << 20;
constexpr NSUInteger group_size = 256;
constexpr NSUInteger buffers_executing = 1;
constexpr NSUInteger buffers_queued_behind = 1;
constexpr NSUInteger buffers_being_encoded = 1;
constexpr NSUInteger buffers_in_flight = buffers_executing + buffers_queued_behind + buffers_being_encoded;

NSString* const kernel_source = @"#include <metal_stdlib>\n"
                                 "using namespace metal;\n"
                                 "kernel void spin(device float* out [[buffer(0)]], uint id [[thread_position_in_grid]]) {"
                                 "  float x = float(id);"
                                 "  for (int i = 0; i < 100000; i++) x = fma(x, 1.0001f, 0.5f);"
                                 "  out[id] = x;"
                                 "}";

}

bool gpu_spin_until(const std::atomic<bool>& stop)
{
   @autoreleasepool {
      id<MTLDevice> device = MTLCreateSystemDefaultDevice();
      NSError* error = nil;
      id<MTLLibrary> library = [device newLibraryWithSource:kernel_source options:nil error:&error];
      if (!library) {
         std::fprintf(stderr, "Metal library failed: %s\n", error.localizedDescription.UTF8String);
         return false;
      }
      id<MTLComputePipelineState> pipeline = [device newComputePipelineStateWithFunction:[library newFunctionWithName:@"spin"] error:&error];
      if (!pipeline) {
         std::fprintf(stderr, "Metal pipeline failed: %s\n", error.localizedDescription.UTF8String);
         return false;
      }
      id<MTLBuffer> output = [device newBufferWithLength:grid_size * sizeof(float) options:MTLResourceStorageModePrivate];
      id<MTLCommandQueue> queue = [device newCommandQueue];

      NSMutableArray<id<MTLCommandBuffer>>* in_flight = [NSMutableArray array];
      const auto drain = [&](NSUInteger keep) {
         while (in_flight.count > keep) {
            id<MTLCommandBuffer> oldest = in_flight.firstObject;
            [oldest waitUntilCompleted];
            [in_flight removeObjectAtIndex:0];
            if (oldest.status != MTLCommandBufferStatusCompleted) {
               std::fprintf(stderr, "Metal command buffer failed: %s\n", oldest.error.localizedDescription.UTF8String);
               return false;
            }
         }
         return true;
      };

      while (!stop) {
         @autoreleasepool {
         id<MTLCommandBuffer> commands = [queue commandBuffer];
         id<MTLComputeCommandEncoder> encoder = [commands computeCommandEncoder];
         [encoder setComputePipelineState:pipeline];
         [encoder setBuffer:output offset:0 atIndex:0];
         [encoder dispatchThreads:MTLSizeMake(grid_size, 1, 1) threadsPerThreadgroup:MTLSizeMake(group_size, 1, 1)];
         [encoder endEncoding];
         [commands commit];
         [in_flight addObject:commands];
         if (!drain(buffers_in_flight - 1))
            return false;
         }
      }
      if (!drain(0))
         return false;
   }
   return true;
}
