#include <arpa/inet.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/sysctl.h>
#include <unistd.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "host_stats.h"

static int failures = 0;

#define CHECK(cond) \
   do { if (!(cond)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

template <typename T>
static const T* ok(const darwin::host_result<T>& r)
{
   if (const auto* e = std::get_if<darwin::host_error>(&r)) {
      std::fprintf(stderr, "%s failed: %d %s\n", e->operation.c_str(), e->code, e->message.c_str());
      ++failures;
      return nullptr;
   }
   return &std::get<T>(r);
}

template <typename T>
static T sysctl_value(const char* name)
{
   T value{};
   size_t size = sizeof(value);
   if (sysctlbyname(name, &value, &size, nullptr, 0) != 0)
      std::abort();
   return value;
}

static void test_memory()
{
   const auto r = darwin::host_memory();
   const auto* m = ok(r);
   if (!m)
      return;
   CHECK(m->total == sysctl_value<uint64_t>("hw.memsize"));
   CHECK(m->used > 0);
   CHECK(m->used <= m->total);
   CHECK(m->swap_used <= m->swap_total);
}

static void test_cpu_ticks()
{
   const auto first = darwin::host_cpu_ticks();
   const auto* a = ok(first);
   if (!a)
      return;
   CHECK(a->size() == static_cast<size_t>(sysctl_value<int>("hw.logicalcpu")));

   volatile uint64_t sink = 0;
   for (uint64_t i = 0; i < 400000000ull; i++)
      sink += i;

   const auto second = darwin::host_cpu_ticks();
   const auto* b = ok(second);
   if (!b || a->size() != b->size())
      return;
   uint64_t before = 0, after = 0;
   for (size_t i = 0; i < a->size(); i++) {
      CHECK((*b)[i].user >= (*a)[i].user);
      CHECK((*b)[i].idle >= (*a)[i].idle);
      before += (*a)[i].user + (*a)[i].system + (*a)[i].idle + (*a)[i].nice;
      after += (*b)[i].user + (*b)[i].system + (*b)[i].idle + (*b)[i].nice;
   }
   CHECK(after > before);
}

static void test_process_memory()
{
   const auto r0 = darwin::process_memory_self();
   const auto* before = ok(r0);
   if (!before)
      return;
   CHECK(before->resident > 0);
   CHECK(before->virtual_size >= before->resident);

   const size_t size = size_t{64} << 20;
   const size_t page = static_cast<size_t>(sysctl_value<int>("hw.pagesize"));
   volatile char* block = static_cast<volatile char*>(mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0));
   CHECK(block != MAP_FAILED);
   for (size_t offset = 0; offset < size; offset += page)
      block[offset] = 1;

   const auto r1 = darwin::process_memory_self();
   const auto* after = ok(r1);
   if (after)
      CHECK(after->resident >= before->resident + size / 2);
   munmap(const_cast<char*>(block), size);
}

static void test_process_io()
{
   const auto r0 = darwin::process_io_self();
   const auto* a = ok(r0);
   const auto r1 = darwin::process_io_self();
   const auto* b = ok(r1);
   if (a && b) {
      CHECK(b->read_bytes >= a->read_bytes);
      CHECK(b->write_bytes >= a->write_bytes);
   }
}

static const darwin::network_interface* find(const std::vector<darwin::network_interface>& v, const char* name)
{
   auto it = std::find_if(v.begin(), v.end(), [&](const auto& n) { return n.name == name; });
   return it == v.end() ? nullptr : &*it;
}

static void test_network()
{
   const auto r0 = darwin::host_network();
   const auto* before = ok(r0);
   if (!before)
      return;
   const auto* lo_before = find(*before, "lo0");
   CHECK(lo_before != nullptr);
   if (!lo_before)
      return;
   CHECK(lo_before->loopback);
   const uint64_t tx = lo_before->tx_bytes;

   int sock = socket(AF_INET, SOCK_DGRAM, 0);
   sockaddr_in to{};
   to.sin_family = AF_INET;
   to.sin_port = htons(9);
   inet_pton(AF_INET, "127.0.0.1", &to.sin_addr);
   const std::vector<char> payload(1024, 'x');
   for (int i = 0; i < 16; i++)
      sendto(sock, payload.data(), payload.size(), 0, reinterpret_cast<sockaddr*>(&to), sizeof(to));
   close(sock);

   const auto r1 = darwin::host_network();
   const auto* after = ok(r1);
   if (!after)
      return;
   const auto* lo_after = find(*after, "lo0");
   CHECK(lo_after != nullptr);
   if (lo_after)
      CHECK(lo_after->tx_bytes >= tx + payload.size() * 16);
}

int main()
{
   test_memory();
   test_cpu_ticks();
   test_process_memory();
   test_process_io();
   test_network();
   return failures == 0 ? 0 : 1;
}
