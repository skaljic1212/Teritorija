#include "Rng.h"

Rng::Rng(std::uint32_t seed) : _gen(seed), _seed(seed) {}

void Rng::reseed(std::uint32_t seed)
{
    _seed = seed;
    _gen.seed(seed);
}

double Rng::uniform(double lo, double hi)
{
    std::uniform_real_distribution<double> d(lo, hi);
    return d(_gen);
}

int Rng::uniformInt(int lo, int hi)
{
    std::uniform_int_distribution<int> d(lo, hi);
    return d(_gen);
}

bool Rng::chance(double p)
{
    return uniform() < p;
}

int Rng::pickWeighted(const std::vector<double>& weights)
{
    double total = 0;
    for (double w : weights)
        if (w > 0) total += w;
    if (total <= 0) return -1;
    double r = uniform(0.0, total);
    for (size_t i = 0; i < weights.size(); ++i)
    {
        if (weights[i] <= 0) continue;
        if (r < weights[i]) return (int)i;
        r -= weights[i];
    }
    // floating-point edge: return last positive weight
    for (size_t i = weights.size(); i-- > 0;)
        if (weights[i] > 0) return (int)i;
    return -1;
}

std::uint32_t Rng::randomSeed()
{
    std::random_device rd;
    return rd();
}
