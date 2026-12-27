#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include "control_socket.h"

static int failures = 0;

#define CHECK(cond) \
   do { if (!(cond)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static int connect_to(const std::string& path)
{
   sockaddr_un address{};
   address.sun_family = AF_UNIX;
   std::strncpy(address.sun_path, path.c_str(), sizeof(address.sun_path) - 1);
   const int fd = socket(AF_UNIX, SOCK_STREAM, 0);
   if (connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) {
      close(fd);
      return -1;
   }
   return fd;
}

int main()
{
   char directory[] = "/tmp/mangohud-control-test-XXXXXX";
   CHECK(mkdtemp(directory) != nullptr);
   setenv("TMPDIR", directory, 1);
   const std::string path = std::string(directory) + "/mangohud-test";

   const int server = control_socket_listen("test", 1);
   CHECK(server >= 0);

   struct stat status{};
   CHECK(stat(path.c_str(), &status) == 0 && S_ISSOCK(status.st_mode));

   const int client = connect_to(path);
   CHECK(client >= 0);
   const int accepted = accept(server, nullptr, nullptr);
   CHECK(accepted >= 0);
   control_socket_prepare_client(accepted);

   const char message[] = ":hud;";
   CHECK(send(accepted, message, sizeof(message), control_socket_send_flags()) == static_cast<ssize_t>(sizeof(message)));
   char received[sizeof(message)];
   CHECK(recv(client, received, sizeof(received), 0) == static_cast<ssize_t>(sizeof(message)));
   CHECK(std::memcmp(received, message, sizeof(message)) == 0);

   close(client);
   ssize_t sent = 0;
   for (int attempt = 0; attempt < 8 && sent >= 0; attempt++)
      sent = send(accepted, message, sizeof(message), control_socket_send_flags());
   CHECK(sent == -1);
   CHECK(errno == EPIPE);

   CHECK(control_socket_listen("test", 1) < 0);
   CHECK(errno == EADDRINUSE);

   close(accepted);
   close(server);
   const int rebound = control_socket_listen("test", 1);
   CHECK(rebound >= 0);
   close(rebound);

   unlink(path.c_str());
   rmdir(directory);
   return failures == 0 ? 0 : 1;
}
