// ESM, the part that loads receivers from the sensor database. See esm.hpp.
#include "sim_core.hpp"

namespace esm_sensor {

void fit(Entity& ent, const nlohmann::json& sensor) {
    const auto ga = sensor.value("game_attributes", nlohmann::json::object());
    const int sensor_id = sensor.at("sensor_id").get<int>();
    const double range = optional_number(ga, "max_range_nm", 0.0);
    ESMReceiverRuntime receiver{};
    receiver.sensor_id = sensor_id;
    const auto esm_generation = ga.find("esm_generation");
    receiver.generation = esm_generation == ga.end() || esm_generation->is_null()
        ? game_esm::Generation::Standard
        : esm_generation->is_number_integer()
            ? game_esm::generation(esm_generation->get<int>())
            : game_esm::generation(esm_generation->get<std::string>());
    receiver.bearing_error_deg = optional_number(ga, "bearing_error_deg",
        game_esm::default_bearing_error_deg(receiver.generation));
    receiver.nominal_range_nm = range;
    const auto source = sensor.value("source_parameters", nlohmann::json::object());
    receiver.scan_interval_sec = optional_number(source, "scan_interval_sec", 1.0);
    if (!std::isfinite(receiver.bearing_error_deg) ||
        receiver.bearing_error_deg <= 0 || receiver.bearing_error_deg >= 90 ||
        !std::isfinite(range) || range < 0 ||
        !std::isfinite(receiver.scan_interval_sec) ||
        receiver.scan_interval_sec <= 0.0)
        throw std::runtime_error("invalid ESM range, bearing_error_deg, or scan interval for sensor " + std::to_string(sensor_id));
    const auto capabilities = source.value("capabilities", nlohmann::json::array());
    const auto listed = [&](const char* value) {
        return std::find(capabilities.begin(), capabilities.end(), value) != capabilities.end();
    };
    receiver.radar_band = !listed("hf_df") ||
        listed("radar_warning") || listed("emitter_detection");
    receiver.targeting = listed("targeting_complex");
    // Sets that also list emitter detection are full receivers.
    receiver.warning_only = listed("radar_warning") &&
        !listed("emitter_detection") && !listed("direction_finding");
    const std::string esm_name = sensor.value("name", std::string("ESM"));
    std::snprintf(receiver.name, sizeof(receiver.name), "%s", esm_name.c_str());
    ent.esm_receivers.push_back(receiver);
    // Retain the maximum only for legacy status/display fields.
    if (receiver.radar_band && range >= ent.esm_range_nm) {
        ent.esm_error_deg = receiver.bearing_error_deg;
        ent.esm_generation = receiver.generation;
        ent.esm_range_nm = range;
        std::snprintf(ent.esm_sensor_name, sizeof(ent.esm_sensor_name), "%s", esm_name.c_str());
    }
}

} // namespace esm_sensor
