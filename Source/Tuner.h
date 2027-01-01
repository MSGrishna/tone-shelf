// Finds the pitch of a single note. Plain C++17, no JUCE.
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

// The audio thread writes the dry guitar here, the window reads the newest stretch.
template <size_t size> class AudioFeed
{
public:
    void push (float x) { const auto i = pos.load (std::memory_order_relaxed); ring[i % size].store (x, std::memory_order_relaxed); pos.store (i + 1, std::memory_order_release); }
    std::vector<float> latest (size_t n) const
    { n = std::min (n, size / 2); std::vector<float> v (n); const auto end = pos.load (std::memory_order_acquire); if (end < n) return {}; for (size_t i = 0; i < n; ++i) v[i] = ring[(end - n + i) % size].load (std::memory_order_relaxed); return v; }
    size_t written() const { return pos.load (std::memory_order_acquire); }
    void clear() { pos = 0; }
private:
    std::array<std::atomic<float>, size> ring {}; std::atomic<size_t> pos { 0 };
};

using TunerFeed = AudioFeed<1 << 17>;

constexpr double tunerWindow = 0.16;              // seconds of sound per reading

// Returns Hz, or 0 when no clear single note between 28 and 1400 Hz is sounding. Compares the note with itself one period later (McLeod's method).
inline double findPitch (const std::vector<float>& in, double fs)
{
    constexpr double pi = 3.14159265358979323846; double sum = 0, mean = 0; for (float x : in) mean += x; mean /= std::max<size_t> (1, in.size());
    for (float x : in) sum += (x - mean) * (x - mean);
    if (in.size() < 64 || std::sqrt (sum / (double) in.size()) < 4e-4) return 0;                      // about -68 dBFS
    const int step = std::max (1, (int) (fs / 12000)); const double sr = fs / step;
    // Two gentle low-passes weight the fundamental, which carries the pitch, over the sharper upper partials of a real string.
    std::vector<double> x; double a = 0, b = 0, c = 0; const double k = 1 - std::exp (-2 * pi * 700 / fs); int n = 0;
    for (float s : in) { a += k * (s - mean - a); b += k * (a - b); c += k * (b - c); if (n++ % step == 0) x.push_back (c); }
    const int skip = (int) (0.004 * sr); x.erase (x.begin(), x.begin() + skip);                       // filter start-up
    const int maxLag = (int) (sr / 27), W = (int) x.size() - maxLag - 2; if (W < maxLag) return 0;
    std::vector<double> r ((size_t) maxLag + 2);
    for (size_t t = 0; t < r.size(); ++t) { double ac = 0, e = 1e-15; for (size_t i = 0; i < (size_t) W; ++i) { ac += x[i] * x[i + t]; e += x[i] * x[i] + x[i + t] * x[i + t]; } r[t] = 2 * ac / e; }
    auto peak = [&] (int t, double& at) { const double p = r[(size_t) t - 1], q = r[(size_t) t], s = r[(size_t) t + 1], d = p - 2 * q + s; at = t + (std::abs (d) > 1e-15 ? 0.5 * (p - s) / d : 0); return q - 0.25 * (p - s) * (at - t); };
    std::vector<std::pair<double, double>> peaks; double best = 0; size_t t = 1; while (t < r.size() && r[t] > 0) ++t;
    for (; t + 1 < r.size(); ++t) if (r[t] > 0 && r[t] >= r[t - 1] && r[t] > r[t + 1]) { double at; const double h = peak ((int) t, at); peaks.push_back ({ at, h }); best = std::max (best, h); }
    if (best < 0.85) return 0;
    double lag = 0; for (auto& p : peaks) if (p.second > 0.93 * best) { lag = p.first; break; }
    // Measuring across several periods divides the rounding error of a short period.
    const double one = lag;
    for (int m = 2; m <= 24 && m * lag < maxLag - 1; ++m)
    { const auto it = std::min_element (peaks.begin(), peaks.end(), [&] (auto& p, auto& q) { return std::abs (p.first - m * lag) < std::abs (q.first - m * lag); }); if (std::abs (it->first - m * lag) > 0.15 * one || it->second < 0.9 * best) break; lag = it->first / m; }
    const double f = sr / lag; return f >= 28 && f <= 1400 ? f : 0;
}

struct Note { int midi = 0; double cents = 0; };   // cents: negative is flat
inline Note nearestNote (double hz) { const double m = 69 + 12 * std::log2 (hz / 440.0); const int n = (int) std::lround (m); return { n, 100 * (m - n) }; }
