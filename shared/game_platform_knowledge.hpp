#pragma once

#include "game_sensor_evidence.hpp"
#include "contact_designator.hpp"

// GR-014 Block 3A: platform-local interpretation of already recorded evidence.
// The interface deliberately receives no Entity, side track, or other
// platform's knowledge when assessing an individual contact.
namespace game_platform_knowledge {

inline void assess_classification(PlatformContactRecord& contact,
                                  const ContactDesignationCatalog& designators) {
    // Preserve the existing classification policy. Do not infer a class from
    // authoritative target identity or invent new evidence-promotion rules.
    if (!designators.contains(contact.contact_type)) contact.contact_type = "unknown";
    contact.classified = contact.contact_type != "unknown";
}

inline void assess_affiliation(PlatformContactRecord& contact) {
    (void)contact; // Future local IFF/operator/evidence rules belong here.
}

inline void assess_identification(PlatformContactRecord& contact) {
    if (!contact.classified) contact.platform_identified = false;
}

inline void assess(PlatformContactRecord& contact,
                   const ContactDesignationCatalog& designators) {
    assess_classification(contact, designators);
    assess_affiliation(contact);
    assess_identification(contact);
}

// Each record already associates observations with one observer and target.
// Process only the records that exist; do not copy another platform's
// classification or manufacture contacts for platforms with no evidence.
inline void process(PlatformEvidenceStore& store,
                    const ContactDesignationCatalog& designators) {
    for (auto& [side, observers] : store) {
        (void)side;
        for (auto& [observer_id, targets] : observers) {
            (void)observer_id;
            for (auto& [target_id, contact] : targets) {
                (void)target_id;
                assess(contact, designators);
            }
        }
    }
}

} // namespace game_platform_knowledge
