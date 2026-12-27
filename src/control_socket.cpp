#include <sys/socket.h>
#include "control_socket.h"
#include "mesa/util/os_socket.h"

int control_socket_listen(const std::string& name, int backlog)
{
   return os_socket_listen_abstract(name.c_str(), backlog);
}

int control_socket_send_flags()
{
   return MSG_NOSIGNAL;
}

void control_socket_prepare_client(int)
{
}
