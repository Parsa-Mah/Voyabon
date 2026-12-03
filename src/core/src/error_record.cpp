// voyabon-core - structured error records implementation.
#include "voyabon/error_record.hpp"

namespace voyabon::core {

nlohmann::json ErrorRecord::toJSON() const {
    nlohmann::json record = nlohmann::json({});
    record["code"] = code;
    record["message"] = message;
    record["context"] = context;
    return record;
}

}  // namespace voyabon::core
