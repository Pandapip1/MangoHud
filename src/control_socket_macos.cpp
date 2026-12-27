#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include "diagnostics.h"
#include "control_socket.h"

namespace {

constexpr const char* directory_variable = "TMPDIR";
constexpr const char* fallback_directory = "/tmp";
constexpr const char* socket_prefix = "mangohud-";

std::string socket_path(const std::string& name)
{
   const char* directory = getenv(directory_variable);
   std::string path = directory ? directory : fallback_directory;
   if (path.back() != '/')
      path += '/';
   return path + socket_prefix + name;
}

bool is_in_use(const sockaddr_un& address)
{
   const int probe = socket(AF_UNIX, SOCK_STREAM, 0);
   if (probe < 0)
      return true;
   const bool connected = connect(probe, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == 0;
   close(probe);
   return connected;
}

}

int control_socket_listen(const std::string& name, int backlog)
{
   const std::string path = socket_path(name);
   sockaddr_un address{};
   address.sun_family = AF_UNIX;
   if (path.size() >= sizeof(address.sun_path)) {
      report_failure("Control socket", "Control socket path is too long ({} bytes): {}", path.size(), path);
      errno = ENAMETOOLONG;
      return -1;
   }
   std::memcpy(address.sun_path, path.c_str(), path.size());

   const int fd = socket(AF_UNIX, SOCK_STREAM, 0);
   if (fd < 0)
      return -1;

   if (bind(fd, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) < 0) {
      if (errno != EADDRINUSE || is_in_use(address) || unlink(path.c_str()) < 0 ||
          bind(fd, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) < 0) {
         const int saved = errno;
         close(fd);
         errno = saved;
         return -1;
      }
   }

   if (listen(fd, backlog) < 0) {
      const int saved = errno;
      close(fd);
      unlink(path.c_str());
      errno = saved;
      return -1;
   }
   return fd;
}

int control_socket_send_flags()
{
   return 0;
}

void control_socket_prepare_client(int client)
{
   const int enabled = 1;
   if (setsockopt(client, SOL_SOCKET, SO_NOSIGPIPE, &enabled, sizeof(enabled)) < 0)
      report_failure("Control socket", "SO_NOSIGPIPE failed on the control client: {}", strerror(errno));
}
