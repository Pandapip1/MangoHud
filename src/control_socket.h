#pragma once
#ifndef MANGOHUD_CONTROL_SOCKET_H
#define MANGOHUD_CONTROL_SOCKET_H

#include <string>

int control_socket_listen(const std::string& name, int backlog);
int control_socket_send_flags();
void control_socket_prepare_client(int client);

#endif
