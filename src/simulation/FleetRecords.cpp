#include "logistics/simulation/FleetRecords.h"
#include "../structures/Growth.h"

namespace logistics {
VehicleSpecs::VehicleSpecs(const VehicleSpecs& other) {
    if (other.empty()) { return; }
    data_.reset(new FleetVehicleSpec[other.size_]);
    capacity_ = other.size_;
    for (; size_ < other.size_; ++size_) { data_[size_] = other[size_]; }
}

VehicleSpecs& VehicleSpecs::operator=(const VehicleSpecs& other) {
    if (this != &other) { *this = VehicleSpecs(other); }
    return *this;
}

void VehicleSpecs::push_back(FleetVehicleSpec item) {
    if (size_ == capacity_) {
        const auto next = structures::detail::next_capacity(capacity_, sizeof(FleetVehicleSpec));
        std::unique_ptr<FleetVehicleSpec[]> expanded(new FleetVehicleSpec[next]);
        for (std::size_t i = 0; i < size_; ++i) { expanded[i] = std::move(data_[i]); }
        data_ = std::move(expanded);
        capacity_ = next;
    }
    data_[size_++] = std::move(item);
}

void Assignments::push_back(FleetAssignment item) {
    if (size_ == capacity_) {
        const auto next = structures::detail::next_capacity(capacity_, sizeof(FleetAssignment));
        std::unique_ptr<FleetAssignment[]> expanded(new FleetAssignment[next]);
        for (std::size_t i = 0; i < size_; ++i) { expanded[i] = std::move(data_[i]); }
        data_ = std::move(expanded);
        capacity_ = next;
    }
    data_[size_++] = std::move(item);
}

IncidentList::IncidentList(const IncidentList& other) {
    if (other.empty()) { return; }
    data_.reset(new Incident[other.size_]);
    capacity_ = other.size_;
    for (; size_ < other.size_; ++size_) { data_[size_] = other[size_]; }
}

IncidentList& IncidentList::operator=(const IncidentList& other) {
    if (this != &other) { *this = IncidentList(other); }
    return *this;
}

void IncidentList::push_back(Incident item) {
    if (size_ == capacity_) {
        const auto next = structures::detail::next_capacity(capacity_, sizeof(Incident));
        std::unique_ptr<Incident[]> expanded(new Incident[next]);
        for (std::size_t i = 0; i < size_; ++i) { expanded[i] = std::move(data_[i]); }
        data_ = std::move(expanded);
        capacity_ = next;
    }
    data_[size_++] = std::move(item);
}
const std::string* Ownership::find(const OrderId& order) const noexcept {
    const auto* slot = index_.find(order);
    return slot ? &vehicles_[*slot] : nullptr;
}

const std::string& Ownership::at(const OrderId& order) const {
    const auto* vehicle = find(order);
    if (!vehicle) { throw std::out_of_range("unknown order owner"); }
    return *vehicle;
}

void Ownership::assign(const OrderId& order, const std::string& vehicle) {
    const auto slot = size();
    if (!index_.insert(order, slot)) { throw std::logic_error("duplicate owner"); }
    try {
        orders_.push_back(order);
        vehicles_.push_back(vehicle);
    } catch (...) {
        if (orders_.size() > slot) { orders_.erase(slot); }
        index_.erase(order);
        throw;
    }
}

bool Ownership::operator==(const Ownership& other) const noexcept {
    if (size() != other.size()) { return false; }
    for (std::size_t i = 0; i < size(); ++i) {
        const auto* owner = other.find(orders_[i]);
        if (!owner || *owner != vehicles_[i]) { return false; }
    }
    return true;
}
}  // namespace logistics
