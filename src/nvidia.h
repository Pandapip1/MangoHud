#pragma once
#include "gpu_source.h"
#include "process_usage.h"
#include <unistd.h>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include "overlay_params.h"
#include <chrono>
#ifdef HAVE_NVML
#include "loaders/loader_nvml.h"
#endif
#ifdef HAVE_XNVCTRL
#include "loaders/loader_nvctrl.h"
#include "loaders/loader_x11.h"
#endif

class NVIDIA : public GPUMetricsSource {
    public:
        std::shared_ptr<Throttling> throttling;

        bool nvml_available = false;
        bool nvctrl_available = false;

        gpu_metrics copy_metrics() override {
            std::lock_guard<std::mutex> lock(metrics_mutex);
            return metrics;
        };

        void get_samples_and_copy();

        NVIDIA(const char* pciBusId);
        ~NVIDIA() {
            {
                // see ~GPU_fdinfo(): wake a paused sampler
                std::lock_guard<std::mutex> lock(metrics_mutex);
                stop_thread = true;
            }
            cond_var.notify_all();
            if (thread.joinable())
                thread.join();
        };

#ifdef HAVE_NVML
        void nvml_get_process_info() {
            if (!nvml_available || !nvml)
                return;

            unsigned int infoCount = 0;

            std::vector<nvmlProcessInfo_v1_t> cur_process_info(infoCount);
            nvmlReturn_t ret = nvml->nvmlDeviceGetGraphicsRunningProcesses(device, &infoCount, cur_process_info.data());

            if (ret != NVML_ERROR_INSUFFICIENT_SIZE)
                return;

            cur_process_info.resize(infoCount);
            ret = nvml->nvmlDeviceGetGraphicsRunningProcesses(device, &infoCount, cur_process_info.data());

            if (ret != NVML_SUCCESS)
                return;

            process_info = cur_process_info;
        };

        std::vector<int> pids() override {
            std::vector<int> vec;

            for (const auto& proc : process_info)
                vec.push_back(static_cast<int> (proc.pid));

            return vec;
        };

        std::optional<uint64_t> process_gpu_time_ns() override {
            if (!nvml_available || !nvml)
                return std::nullopt;

            unsigned int count = 0;
            nvmlReturn_t ret = nvml->nvmlDeviceGetProcessUtilization(device, nullptr, &count, process_time.last_timestamp_us);
            if (ret != NVML_ERROR_INSUFFICIENT_SIZE && ret != NVML_SUCCESS)
                return std::nullopt;

            std::vector<nvmlProcessUtilizationSample_t> raw(count);
            if (count > 0) {
                ret = nvml->nvmlDeviceGetProcessUtilization(device, raw.data(), &count, process_time.last_timestamp_us);
                if (ret != NVML_SUCCESS)
                    return std::nullopt;
            }

            std::vector<process_sample> samples;
            for (unsigned int i = 0; i < count; i++)
                samples.push_back({raw[i].pid, raw[i].timeStamp, raw[i].smUtil});
            accumulate_gpu_time(process_time, static_cast<uint32_t>(pid), samples);
            return process_time.total_ns;
        };

#endif        

        std::shared_ptr<Throttling> throttling_state() const override {
            return throttling;
        }

        void pause() override {
            paused = true;
            cond_var.notify_one();
        };

        void resume() override {
            std::lock_guard<std::mutex> lock(metrics_mutex);
            paused = false;
            cond_var.notify_one();
        }

    private:
        process_time_state process_time;
        pid_t pid = getpid();
        std::mutex metrics_mutex;
        gpu_metrics metrics;
        std::thread thread;
        std::condition_variable cond_var;
        std::atomic<bool> stop_thread{false};
        std::atomic<bool> paused{false};

#ifdef HAVE_NVML
        nvmlDevice_t device;
        std::chrono::steady_clock::time_point last_slow_poll = {};
        gpu_metrics cached_slow_metrics = {};

        std::vector<nvmlProcessInfo_v1_t> process_info = {};

        void get_instant_metrics_nvml(struct gpu_metrics *metrics, struct overlay_params *params);
        std::shared_ptr<libnvml_loader> nvml = get_libnvml_loader();
#endif

#if defined(HAVE_XNVCTRL) && defined(HAVE_X11)
        Display* display;
        // std::unique_ptr<Display, std::function<void(Display*)>> display;
        int num_coolers;
        int64_t get_nvctrl_fan_speed();
        std::shared_ptr<libnvctrl_loader> nvctrl = get_libnvctrl_loader();

        void get_instant_metrics_xnvctrl(struct gpu_metrics *metrics);
        void parse_token(const std::string& token, std::unordered_map<std::string, std::string>& options);
        bool find_nv_x11(Display*& dpy);
        char* get_attr_target_string(int attr, int target_type, int target_id);
#endif
};
