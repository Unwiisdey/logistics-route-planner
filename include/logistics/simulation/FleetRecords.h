#pragma once
#include "logistics/structures/SequenceSize.h"
#include "logistics/structures/IdIndex.h"
#include "logistics/structures/IdList.h"
#include "logistics/model/common.hpp"
#include <optional>
#include <initializer_list>
#include <memory>

namespace logistics {
struct FleetVehicleSpec {
    std::string id;
    NodeId warehouse;
    double capacity_kg{1000};
};
struct FleetAssignment {
    Minutes time;
    OrderId order_id;
    std::optional<std::string> vehicle_id;
    bool accepted;
    std::string reason;
    structures::IdList path;
};
struct Incident {
    std::string id, kind;
    RoadId road_id;
    Minutes start, end;
    double multiplier;
    bool active{true};
    std::optional<Minutes> ended_at;
    std::string end_reason;
};


class VehicleSpecs : public structures::SequenceSize {
public:
    VehicleSpecs() = default;
    VehicleSpecs(VehicleSpecs&&) noexcept = default;
    VehicleSpecs& operator=(VehicleSpecs&&) noexcept = default;
    VehicleSpecs(const VehicleSpecs& other);
    VehicleSpecs& operator=(const VehicleSpecs& other);
    VehicleSpecs(std::initializer_list<FleetVehicleSpec> items) {
        for (const auto& item : items) { push_back(item); }
    }
    const FleetVehicleSpec* begin() const noexcept { return data_.get(); }
    const FleetVehicleSpec* end() const noexcept { return size_ ? begin() + size_ : begin(); }
    const FleetVehicleSpec& operator[](std::size_t i) const { return data_[checked(i)]; }
    const FleetVehicleSpec& front() const { return (*this)[0]; }
    const FleetVehicleSpec& back() const { return (*this)[size_ - 1]; }
    void push_back(FleetVehicleSpec item);
private:
    std::unique_ptr<FleetVehicleSpec[]> data_;
};

class Assignments : public structures::SequenceSize {
public:
    const FleetAssignment* begin() const noexcept { return data_.get(); }
    const FleetAssignment* end() const noexcept { return size_ ? begin() + size_ : begin(); }
    const FleetAssignment& operator[](std::size_t i) const { return data_[checked(i)]; }
    const FleetAssignment& front() const { return (*this)[0]; }
    const FleetAssignment& back() const { return (*this)[size_ - 1]; }
    void push_back(FleetAssignment item);
private:
    std::unique_ptr<FleetAssignment[]> data_;
};

class IncidentList : public structures::SequenceSize {
public:
    IncidentList() = default;
    IncidentList(IncidentList&&) noexcept = default;
    IncidentList& operator=(IncidentList&&) noexcept = default;
    IncidentList(const IncidentList& other);
    IncidentList& operator=(const IncidentList& other);
    const Incident* begin() const noexcept { return data_.get(); }
    const Incident* end() const noexcept { return size_ ? begin() + size_ : begin(); }
    const Incident& operator[](std::size_t i) const { return data_[checked(i)]; }
    Incident& operator[](std::size_t i) { return data_[checked(i)]; }
    const Incident& front() const { return (*this)[0]; }
    const Incident& back() const { return (*this)[size_ - 1]; }
    void push_back(Incident item);
private:
    std::unique_ptr<Incident[]> data_;
};
// Entries are permanent even after cancellation or delivery.
class Ownership {
public:
    const std::string* find(const OrderId& order) const noexcept;
    const std::string& at(const OrderId& order) const;
    bool empty() const noexcept { return index_.empty(); }
    std::size_t size() const noexcept { return index_.size(); }
    bool operator==(const Ownership& other) const noexcept;
private:
    friend class FleetSimulation;
    void assign(const OrderId& order, const std::string& vehicle);
    structures::IdIndex index_;
    structures::IdList orders_, vehicles_;
};
}  // namespace logistics
