#include "host_stats.h"

#include <libproc.h>
#include <mach/mach.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <net/if_types.h>
#include <net/route.h>
#include <sys/sysctl.h>
#include <unistd.h>
#include <cerrno>
#include <cstring>

namespace darwin {

static host_error errno_error(const char* operation)
{
   return {operation, errno, std::strerror(errno)};
}

static host_error kern_error(const char* operation, kern_return_t kr)
{
   return {operation, kr, mach_error_string(kr)};
}

template <typename T>
static host_result<T> sysctl_read(const char* name)
{
   T value{};
   size_t size = sizeof(value);
   if (sysctlbyname(name, &value, &size, nullptr, 0) != 0)
      return errno_error(name);
   return value;
}

host_result<std::vector<cpu_ticks>> host_cpu_ticks()
{
   natural_t count = 0;
   processor_info_array_t info = nullptr;
   mach_msg_type_number_t info_count = 0;
   const kern_return_t kr = host_processor_info(mach_host_self(), PROCESSOR_CPU_LOAD_INFO, &count, &info, &info_count);
   if (kr != KERN_SUCCESS)
      return kern_error("host_processor_info", kr);

   std::vector<cpu_ticks> ticks(count);
   const auto* load = reinterpret_cast<const processor_cpu_load_info_data_t*>(info);
   for (natural_t i = 0; i < count; i++)
      ticks[i] = {
         load[i].cpu_ticks[CPU_STATE_USER],
         load[i].cpu_ticks[CPU_STATE_SYSTEM],
         load[i].cpu_ticks[CPU_STATE_IDLE],
         load[i].cpu_ticks[CPU_STATE_NICE],
      };

   vm_deallocate(mach_task_self(), reinterpret_cast<vm_address_t>(info), info_count * sizeof(integer_t));
   return ticks;
}

host_result<memory_info> host_memory()
{
   const auto total = sysctl_read<uint64_t>("hw.memsize");
   if (const auto* e = std::get_if<host_error>(&total))
      return *e;
   const auto swap = sysctl_read<xsw_usage>("vm.swapusage");
   if (const auto* e = std::get_if<host_error>(&swap))
      return *e;

   vm_statistics64_data_t vm{};
   mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
   const kern_return_t kr = host_statistics64(mach_host_self(), HOST_VM_INFO64, reinterpret_cast<host_info64_t>(&vm), &count);
   if (kr != KERN_SUCCESS)
      return kern_error("host_statistics64", kr);

   vm_size_t page_size = 0;
   const kern_return_t pr = host_page_size(mach_host_self(), &page_size);
   if (pr != KERN_SUCCESS)
      return kern_error("host_page_size", pr);

   const uint64_t used_pages = uint64_t{vm.internal_page_count} - vm.purgeable_count + vm.wire_count + vm.compressor_page_count;
   const auto& xsw = std::get<xsw_usage>(swap);
   return memory_info{std::get<uint64_t>(total), used_pages * page_size, xsw.xsu_total, xsw.xsu_used};
}

host_result<process_memory> process_memory_self()
{
   proc_taskinfo task{};
   if (proc_pidinfo(getpid(), PROC_PIDTASKINFO, 0, &task, sizeof(task)) != static_cast<int>(sizeof(task)))
      return errno_error("proc_pidinfo");
   return process_memory{task.pti_resident_size, task.pti_virtual_size};
}

host_result<process_io> process_io_self()
{
   rusage_info_v2 usage{};
   if (proc_pid_rusage(getpid(), RUSAGE_INFO_V2, reinterpret_cast<rusage_info_t*>(&usage)) != 0)
      return errno_error("proc_pid_rusage");
   return process_io{usage.ri_diskio_bytesread, usage.ri_diskio_byteswritten};
}

host_result<std::vector<network_interface>> host_network()
{
   int mib[] = {CTL_NET, PF_ROUTE, 0, 0, NET_RT_IFLIST2, 0};
   size_t size = 0;
   if (sysctl(mib, std::size(mib), nullptr, &size, nullptr, 0) != 0)
      return errno_error("sysctl NET_RT_IFLIST2");
   std::vector<char> buffer(size);
   if (sysctl(mib, std::size(mib), buffer.data(), &size, nullptr, 0) != 0)
      return errno_error("sysctl NET_RT_IFLIST2");

   std::vector<network_interface> interfaces;
   for (size_t offset = 0; offset < size;) {
      const auto* header = reinterpret_cast<const if_msghdr*>(&buffer[offset]);
      if (header->ifm_type == RTM_IFINFO2) {
         const auto* message = reinterpret_cast<const if_msghdr2*>(header);
         char name[IF_NAMESIZE];
         if (if_indextoname(message->ifm_index, name))
            interfaces.push_back({name, message->ifm_data.ifi_ibytes, message->ifm_data.ifi_obytes,
                                  (message->ifm_data.ifi_type == IFT_LOOP)});
      }
      offset += header->ifm_msglen;
   }
   return interfaces;
}

}
