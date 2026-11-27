#pragma once

#include <string>

#include "lanvid_intercom/intercom_types.h"

namespace lvi {

class ConfigStore {
public:
    static std::string default_config_path();
    static std::string serialize_json(const LviConfig& cfg);
    static bool deserialize_json(const std::string& json, LviConfig& out_cfg);

    static bool load(const std::string& path, LviConfig& out_cfg);
    static bool save(const std::string& path, const LviConfig& cfg);
};

}  // namespace lvi
