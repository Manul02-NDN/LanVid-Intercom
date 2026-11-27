#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace lvi {

class MdnsAdvertiser {
public:
    MdnsAdvertiser();
    ~MdnsAdvertiser();

    MdnsAdvertiser(const MdnsAdvertiser&) = delete;
    MdnsAdvertiser& operator=(const MdnsAdvertiser&) = delete;

    bool start(const std::string& instance_name, uint16_t port,
               const std::vector<std::pair<std::string, std::string>>& txt_records = {},
               const std::string& service_type = "_lanvid._udp");
    void stop();
    bool is_running() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace lvi
