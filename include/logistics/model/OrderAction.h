#pragma once
#include "logistics/model/common.hpp"

namespace logistics {
enum class OrderActionKind { Pickup, Delivery };
struct OrderAction {
    OrderId order_id;
    OrderActionKind kind{OrderActionKind::Delivery};
};
}  // namespace logistics
