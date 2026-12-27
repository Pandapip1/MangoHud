#include <pthread.h>
#include "thread_name.h"

void set_current_thread_name(const char* name)
{
   pthread_setname_np(pthread_self(), name);
}
