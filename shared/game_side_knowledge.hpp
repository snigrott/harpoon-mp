#pragma once

#include "game_uncertainty.hpp"
#include "game_sensor_evidence.hpp"
#include "sensors/esm_rules.hpp"
#include <limits>
#include <tuple>
#include <utility>

// GR-014 Block 3B: read-only side report association and fusion. No tactical
// position, motion, track clocks, plot state or side contact is modified here.
namespace game_side_knowledge {

struct Assessment {
    bool classified = false;
    std::string contact_type = "unknown";
    bool platform_identified = false;
};
using Assessments = std::map<uint32_t, Assessment>;

// Existing sharing policy: platform records are partitioned by observing
// side. Preserve first classified observer (ordered by ID, any domain before
// "emitter") and any local PID.
// Affiliation is still manually assessed; never infer it from target truth.
inline Assessments assess(const PlatformEvidenceLogs& logs) {
    Assessments result;
    for (const auto& [observer_id, targets] : logs) {
        (void)observer_id;
        for (const auto& [target_id, local] : targets) {
            auto& shared = result[target_id];
            // A domain assessment outranks a bare "emitter" from an observer
            // that only holds ESM, whatever the observer order.
            const bool more_specific = shared.classified &&
                shared.contact_type == "emitter" && local.contact_type != "emitter";
            if (local.classified && (!shared.classified || more_specific)) {
                shared.classified = true;
                shared.contact_type = local.contact_type;
            }
            shared.platform_identified |= local.platform_identified;
        }
    }
    return result;
}

// Materialize the current side assessment only on existing side contacts.
// Classification can be withdrawn when its supporting evidence is invalidated
// (for example, an ESM source is absent on a scheduled receiver scan). This
// does not create tactical contacts or change affiliation. PID remains
// independently persistent once established.
template<class Contacts>
void apply(const Assessments& assessments, Contacts& contacts) {
    for (const auto& [id, knowledge] : assessments) {
        const auto it = contacts.find(id);
        if (it == contacts.end()) continue;
        auto& contact = it->second;
        contact.classified = knowledge.classified;
        contact.contact_type = knowledge.classified ? knowledge.contact_type : "unknown";
        if (knowledge.platform_identified) contact.platform_identified = true;
    }
}

template<class Platform>
struct RadarReportSource {
    const Platform* observer;
    const RadarSensorRuntime* radar;
    double distance_nm;
    double probability;
};
template<class Platform>
struct TargetEvidenceReport {
    const Platform* target;
    game_sensor_evidence::FreshObservations fresh;
    std::vector<RadarReportSource<Platform>> radar_sources;
};

template<class Platform>
const RadarReportSource<Platform>* primary_radar(
        const std::vector<RadarReportSource<Platform>>& sources) {
    const RadarReportSource<Platform>* best = nullptr;
    for (const auto& source : sources) {
        if (!best || source.probability > best->probability ||
            (source.probability == best->probability &&
             std::tie(source.observer->id, source.radar->sensor_id) <
             std::tie(best->observer->id, best->radar->sensor_id)))
            best = &source;
    }
    return best;
}

struct RadarFusion {
    game_uncertainty::Ellipse error;
    double x = 0.0, y = 0.0, total_weight = 0.0;
    double primary_x = 0.0, primary_y = 0.0, primary_range = 0.0;
};

struct RadarEsmCorrelation {
    size_t candidates = 0;
    size_t matched = 0;
    double largest_residual_deg = 0.0;
    bool qualified() const { return matched > 0; }
};

inline double angular_residual_deg(double a, double b) {
    return std::abs(std::remainder(a - b, 360.0));
}

// Step 5: associate ESM LOBs with a radar plot only when the receiver
// geometry and measurement times agree. The caller has already partitioned
// reports by side; this function consumes measurements only and never reads
// target truth, missile state, affiliation, or launcher identity.
inline std::pair<std::vector<game_esm::Bearing>, RadarEsmCorrelation>
correlate_radar_esm(const std::vector<game_esm::Bearing>& observations,
                    double radar_x_nm, double radar_y_nm,
                    double radar_time_sec, double now_sec) {
    constexpr double MAX_MEASUREMENT_AGE_SEC = 30.0;
    constexpr double MAX_TIME_SKEW_SEC = 15.0;
    std::vector<game_esm::Bearing> matched;
    RadarEsmCorrelation result;
    for (const auto& bearing : observations) {
        const double measured_at = bearing.measurement_time_sec >= 0.0
            ? bearing.measurement_time_sec : bearing.time_sec;
        if (!std::isfinite(measured_at) || !std::isfinite(radar_time_sec) ||
            now_sec - measured_at < -1e-9 ||
            // A slow receiver's sample stays usable until it is replaced or
            // invalidated; the angular gate below still has to agree.
            now_sec - measured_at > std::max(MAX_MEASUREMENT_AGE_SEC, bearing.valid_sec) ||
            std::abs(measured_at - radar_time_sec) >
                std::max(MAX_TIME_SKEW_SEC, bearing.valid_sec))
            continue;
        ++result.candidates;
        const double dx = radar_x_nm - bearing.x;
        const double dy = radar_y_nm - bearing.y;
        const double range_nm = std::hypot(dx, dy);
        if (!std::isfinite(range_nm) || range_nm <= 0.0 ||
            (bearing.limit > 0.0 && range_nm > bearing.limit + 1e-9))
            continue;
        const double expected = std::fmod(
            std::atan2(dx, dy) / game_esm::rad + 360.0, 360.0);
        const double residual = angular_residual_deg(
            bearing.degrees, expected);
        result.largest_residual_deg = std::max(
            result.largest_residual_deg, residual);
        // Three sigma with a small display/gameplay floor accommodates the
        // independent radar and ESM measurement noise already in the model.
        const double tolerance = std::max(3.0, bearing.error + 2.0);
        if (residual > tolerance + 1e-9) continue;
        matched.push_back(bearing);
        ++result.matched;
    }
    return {std::move(matched), result};
}

// Preserve existing co-phase scalar fusion. This is a measurement, not a
// maintained track; no new accuracy or sensor parameters are introduced.
inline RadarFusion fuse_radar(const std::vector<RadarObservation>& samples,
                             uint32_t observer_id, int sensor_id) {
    using game_uncertainty::Matrix;
    RadarFusion result;
    Matrix total;
    double weighted_x = 0.0, weighted_y = 0.0;
    for (const auto& observation : samples) {
        const double angle = observation.measured_bearing_deg * game_uncertainty::RAD;
        const double estimate_x = observation.observer_x_nm + observation.measured_range_nm * std::sin(angle);
        const double estimate_y = observation.observer_y_nm + observation.measured_range_nm * std::cos(angle);
        // Good in range and worse across (GR-083). Each counts most where it is best.
        auto error = game_uncertainty::polar(observation.measured_range_nm, observation.measured_bearing_deg, observation.range_sigma_nm, observation.bearing_sigma_deg);
        error.major_nm = std::max(error.major_nm, 1.0e-3); error.minor_nm = std::max(error.minor_nm, 1.0e-3);
        const Matrix weight = game_uncertainty::covariance(error).inverse();
        weighted_x += weight.xx * estimate_x + weight.xy * estimate_y;
        weighted_y += weight.yx * estimate_x + weight.yy * estimate_y;
        total = total + weight;
        result.total_weight += 1.0;
        if (observation.observer_id == observer_id && observation.sensor_id == sensor_id) {
            result.primary_x = estimate_x;
            result.primary_y = estimate_y;
            result.primary_range = observation.measured_range_nm;
        }
    }
    if (result.total_weight > 0.0) {
        const Matrix covariance = total.inverse();
        result.x = covariance.xx * weighted_x + covariance.xy * weighted_y;
        result.y = covariance.yx * weighted_x + covariance.yy * weighted_y;
        result.error = game_uncertainty::ellipse(covariance);
    }
    return result;
}

struct SonarBearingFix {
    bool valid = false;
    double x_nm = 0.0, y_nm = 0.0;
    double uncertainty_major_nm = 0.0, uncertainty_minor_nm = 0.0;
    SonarObservation first{}, second{};
};

// One bearing per observing platform: multiple arrays on a single ship
// are evidence, but cannot manufacture a second geometric baseline.
inline SonarBearingFix select_sonar_bearing_fix(
    const std::vector<SonarObservation>& source, double now_sec) {
    constexpr double MAX_AGE_SEC = 30.0, MAX_SKEW_SEC = 15.0;
    constexpr double MIN_CROSSING_DEG = 15.0;
    constexpr double RAD = 3.14159265358979323846 / 180.0;
    std::vector<SonarObservation> candidates;
    for (const auto& o : source) {
        if ((o.kind != SonarObservationKind::Bearing &&
             o.kind != SonarObservationKind::BearingRange &&
             o.kind != SonarObservationKind::AcousticIntercept) ||
            !o.sharing_eligible || !o.observer_id ||
            !std::isfinite(o.time_sec) || now_sec - o.time_sec < -1e-9 ||
            now_sec - o.time_sec > MAX_AGE_SEC ||
            !std::isfinite(o.measured_bearing_deg)) continue;
        candidates.push_back(o);
    }
    std::sort(candidates.begin(), candidates.end(),
        [](const SonarObservation& a, const SonarObservation& b) {
            if (a.observer_id != b.observer_id) return a.observer_id < b.observer_id;
            if (a.time_sec != b.time_sec) return a.time_sec > b.time_sec;
            return a.bearing_sigma_deg < b.bearing_sigma_deg;
        });
    std::vector<SonarObservation> independent;
    for (const auto& o : candidates)
        if (independent.empty() || independent.back().observer_id != o.observer_id)
            independent.push_back(o);

    SonarBearingFix best{};
    double best_geometry = -1.0;
    for (size_t i = 0; i < independent.size(); ++i) {
        for (size_t j = i + 1; j < independent.size(); ++j) {
            const auto& a = independent[i]; const auto& b = independent[j];
            if (std::abs(a.time_sec - b.time_sec) > MAX_SKEW_SEC) continue;
            const double aa = a.measured_bearing_deg * RAD;
            const double ba = b.measured_bearing_deg * RAD;
            const double adx = std::sin(aa), ady = std::cos(aa);
            const double bdx = std::sin(ba), bdy = std::cos(ba);
            const double cross = adx * bdy - ady * bdx;
            const double acute = std::asin(std::min(1.0, std::abs(cross))) / RAD;
            if (acute < MIN_CROSSING_DEG) continue;
            const double qx = b.observer_x_nm - a.observer_x_nm;
            const double qy = b.observer_y_nm - a.observer_y_nm;
            if (std::abs(cross) < 1e-9) continue;
            const double ta = (qx * bdy - qy * bdx) / cross;
            const double tb = (qx * ady - qy * adx) / cross;
            if (!(ta > 0.0) || !(tb > 0.0) ||
                !std::isfinite(ta) || !std::isfinite(tb)) continue;
            const double geometry = std::abs(cross);
            if (geometry <= best_geometry) continue;
            best_geometry = geometry;
            best.valid = true;
            best.x_nm = a.observer_x_nm + ta * adx;
            best.y_nm = a.observer_y_nm + ta * ady;
            const double sa = std::max(0.1, a.bearing_sigma_deg) * RAD;
            const double sb = std::max(0.1, b.bearing_sigma_deg) * RAD;
            const double sigma = std::max(0.15,
                (ta * sa + tb * sb) / std::max(geometry, 0.1));
            best.uncertainty_major_nm = std::min(50.0, sigma);
            best.uncertainty_minor_nm = std::min(50.0, sigma * 0.5);
            best.first = a; best.second = b;
        }
    }
    return best;
}

template<class Observation>
void replace_samples(std::vector<Observation>& retained, const std::vector<Observation>& fresh) {
    for (const auto& observation : fresh) {
        std::erase_if(retained, [&](const Observation& old) {
            return old.observer_id == observation.observer_id &&
                old.sensor_id == observation.sensor_id;
        });
        retained.push_back(observation);
    }
}
template<class Observation>
void bound_samples(std::vector<Observation>& samples, size_t max_count) {
    if (samples.size() <= max_count) return;
    std::sort(samples.begin(), samples.end(),
        [](const Observation& a, const Observation& b) { return a.time_sec > b.time_sec; });
    samples.resize(max_count);
}

struct SonarFusion {
    std::vector<SonarObservation> passive, active;
    SonarBearingFix fix;
    const SonarObservation* echo = nullptr; // borrowed from fresh batch
    double echo_variance = std::numeric_limits<double>::infinity();
};
inline SonarFusion fuse_sonar(const game_sensor_evidence::FreshObservations& fresh,
                             std::vector<SonarObservation> passive,
                             std::vector<SonarObservation> active, double now) {
    SonarFusion out;
    replace_samples(passive, fresh.passive_sonar);
    replace_samples(active, fresh.active_sonar);
    std::erase_if(active, [now](const SonarObservation& old) { return now - old.time_sec > 30.0; });
    bound_samples(active, 64);
    std::erase_if(passive, [now](const SonarObservation& old) { return now - old.time_sec > 30.0; });
    out.fix = select_sonar_bearing_fix(passive, now);
    for (const auto& observation : fresh.active_sonar) {
        const double sigma = observation.bearing_sigma_deg * 3.14159265358979323846 / 180.0;
        const double cross = observation.measured_range_nm * sigma;
        const double variance = observation.range_sigma_nm * observation.range_sigma_nm + cross * cross;
        if (std::isfinite(variance) && variance < out.echo_variance) {
            out.echo = &observation;
            out.echo_variance = variance;
        }
    }
    bound_samples(passive, 64);
    out.passive = std::move(passive);
    out.active = std::move(active);
    return out;
}

template<class Platform>
struct PreparedReport {
    const TargetEvidenceReport<Platform>* input = nullptr;
    const RadarReportSource<Platform>* primary = nullptr;
    RadarFusion radar;
    game_esm::Solution esm;
    RadarEsmCorrelation radar_esm;
    SonarFusion sonar;
    const VisualObservation* visual = nullptr; // Closest estimate of the phase; borrowed.
    std::vector<RadarObservation> retained_radar;
};
template<class Platform>
struct SideReports {
    Assessments knowledge;
    std::vector<PreparedReport<Platform>> targets;
};

// Read previous side-owned sensor history only (not maintained track geometry).
// The caller supplies the existing contact-expiry policy so expired histories
// cannot seed a newly re-acquired contact. All borrowed reports outlive the pass.
template<class Platform, class Contacts, class Platforms>
SideReports<Platform> prepare(const std::vector<TargetEvidenceReport<Platform>>& reports,
        const PlatformEvidenceLogs& logs, const Contacts& contacts,
        const Platforms& platforms, double now, double drop_sec) {
    SideReports<Platform> out;
    out.knowledge = assess(logs);
    out.targets.reserve(reports.size());
    for (const auto& report : reports) {
        PreparedReport<Platform> result;
        result.input = &report;
        result.primary = primary_radar(report.radar_sources);
        if (result.primary)
            result.radar = fuse_radar(report.fresh.radar, result.primary->observer->id,
                                      result.primary->radar->sensor_id);
        auto esm = game_sensor_evidence::esm_for_contact_processing(
            logs, report.target->id, report.fresh.esm, platforms, now);
        if (result.primary) {
            double radar_time = now;
            const auto primary_sample = std::find_if(report.fresh.radar.begin(),
                report.fresh.radar.end(), [&](const RadarObservation& sample) {
                    return sample.observer_id == result.primary->observer->id &&
                        sample.sensor_id == result.primary->radar->sensor_id;
                });
            if (primary_sample != report.fresh.radar.end())
                radar_time = primary_sample->time_sec;
            auto correlated = correlate_radar_esm(
                esm, result.radar.x, result.radar.y, radar_time, now);
            result.radar_esm = correlated.second;
            result.esm = game_esm::select(correlated.first, now);
        } else {
            result.esm = game_esm::select(esm, now);
        }
        std::vector<SonarObservation> passive, active;
        const auto old = contacts.find(report.target->id);
        if (old != contacts.end() && !(now - old->second.last_evidence_sec > drop_sec)) {
            passive = old->second.sonar_observations;
            active = old->second.active_sonar_observations;
            if (result.primary) result.retained_radar = old->second.radar_observations;
        }
        if (result.primary) {
            replace_samples(result.retained_radar, report.fresh.radar);
            bound_samples(result.retained_radar, 32);
        }
        result.sonar = fuse_sonar(report.fresh, std::move(passive), std::move(active), now);
        for (const auto& sighting : report.fresh.visual)
            if (!result.visual || sighting.range_sigma_nm < result.visual->range_sigma_nm)
                result.visual = &sighting;
        out.targets.push_back(std::move(result));
    }
    return out;
}

} // namespace game_side_knowledge
