#pragma once

#include "game_sensor_evidence.hpp"
#include "contact_designator.hpp"
#include <algorithm>
#include <map>
#include <set>
#include <sstream>

// GR-014 Block 3A: platform-local interpretation of already recorded evidence.
// Assessment receives only observer-owned observations and the observer's
// installed sensor roles. It never reads target Entity state, side, type,
// identity, speed, altitude, or weapon assignment.
namespace game_platform_knowledge {

inline const char* propulsion_name(AcousticPropulsionType type) {
    switch (type) {
        case AcousticPropulsionType::Diesel: return "diesel";
        case AcousticPropulsionType::DieselElectric: return "diesel-electric";
        case AcousticPropulsionType::GasTurbine: return "gas turbine";
        case AcousticPropulsionType::SteamTurbine: return "steam turbine";
        case AcousticPropulsionType::Nuclear: return "nuclear";
        case AcousticPropulsionType::Combined: return "combined plant";
        default: return "other plant";
    }
}

struct EvidenceVote {
    std::string contact_type;
    std::string source;
};

template<class Platforms>
const auto* observer_for(const Platforms& platforms, uint32_t observer_id) {
    const auto it = std::find_if(platforms.begin(), platforms.end(),
        [observer_id](const auto& platform) { return platform.id == observer_id; });
    return it == platforms.end() ? nullptr : &*it;
}

template<class Platforms>
std::vector<EvidenceVote> domain_votes(const PlatformContactRecord& contact,
                                       const Platforms& platforms) {
    std::vector<EvidenceVote> votes;
    const auto* observer = observer_for(platforms, contact.observer_id);
    if (!observer) return votes;

    // A radar observation supports a domain only when its installed search
    // role is exclusive. Dual-role and fire-control-only radars are ambiguous.
    for (const auto& sample : contact.radar_observations) {
        const auto confirmations = contact.radar_observation_counts.find(sample.sensor_id);
        if (confirmations == contact.radar_observation_counts.end() ||
            confirmations->second < 2) continue;
        const auto sensor = std::find_if(observer->radars.begin(), observer->radars.end(),
            [&](const RadarSensorRuntime& radar) { return radar.sensor_id == sample.sensor_id; });
        if (sensor == observer->radars.end()) continue;
        // A surface-search set with a low-altitude mode is one or the other at a time.
        const bool two_modes = sensor->surface_search && std::isfinite(sensor->air_ceiling_m);
        if (sensor->surface_search != sensor->air_search || two_modes) {
            const bool air = two_modes ? sample.low_altitude_mode : sensor->air_search;
            const std::string type = air ? "air" : "surface";
            votes.push_back({type, "RADAR#" + std::to_string(sample.sensor_id) +
                (air ? " air-search" : " surface-search")});
        }
    }

    // GR-022: sound tells the nature of a contact once an operator has
    // classified it. Hearing it is not enough, whatever the array's role.
    const auto& sound = contact.best_sonar_classification;
    if (sound.classification_level > 0) {
        const auto nature = sound.nature;
        std::string source = std::string(sound.kind == SonarObservationKind::AcousticIntercept
            ? "INTERCEPT#" : "SONAR-P#") + std::to_string(sound.sensor_id) + " signature";
        if (sound.propulsion != AcousticPropulsionType::Unknown) source += std::string(", ") + propulsion_name(sound.propulsion);
        votes.push_back({nature == game_sonar::Nature::Torpedo ? "torpedo"
            : nature == game_sonar::Nature::Submarine ? "subsurface" : "surface", source});
    }

    // An echo shows depth only from an array that searches for submarines alone.
    const auto add_sonar = [&](const std::vector<SonarObservation>& samples,
                               const std::map<int, uint32_t>& confirmations,
                               const char* family) {
        for (const auto& sample : samples) {
            if (sample.kind == SonarObservationKind::AcousticIntercept) continue;
            const auto count = confirmations.find(sample.sensor_id);
            if (count == confirmations.end() || count->second < 2) continue;
            const auto sensor = std::find_if(observer->sonars.begin(), observer->sonars.end(),
                [&](const SonarSensorRuntime& sonar) { return sonar.sensor_id == sample.sensor_id; });
            if (sensor == observer->sonars.end()) continue;
            if (sensor->surface_search != sensor->submarine_search) {
                const std::string type = sensor->submarine_search ? "subsurface" : "surface";
                votes.push_back({type, std::string(family) + "#" +
                    std::to_string(sample.sensor_id) +
                    (sensor->submarine_search ? " submarine-search" : " surface-search")});
            }
        }
    };
    add_sonar(contact.active_sonar_observations, contact.active_sonar_observation_counts, "SONAR-A");

    // One look tells a flying target from one on the water.
    for (const auto& sample : contact.visual_observations)
        votes.push_back({sample.airborne ? "air" : "surface",
            "VISUAL#" + std::to_string(sample.sensor_id) + " sighting"});
    return votes;
}

template<class Platforms>
void assess_classification(PlatformContactRecord& contact,
                           const ContactDesignationCatalog& designators,
                           const Platforms& platforms, double now_sec) {
    const auto votes = domain_votes(contact, platforms);
    std::set<std::string> domains;
    for (const auto& vote : votes) domains.insert(vote.contact_type);
    // A surfaced submarine looks like a surface contact to radar and eyes;
    // its sound settles the matter.
    if (contact.best_sonar_classification.nature == game_sonar::Nature::Submarine) domains.erase("surface");

    std::string assessed = "unknown";
    std::string reason;
    if (domains.size() == 1) {
        assessed = *domains.begin();
        for (const auto& vote : votes) {
            if (vote.contact_type != assessed) continue;
            if (!reason.empty()) reason += ",";
            reason += vote.source;
        }
    } else if (domains.size() > 1) {
        // Conflicting domain-specific observations remain unclassified.
        reason = "ambiguous conflicting domain evidence";
    } else if (std::any_of(contact.sonar_observations.begin(), contact.sonar_observations.end(),
            [](const SonarObservation& sample) {
                return sample.kind == SonarObservationKind::AcousticIntercept;
            })) {
        assessed = "emitter";
        reason = "acoustic intercept of an active sonar";
    } else if (!contact.esm_observations.empty()) {
        // ESM alone establishes an emitting source, not its platform type,
        // missile status, affiliation, or identity.
        assessed = "emitter";
        reason = "ESM bearing/intercept evidence";
    }

    if (!designators.contains(assessed)) assessed = "unknown";
    if (contact.contact_type != assessed) {
        std::ostringstream transition;
        const auto brevity = [&](const std::string& type) {
            std::string value = designators.format(type, 1);
            const auto suffix = value.rfind('-');
            if (suffix != std::string::npos) value.erase(suffix);
            return value;
        };
        transition << "T+" << now_sec << " "
                   << brevity(contact.contact_type) << " -> "
                   << brevity(assessed);
        if (!reason.empty()) transition << " [" << reason << "]";
        contact.classification_history.push_back(transition.str());
        contact.contact_type = assessed;
    }
    contact.classified = assessed != "unknown";
    contact.classification_reason = contact.classified ? reason : std::string{};
}

inline void assess_affiliation(PlatformContactRecord& contact) {
    (void)contact; // No modeled local IFF/operator evidence is consumed here.
}

inline void assess_identification(PlatformContactRecord& contact) {
    // Positive identification needs an observation that recognized the platform.
    // It is never inferred from domain, emitter, motion or affiliation, and is
    // not withdrawn when the target later moves out of recognition range.
    if (contact.platform_identified) return;
    for (const auto& sample : contact.visual_observations) {
        if (!sample.recognized) continue;
        contact.platform_identified = true;
        contact.identification_reason = "VISUAL#" + std::to_string(sample.sensor_id) + " recognition";
        return;
    }
    if (contact.best_sonar_classification.classification_level >= 3) {
        contact.platform_identified = true;
        contact.identification_reason = "SONAR-P#" +
            std::to_string(contact.best_sonar_classification.sensor_id) + " signature match";
    }
}

template<class Platforms>
void assess(PlatformContactRecord& contact,
            const ContactDesignationCatalog& designators,
            const Platforms& platforms, double now_sec) {
    assess_classification(contact, designators, platforms, now_sec);
    assess_affiliation(contact);
    assess_identification(contact);
}

// Compatibility/normalization-only entry point retained for callers that
// do not provide the observer platform catalogue. It validates already-held
// knowledge but deliberately performs no evidence assessment or promotion.
inline void process(PlatformEvidenceStore& store,
                    const ContactDesignationCatalog& designators) {
    for (auto& [side, observers] : store) {
        (void)side;
        for (auto& [observer_id, targets] : observers) {
            (void)observer_id;
            for (auto& [target_id, contact] : targets) {
                (void)target_id;
                if (!designators.contains(contact.contact_type)) {
                    contact.contact_type = "unknown";
                    contact.classification_reason.clear();
                    contact.platform_identified = false;
                }
                contact.classified = contact.contact_type != "unknown";
                // A generic/unknown designation cannot carry a positive
                // platform identity, regardless of stale caller state.
                if (!contact.classified) {
                    contact.platform_identified = false;
                }
            }
        }
    }
}

// Each observer is assessed independently. Side fusion happens later under
// the existing sharing policy; no observer receives another observer's data.
template<class Platforms>
void process(PlatformEvidenceStore& store,
             const ContactDesignationCatalog& designators,
             const Platforms& platforms, double now_sec) {
    for (auto& [side, observers] : store) {
        (void)side;
        for (auto& [observer_id, targets] : observers) {
            (void)observer_id;
            for (auto& [target_id, contact] : targets) {
                (void)target_id;
                assess(contact, designators, platforms, now_sec);
            }
        }
    }
}

} // namespace game_platform_knowledge
