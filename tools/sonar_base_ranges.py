#!/usr/bin/env python3
"""Estimate Harpoon V 50% sonar ranges that Annex K would normally give (GR-022).

Prints a table; it changes nothing. The catalogue holds the results, marked
"estimated". Replace them when the Annex K values are available.

Known values come from the worked examples in section 5.4 of the rulebook.
Active ranges use the noise-limited sonar equation, calibrated on Polinom:

    SL - 2 TL(R) - NL(f) = constant,   TL = 20 log10 R + a(f) R

with Thorp absorption and wind noise falling 17 dB for each tenfold rise in
frequency. Public source levels exist only for the SQS-53 and SQS-56, so the
other sets are placed between the SQS-56 result and Polinom by their CMO
maximum ranges, on a power law.
"""
import math

NM_M = 1852.0


def absorption_db_per_m(khz):
    f2 = khz * khz
    per_kyd = 0.1 * f2 / (1 + f2) + 40 * f2 / (4100 + f2) + 2.75e-4 * f2 + 0.003
    return per_kyd / 914.4


def one_way_loss(range_m, khz):
    return 20 * math.log10(range_m) + absorption_db_per_m(khz) * range_m


def noise_db(khz):
    return -17 * math.log10(khz)


def solve_range_nm(loss, khz):
    low, high = 1.0, 1.0e6
    for _ in range(80):
        mid = (low + high) / 2
        low, high = (mid, high) if one_way_loss(mid, khz) < loss else (low, mid)
    return low / NM_M


def main():
    # Rulebook 5.4.6.1: Polinom hull array 5.5 nm, towed body 4.5 nm. Source
    # level taken as that of the comparable SQS-53 (235 dB, US Navy filings).
    polinom = 5.5
    constant = 235 - 2 * one_way_loss(polinom * NM_M, 3.0) - noise_db(3.0)
    # SQS-56: 223 to 225 dB at 7.5 kHz (US Navy filings, Baird et al. 2014).
    for level in (223, 225):
        print(f"SQS-56 at {level} dB: "
              f"{solve_range_nm((level - constant - noise_db(7.5)) / 2, 7.5):.1f} nm active")
    sqs56 = solve_range_nm((224 - constant - noise_db(7.5)) / 2, 7.5)
    exponent = math.log(polinom / sqs56) / math.log(40 / 5)
    towed_body = 4.5 / 5.5
    print(f"power law exponent {exponent:.3f}\n")
    print(f"{'sonar':<26}{'CMO max':>8}{'active':>8}{'passive':>9}{'LF':>6}")
    # Passive hull arrays: BQQ-5A sphere 3.4 nm and conformal array 2.9 nm
    # (rulebook 5.4.6.2), taken for the BQQ-10 at 70 nm, scaled the same way.
    for name, cmo, body in (("BQQ-10", 70, 1), ("MGK-500 Skat", 40, 1), ("Polinom hull", 40, 1),
                            ("Polinom towed body", 40, towed_body), ("MGK-335 Platina", 15, 1),
                            ("SQS-56", 5, 1), ("MG-332 Titan-2", 3, 1),
                            ("MG-325 Vega", 3, towed_body), ("VGS-3 / Oka-2 dipping", 3, 1)):
        active = polinom * (cmo / 40) ** exponent * body
        scale = (cmo / 70) ** exponent * body
        print(f"{name:<26}{cmo:>8}{active:>8.1f}{3.4 * scale:>9.1f}{2.9 * scale:>6.1f}")
    # Towed arrays: TB-16A 4.3 nm (rulebook) at 70 nm; array gain in
    # proportion. The TB-29A is not rated below its predecessor TB-23 (6.8 nm).
    print()
    for name, cmo, floor in (("TB-16D", 70, 0), ("SQR-19", 70, 0), ("MG-541 Skat", 70, 0),
                             ("TB-34", 80, 0), ("TB-29A", 100, 6.8)):
        print(f"{name:<26}{cmo:>8}{'':>8}{max(floor, 4.3 * cmo / 70):>9.1f}")
    # Mine and obstacle avoidance: the CMO maximum is taken as the 10% range.
    print()
    for name, cmo in (("BQS-15", 0.4), ("MG-519 Arfa-M", 0.5)):
        print(f"{name:<26}{cmo:>8}{cmo / 1.8:>8.2f}")


if __name__ == "__main__":
    main()
