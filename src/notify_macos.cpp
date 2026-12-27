#include <fcntl.h>
#include <sys/event.h>
#include <unistd.h>
#include <cerrno>
#include <cstring>
#include <chrono>
#include "diagnostics.h"
#include "config.h"
#include "notify.h"
#include "thread_name.h"

namespace {

constexpr uint32_t watched_events = NOTE_WRITE | NOTE_EXTEND | NOTE_DELETE | NOTE_RENAME;
constexpr auto poll_interval = std::chrono::milliseconds(100);
constexpr auto editor_settle = std::chrono::milliseconds(100);

bool watch(int queue, int& file, const std::string& path)
{
    if (file >= 0)
        close(file);
    file = open(path.c_str(), O_EVTONLY);
    if (file < 0) {
        report_failure("Config reload", "Cannot watch {}: {}", path, strerror(errno));
        return false;
    }
    struct kevent change;
    EV_SET(&change, file, EVFILT_VNODE, EV_ADD | EV_CLEAR, watched_events, 0, nullptr);
    if (kevent(queue, &change, 1, nullptr, 0, nullptr) < 0) {
        report_failure("Config reload", "kevent failed on {}: {}", path, strerror(errno));
        return false;
    }
    return true;
}

void fileChanged(notify_thread* nt)
{
    set_current_thread_name("mangohud-notify");
    overlay_params local_params = *nt->params;
    struct timespec timeout = {0, std::chrono::duration_cast<std::chrono::nanoseconds>(poll_interval).count()};

    while (!nt->quit.load()) {
        struct kevent event;
        const int ready = kevent(nt->fd, nullptr, 0, &event, 1, &timeout);
        if (ready <= 0)
            continue;

        // some editors save to a temp file, delete the original and move the temp file in
        std::this_thread::sleep_for(editor_settle);
        parse_overlay_config(&local_params, getenv("MANGOHUD_CONFIG"), false);
        const bool replaced = event.fflags & (NOTE_DELETE | NOTE_RENAME);
        if (replaced || nt->params->config_file_path != local_params.config_file_path) {
            SPDLOG_DEBUG("Watching config file: {}", local_params.config_file_path.c_str());
            watch(nt->fd, nt->wd, local_params.config_file_path);
        }
        std::lock_guard<std::mutex> lk(nt->mutex);
        *nt->params = local_params;
    }
}

}

bool start_notifier(notify_thread& nt)
{
    nt.quit.store(false);
    nt.fd = kqueue();
    if (nt.fd < 0) {
        report_failure("Config reload", "kqueue failed: {}", strerror(errno));
        return false;
    }

    if (!watch(nt.fd, nt.wd, nt.params->config_file_path)) {
        close(nt.fd);
        nt.fd = -1;
        return false;
    }

    if (nt.thread.joinable())
        nt.thread.join();
    nt.thread = std::thread(fileChanged, &nt);
    return true;
}

notify_thread::~notify_thread()
{
    quit.store(true);
    if (thread.joinable())
        thread.join();

    if (wd >= 0)
        close(wd);
    if (fd >= 0)
        close(fd);
    fd = -1;
}
