#pragma once
#include <stop_token>

#include "audio/decoder.hpp"
#include "media/lyrics.hpp"

namespace july {
    bool align_lyrics(audio::Decoder &decoder, std::span<LyricLine> lines, std::stop_token stop = {});
}
