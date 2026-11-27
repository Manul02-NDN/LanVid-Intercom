#include "core/event_bus.hpp"

#include "common/util.hpp"

namespace lvi {

void EventBus::set_callback(LviEventCallback cb, void* user_data) {
    std::lock_guard<std::mutex> lk(mu_);
    cb_ = cb;
    user_data_ = user_data;
}

void EventBus::emit(LviEventType type, LviState state, LviErrorCode err, uint32_t camera_id,
                    std::string_view message) {
    LviEvent ev{};
    ev.type = int32_t(type);
    ev.state = int32_t(state);
    ev.error_code = int32_t(err);
    ev.camera_id = camera_id;
    ev.timestamp_us = detail::now_steady_us();
    detail::copy_cstr(ev.message, message);

    LviEventCallback cb = nullptr;
    void* ud = nullptr;
    {
        std::lock_guard<std::mutex> lk(mu_);
        if (queue_.size() >= kMaxQueued) queue_.pop_front();
        queue_.push_back(ev);
        cb = cb_;
        ud = user_data_;
    }
    if (cb) cb(&ev, ud);
}

int EventBus::poll(LviEvent& out_event) {
    std::lock_guard<std::mutex> lk(mu_);
    if (queue_.empty()) return 0;
    out_event = queue_.front();
    queue_.pop_front();
    return 1;
}

void EventBus::clear() {
    std::lock_guard<std::mutex> lk(mu_);
    queue_.clear();
}

}  // namespace lvi
