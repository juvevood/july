#include "app/model/lyric_align.hpp"

#include <cmath>
#include <numbers>

#include "core/utf8.hpp"

namespace july {
    namespace {
        // Group Latin words, keep CJK syllables separate and attach punctuation to a neighbour.
        void split(LyricLine &line) {
            bool latin = false;
            for (size_t i = 0; i < line.text.size();) {
                const auto from = static_cast<uint32_t>(i);
                const auto ch = utf8::decode(line.text, i);
                const bool letter = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || (ch >= 0xc0 && ch < 0x300);
                if (!letter && (ch < 128 || std::u32string_view(U"，。！？、：；…“”《》　").contains(ch))) {
                    latin = latin && ch == 39;
                    continue;
                }
                if (!letter || !latin) {
                    if (!line.words.empty()) {
                        line.words.back().to = from;
                    }
                    line.words.push_back({0, 0, line.words.empty() ? 0u : from, static_cast<uint32_t>(line.text.size())});
                }
                latin = letter;
            }
        }
    } // namespace

    bool align_lyrics(audio::Decoder &decoder, std::span<LyricLine> lines, std::stop_token stop) {
        const auto [rate, channels, mask] = decoder.format;
        if (!rate || !channels || lines.empty()) {
            return false;
        }
        // Track mid-channel vocal-band energy every 10 ms without keeping a second PCM copy.
        const float low = 1 - std::exp(-2 * std::numbers::pi_v<float> * 150 / rate);
        const float high = 1 - std::exp(-2 * std::numbers::pi_v<float> * 4000 / rate);
        std::vector<float> pcm(4096 * channels), energy;
        float bass = 0, treble = 0, power = 0;
        uint64_t frames = 0;
        while (!stop.stop_requested()) {
            const auto n = decoder.read(pcm.data(), 4096);
            if (!n) {
                break;
            }
            for (size_t i = 0; i < n; ++i) {
                const float mid = channels == 1 ? pcm[i] : (pcm[i * channels] + pcm[i * channels + 1]) * 0.5f;
                bass += low * (mid - bass);
                treble += high * (mid - treble);
                power += (treble - bass) * (treble - bass);
                if (++frames * 100 >= (energy.size() + 1) * rate) {
                    energy.push_back(std::sqrt(power));
                    power = 0;
                }
            }
        }
        if (stop.stop_requested() || !decoder.error.empty() || energy.empty()) {
            return false;
        }

        bool changed = false;
        for (size_t i = 0; i < lines.size() && !stop.stop_requested(); ++i) {
            auto &line = lines[i];
            if (!line.words.empty() || line.time < 0 || line.time * 100 >= energy.size()) {
                continue;
            }
            const int begin = static_cast<int>(std::round(line.time * 100));
            const double next = i + 1 < lines.size() ? lines[i + 1].time : energy.size() * 0.01;
            if (next <= line.time) {
                continue;
            }
            split(line);
            const int count = static_cast<int>(line.words.size());
            if (!count) {
                continue;
            }
            int end = std::min({static_cast<int>(energy.size()), static_cast<int>(std::min(next * 100, double(energy.size()))), begin + std::max(240, 85 * count)});
            if (end - begin < 4 * count) {
                line.words.clear();
                continue;
            }
            const float peak = *std::max_element(energy.begin() + begin, energy.begin() + end);
            if (peak < 1e-5f) {
                line.words.clear();
                continue;
            }
            while (end - begin > 4 * count && energy[end - 1] < peak * 0.06f) {
                --end;
            }
            // Snap each boundary to a local attack. Disjoint windows keep the text in order.
            const float stride = static_cast<float>(end - begin) / count;
            for (int j = 0; j < count; ++j) {
                const float center = begin + j * stride;
                const int radius = std::min(35, static_cast<int>(stride * 0.45f));
                int best = static_cast<int>(std::round(center));
                float score = 0;
                for (int k = std::max(begin, best - radius), last = std::min(end - 1, best + radius); k <= last; ++k) {
                    const float rise = energy[k] - (k > begin ? energy[k - 1] : 0);
                    const float strength = rise / peak - 0.2f * std::abs(k - center) / stride;
                    if (strength > score) {
                        score = strength;
                        best = k;
                    }
                }
                auto &word = line.words[j];
                word.start_ms = best * 10;
                if (j) {
                    auto &prev = line.words[j - 1];
                    prev.duration_ms = word.start_ms - prev.start_ms;
                }
            }
            line.words.back().duration_ms = end * 10 - line.words.back().start_ms;
            changed = true;
        }
        return changed && !stop.stop_requested();
    }
} // namespace july
