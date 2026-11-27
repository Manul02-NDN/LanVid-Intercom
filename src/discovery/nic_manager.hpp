#pragma once

#include <string>
#include <vector>

#include "lanvid_intercom/intercom_types.h"

namespace lvi {

class NicManager {
public:
    static std::vector<LviNetInterface> list_interfaces(bool include_disconnected = false);
    static std::string resolve_advertised_ipv4(const std::string& bind_ip);
};

}  // namespace lvi
