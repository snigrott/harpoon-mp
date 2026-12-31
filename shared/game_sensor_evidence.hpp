#pragma once

#include "game_sensor_detection.hpp"
#include "game_sensor_availability.hpp"
#include "protocol.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <vector>
#include <string>

// GR-014 2.4: platform-owned evidence, independent of contact fusion.
// A platform's private sensor custody for one target. These records are the
// source observations from which the side-level contact picture is fused.
// They deliberately contain no authoritative target state.
struct PlatformContactRecord {
    uint32_t target_id = 0;
    uint32_t observer_id = 0;
    double created_sec = -1.0;
    double last_evidence_sec = 0.0;
    // GR-014: platform-owned knowledge, derived only from this observer's
    // evidence. Never populate these fields directly from Entity truth.
    bool classified = false;
    ContactAffiliation affiliation = ContactAffiliation::Unknown;
    bool platform_identified = false;
    std::string contact_type = "unknown";
    // Evidence that actually supported the current classification, plus a
    // chronological record of each knowledge transition. These are local to
    // this observer and never contain authoritative target attributes.
    std::string classification_reason;
    std::string identification_reason;
    std::vector<std::string> classification_history;
    std::vector<RadarObservation> radar_observations;
    // Confirmation counts per physical sensor; a single hit is insufficient
    // to promote a search-domain classification. Counts are observer-local.
    std::map<int, uint32_t> radar_observation_counts;
    // GR-022: best acoustic classification so far, with the array that made it.
    SonarObservation best_sonar_classification;
    std::map<int, uint32_t> active_sonar_observation_counts;
    std::vector<game_esm::Bearing> esm_observations;
    std::vector<SonarObservation> sonar_observations;
    std::vector<SonarObservation> active_sonar_observations;
    std::vector<VisualObservation> visual_observations;
};

// Side is a storage partition, not a classification or fused contact.
using PlatformEvidenceLogs = std::map<uint32_t, std::map<uint32_t, PlatformContactRecord>>;
using PlatformEvidenceStore = std::map<Side, PlatformEvidenceLogs>;

namespace game_sensor_evidence {

inline constexpr size_t max_samples_per_family = 32;

// Only current detection results are admitted here. A held sample may be
// offered to contact processing but must not be included in this fresh batch.
struct MissedEsmScan {
    uint32_t observer_id = 0;
    int receiver_sensor_id = 0;
};

struct FreshObservations {
    std::vector<RadarObservation> radar;
    std::vector<SonarObservation> passive_sonar;
    std::vector<SonarObservation> active_sonar;
    std::vector<VisualObservation> visual;
    std::vector<game_esm::Bearing> esm;

    bool has_fresh_evidence() const {
        return !radar.empty() || !passive_sonar.empty() ||
            !active_sonar.empty() || !visual.empty() || !esm.empty();
    }

    void append(const game_sensor_detection::PairDetections& detections) {
        for (const auto& hit : detections.radar) radar.push_back(hit.observation);
        passive_sonar.insert(passive_sonar.end(),
            detections.passive_sonar.begin(), detections.passive_sonar.end());
        active_sonar.insert(active_sonar.end(),
            detections.active_sonar.begin(), detections.active_sonar.end());
        visual.insert(visual.end(), detections.visual.begin(), detections.visual.end());
        esm.insert(esm.end(), detections.esm.begin(), detections.esm.end());
    }
};

template<class Observation, class SensorKey>
void record_sample(PlatformEvidenceLogs& logs, uint32_t observer_id,
        uint32_t target_id, const Observation& observation,
        std::vector<Observation> PlatformContactRecord::*family, SensorKey key) {
    auto& local = logs[observer_id][target_id];
    local.target_id = target_id;
    local.observer_id = observer_id;
    // All families use the same uninitialized timestamp sentinel. Preserve
    // the original observation time, rather than the time it is later read.
    if (local.created_sec < 0.0) local.created_sec = observation.time_sec;
    local.last_evidence_sec = std::max(local.last_evidence_sec, observation.time_sec);
    auto& samples = local.*family;
    samples.erase(std::remove_if(samples.begin(), samples.end(),
        [&](const Observation& old) { return key(old) == key(observation); }), samples.end());
    samples.push_back(observation);
    if (samples.size() > max_samples_per_family) {
        std::sort(samples.begin(), samples.end(), [](const Observation& a, const Observation& b) {
            return a.time_sec > b.time_sec;
        });
        samples.resize(max_samples_per_family);
    }
}

// Each physical sensor replaces only its own latest sample within its family.
// Other observers, other targets and knowledge fields remain untouched.
inline void record_target(PlatformEvidenceLogs& logs, uint32_t target_id,
        const FreshObservations& fresh) {
    const auto sensor_key = [](const auto& sample) { return sample.sensor_id; };
    for (const auto& sample : fresh.radar) {
        auto& local = logs[sample.observer_id][target_id];
        const auto previous = std::find_if(local.radar_observations.begin(),
            local.radar_observations.end(), [&](const RadarObservation& old) {
                return old.sensor_id == sample.sensor_id;
            });
        if (previous == local.radar_observations.end() ||
            sample.time_sec > previous->time_sec + 1e-9) {
            auto& count = local.radar_observation_counts[sample.sensor_id];
            if (count < 2) ++count;
        }
        record_sample(logs, sample.observer_id, target_id, sample,
            &PlatformContactRecord::radar_observations, sensor_key);
    }
    for (const auto& sample : fresh.passive_sonar) {
        auto& local = logs[sample.observer_id][target_id];
        const auto previous = std::find_if(local.sonar_observations.begin(),
            local.sonar_observations.end(), [&](const SonarObservation& old) {
                return old.sensor_id == sample.sensor_id;
            });
        if (previous == local.sonar_observations.end() ||
            sample.time_sec > previous->time_sec + 1e-9) {
            if (sample.classification_level > local.best_sonar_classification.classification_level)
                local.best_sonar_classification = sample;
        }
        record_sample(logs, sample.observer_id, target_id, sample,
            &PlatformContactRecord::sonar_observations, sensor_key);
    }
    for (const auto& sample : fresh.active_sonar) {
        auto& local = logs[sample.observer_id][target_id];
        const auto previous = std::find_if(local.active_sonar_observations.begin(),
            local.active_sonar_observations.end(), [&](const SonarObservation& old) {
                return old.sensor_id == sample.sensor_id;
            });
        if (previous == local.active_sonar_observations.end() ||
            sample.time_sec > previous->time_sec + 1e-9) {
            auto& count = local.active_sonar_observation_counts[sample.sensor_id];
            if (count < 2) ++count;
            if (sample.classification_level > local.best_sonar_classification.classification_level)
                local.best_sonar_classification = sample; // GR-108.
        }
        record_sample(logs, sample.observer_id, target_id, sample,
            &PlatformContactRecord::active_sonar_observations, sensor_key);
    }
    for (const auto& sample : fresh.visual)
        record_sample(logs, sample.observer_id, target_id, sample,
            &PlatformContactRecord::visual_observations, sensor_key);
    for (const auto& sample : fresh.esm)
        record_sample(logs, sample.observer, target_id, sample,
            &PlatformContactRecord::esm_observations,
            [](const game_esm::Bearing& bearing) { return bearing.receiver_sensor_id; });
}

// Platform custody expires independently of side tracks.
inline void expire(PlatformEvidenceLogs& logs, double now_sec, double max_age_sec) {
    for (auto platform = logs.begin(); platform != logs.end();) {
        for (auto local = platform->second.begin(); local != platform->second.end();) {
            if (now_sec - local->second.last_evidence_sec > max_age_sec)
                local = platform->second.erase(local);
            else
                ++local;
        }
        if (platform->second.empty()) platform = logs.erase(platform);
        else ++platform;
    }
}

// A receiver that scanned without observing this target invalidates its old
// sample. A non-scan is not a failed observation; keep existing validity.
// Nor is one missed roll against a signal that is still receivable: keep that
// sample for its bounded validity. A silent, masked or out-of-reach emitter is
// not reported as missed and is still dropped at once (GR-011).
template<class Platforms>
void invalidate_missed_esm(PlatformEvidenceLogs& logs, uint32_t target_id,
        const std::vector<game_esm::Bearing>& fresh, const Platforms& platforms,
        double now_sec, const std::vector<MissedEsmScan>& missed = {}) {
    for (auto& [observer_id, targets] : logs) {
        auto local_it = targets.find(target_id);
        if (local_it == targets.end()) continue;
        const auto observer_it = std::find_if(platforms.begin(), platforms.end(),
            [observer_id](const auto& platform) { return platform.id == observer_id; });
        if (observer_it == platforms.end()) continue;
        auto& local_esm = local_it->second.esm_observations;
        local_esm.erase(std::remove_if(local_esm.begin(), local_esm.end(),
            [&](const game_esm::Bearing& old) {
                const auto receiver_it = std::find_if(
                    observer_it->esm_receivers.begin(), observer_it->esm_receivers.end(),
                    [&](const ESMReceiverRuntime& receiver) {
                        return receiver.sensor_id == old.receiver_sensor_id;
                    });
                if (receiver_it == observer_it->esm_receivers.end() || !receiver_it->scan_due)
                    return false;
                const double measured_at = old.measurement_time_sec >= 0.0
                    ? old.measurement_time_sec : old.time_sec;
                const bool missed_roll = std::any_of(missed.begin(), missed.end(),
                    [&](const MissedEsmScan& scan) {
                        return scan.observer_id == observer_id &&
                            scan.receiver_sensor_id == old.receiver_sensor_id;
                    });
                if (missed_roll && now_sec - measured_at <=
                        game_esm::sample_valid_sec(receiver_it->scan_interval_sec) + 1e-9)
                    return false;
                return !std::any_of(fresh.begin(), fresh.end(),
                    [&](const game_esm::Bearing& current) {
                        return current.observer == observer_id &&
                            current.receiver_sensor_id == old.receiver_sensor_id &&
                            std::abs(current.time_sec - now_sec) <= 1e-9;
                    });
            }), local_esm.end());
    }
}

// Supply fresh plus still-valid held ESM geometry to the existing contact
// processor. Only its temporary compatibility copy is marked current for
// fusion; the custody record and its timestamps remain unchanged.
template<class Platforms>
std::vector<game_esm::Bearing> esm_for_contact_processing(
        const PlatformEvidenceLogs& logs, uint32_t target_id,
        const std::vector<game_esm::Bearing>& fresh, const Platforms& platforms,
        double now_sec) {
    auto observations = fresh;
    for (const auto& [observer_id, targets] : logs) {
        const auto local_it = targets.find(target_id);
        if (local_it == targets.end()) continue;
        const auto observer_it = std::find_if(platforms.begin(), platforms.end(),
            [observer_id](const auto& platform) { return platform.id == observer_id; });
        if (observer_it == platforms.end() || !observer_it->alive) continue;
        for (const auto& old : local_it->second.esm_observations) {
            const auto receiver_it = std::find_if(
                observer_it->esm_receivers.begin(), observer_it->esm_receivers.end(),
                [&](const ESMReceiverRuntime& receiver) {
                    return receiver.sensor_id == old.receiver_sensor_id;
                });
            if (receiver_it == observer_it->esm_receivers.end() ||
                receiver_it->schedule_unavailable ||
                receiver_it->next_scan_sec < 0.0 ||
                now_sec > receiver_it->next_scan_sec + 1e-9)
                continue;
            const bool already_current = std::any_of(
                observations.begin(), observations.end(),
                [&](const game_esm::Bearing& current) {
                    return current.observer == old.observer &&
                        current.receiver_sensor_id == old.receiver_sensor_id;
                });
            if (already_current) continue;
            auto retained = old;
            if (retained.measurement_time_sec < 0.0)
                retained.measurement_time_sec = old.time_sec;
            retained.time_sec = now_sec;
            observations.push_back(retained);
        }
    }
    return observations;
}

} // namespace game_sensor_evidence
