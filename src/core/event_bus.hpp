#pragma once

#include <cstdint>
#include <deque>
#include <mutex>
#include <string_view>

#include "lanvid_intercom/intercom_types.h"

namespace lvi {

class EventBus {
public:
    void set_callback(LviEventCallback cb, void* user_data);
    void emit(LviEventType type, LviState state, LviErrorCode err, uint32_t camera_id,
              std::string_view message);
    int poll(LviEvent& out_event);
    void clear();

private:
    static constexpr size_t kMaxQueued = 256;
    mutable std::mutex mu_;
    std::deque<LviEvent> queue_;
    LviEventCallback cb_ = nullptr;
    void* user_data_ = nullptr;
};

}  // namespace lvi
