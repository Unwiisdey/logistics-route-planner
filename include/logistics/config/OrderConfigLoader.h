#pragma once
#include "logistics/model/Order.h"
#include <filesystem>
#include <iosfwd>
#include "logistics/model/OrderList.h"

namespace logistics {
struct OrderScenario {
    OrderList initial_orders;
    OrderList dynamic_orders;  // Stable ordering by release time.
};
class OrderConfigLoader {
public:
    static OrderScenario load(const std::filesystem::path& path);
    static OrderScenario read(std::istream& input);
};
}  // namespace logistics
