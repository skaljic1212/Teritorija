#pragma once
// The ONLY source of randomness in the game (section 3.5).
// Wraps std::mt19937, seeded once per game, so any game can be replayed from its seed.
// The AI's Monte Carlo gets its own copy, so simulations never disturb the real sequence.
#include <cstdint>
#include <random>
#include <vector>

class Rng
{
    std::mt19937 _gen;
    std::uint32_t _seed;
public:
    explicit Rng(std::uint32_t seed = 1);

    void reseed(std::uint32_t seed);
    std::uint32_t seed() const { return _seed; }

    double uniform(double lo = 0.0, double hi = 1.0);   // [lo, hi)
    int uniformInt(int lo, int hi);                      // [lo, hi] inclusive
    bool chance(double p);                               // true with probability p
    int pickWeighted(const std::vector<double>& weights);// index chosen with prob ∝ weight; -1 if all zero

    // Fresh seed for "new game" (uses std::random_device only to PICK a seed, never during play)
    static std::uint32_t randomSeed();
};
