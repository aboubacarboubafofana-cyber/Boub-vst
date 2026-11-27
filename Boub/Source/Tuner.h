#pragma once
#include <vector>
#include <cmath>
#include <algorithm>

// Correcteur de hauteur monophonique : detection YIN + decalage synchrone a la periode
class Tuner {
public:
    int key = 0, scale = 1;              // scale : 0 chromatique, 1 majeur, 2 mineur
    float speedMs = 0.f, amount = 1.f;

    void prepare(double sampleRate) {
        sr = sampleRate;
        win = int(sr * 0.023); hop = int(sr * 0.0058);
        minTau = int(sr / 800.0); maxTau = int(sr / 70.0);
        buf.assign(N, 0.f); diff.assign(maxTau + 2, 1.f);
        w = 0; r = -double(minD); r2 = r; fade = 0; count = 0;
        period = sr / 200.0; corr = target = 0.0; note = -1000;
    }
    int latency() const { return minD; }

    float process(float x) {
        buf[w & (N - 1)] = x;
        if (++count >= hop && w > win + maxTau) { count = 0; analyse(); }
        const double a = speedMs <= 0.f ? 1.0 : 1.0 - std::exp(-1.0 / (sr * speedMs * 0.001));
        corr += a * (target - corr);
        const double ratio = std::clamp(std::pow(2.0, corr * amount / 12.0), 0.5, 2.0);

        const double d = double(w) - r;
        if (fade == 0 && (d < minD || d > minD + period + 32)) {
            r2 = r;
            r += d < minD ? -period : period;
            fadeLen = std::clamp(int(period * 0.5), 16, 256);
            fade = fadeLen;
        }
        float y = read(r);
        if (fade > 0) {
            const float g = float(fade) / float(fadeLen);
            y = y * (1.f - g) + read(r2) * g;
            r2 += ratio; --fade;
        }
        r += ratio; ++w;
        return y;
    }

private:
    static constexpr int N = 1 << 16, minD = 160;
    std::vector<float> buf, diff;
    double sr = 44100, r = 0, r2 = 0, period = 220, corr = 0, target = 0;
    long long w = 0;
    int win = 1024, hop = 256, minTau = 55, maxTau = 630, count = 0, fade = 0, fadeLen = 1, note = -1000;

    float at(long long i) const { return buf[i & (N - 1)]; }
    float read(double p) const {
        const long long i = (long long) std::floor(p);
        const float f = float(p - double(i));
        const float a = at(i - 1), b = at(i), c = at(i + 1), e = at(i + 2);
        return b + 0.5f * f * (c - a + f * (2*a - 5*b + 4*c - e + f * (3*(b - c) + e - a)));
    }
    bool inScale(int n) const {
        static const int masks[3] = { 0xFFF, 0xAB5, 0x5AD };
        return (masks[scale] >> (((n - key) % 12 + 12) % 12)) & 1;
    }
    void analyse() {
        const long long start = w - win - maxTau;
        double sum = 0, energy = 0;
        for (int i = 0; i < win; ++i) energy += at(start + i) * at(start + i);
        if (energy / win < 1e-5) { target = 0; return; }
        for (int t = 1; t <= maxTau; ++t) {
            float s = 0;
            for (int i = 0; i < win; ++i) { const float v = at(start + i) - at(start + i + t); s += v * v; }
            sum += s;
            diff[t] = sum > 0 ? float(s * t / sum) : 1.f;
        }
        int t = minTau;
        while (t < maxTau && diff[t] >= 0.15f) ++t;
        if (t >= maxTau) { target = 0; return; }       // son non voise : pas de correction
        while (t + 1 < maxTau && diff[t + 1] < diff[t]) ++t;
        const double a = diff[t - 1], b = diff[t], c = diff[t + 1], den = a - 2*b + c;
        period = t + (std::abs(den) > 1e-9 ? 0.5 * (a - c) / den : 0.0);
        const double midi = 69.0 + 12.0 * std::log2(sr / period / 440.0);
        int best = note; double bestDist = 1e9;
        for (int n = int(midi) - 3; n <= int(midi) + 4; ++n)
            if (inScale(n) && std::abs(n - midi) < bestDist) { best = n; bestDist = std::abs(n - midi); }
        // hysteresis pour eviter le tremblement entre deux notes
        if (note == -1000 || !inScale(note) || std::abs(note - midi) > bestDist + 0.15) note = best;
        target = note - midi;
    }
};
