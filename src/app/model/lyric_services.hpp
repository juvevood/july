#pragma once
#include "app/model/matcher.hpp"

namespace july {
    std::vector<LyricLine> parse_amll(std::string_view xml);
    Task<LyricCandidate> service_lyrics(Env &env, const Track &track, std::string_view service, std::string file = {});
} // namespace july
