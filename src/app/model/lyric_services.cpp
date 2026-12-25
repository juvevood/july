#include "app/model/lyric_services.hpp"

#include <expat.h>

#include <charconv>
#include <cmath>
#include <memory>

#include "bili/bili.hpp"
#include "core/encoding.hpp"
#include "core/json.hpp"
#include "net/fetch.hpp"

namespace july {
    namespace {
        std::optional<uint32_t> milliseconds(std::string_view text) {
            double seconds = 0;
            const bool ms = text.ends_with("ms");
            if (text.ends_with('s')) {
                text.remove_suffix(ms ? 2 : 1);
            }
            for (;;) {
                const auto part = text.substr(0, text.find(':'));
                double value = 0;
                const auto [end, ec] = std::from_chars(part.data(), part.data() + part.size(), value);
                if (ec != std::errc{} || end != part.data() + part.size() || !std::isfinite(value) || value < 0) {
                    return {};
                }
                seconds = seconds * 60 + value;
                if (part.size() == text.size()) {
                    break;
                }
                text.remove_prefix(part.size() + 1);
            }
            const double result = seconds * (ms ? 1 : 1000);
            return result <= UINT32_MAX ? std::optional<uint32_t>(std::lround(result)) : std::nullopt;
        }

        struct Paragraph {
            LyricLine line;
            std::vector<LyricLine> lines;
            int depth = 0, aux_depth = 0, word_depth = 0;
            std::string *aux = nullptr;
            LyricWord word{};

            void begin(std::string_view tag, const char **attrs) {
                if (!depth && tag != "p") {
                    return;
                }
                ++depth;
                if (aux_depth) {
                    return;
                }
                std::optional<uint32_t> start, end;
                for (; *attrs; attrs += 2) {
                    const std::string_view name = attrs[0], value = attrs[1];
                    if (name == "begin") {
                        start = milliseconds(value);
                    } else if (name == "end") {
                        end = milliseconds(value);
                    } else if (name == "ttm:role" || name == "role") {
                        aux_depth = depth;
                        if (value == "x-translation") {
                            aux = &line.translation;
                        } else if (value == "x-roman") {
                            aux = &line.romanization;
                        }
                        return;
                    }
                }
                if (tag == "p") {
                    line.time = start.value_or(0) / 1000.0;
                } else if (!word_depth && start && end && *end > *start) {
                    word_depth = depth;
                    word = {*start, *end - *start, static_cast<uint32_t>(line.text.size()), 0};
                }
            }

            void finish() {
                if (!depth) {
                    return;
                }
                if (depth == aux_depth) {
                    aux_depth = 0;
                    aux = nullptr;
                }
                if (depth == word_depth) {
                    word_depth = 0;
                    word.to = static_cast<uint32_t>(line.text.size());
                    if (word.to > word.from && (line.words.empty() || word.start_ms >= line.words.back().start_ms)) {
                        line.words.push_back(word);
                    }
                }
                if (--depth == 0) {
                    if (!line.words.empty()) {
                        line.time = line.words.front().time();
                    }
                    if (!trim(line.text).empty()) {
                        lines.push_back(std::move(line));
                    }
                    line = {};
                }
            }
        };

        Task<std::string> read(Env &env, net::Request request) {
            request.max_bytes = 2 << 20;
            request.timeout_seconds = 5;
            auto response = co_await net::fetch(env.loop, env.http, std::move(request));
            co_return response.status == 200 && response.error.empty() ? std::move(response.body) : std::string{};
        }

        bool matches(const json::Value &item, std::string_view key, std::string_view text) {
            const auto &field = json::field(item, key);
            const auto equal = [&](const json::Value &value) {
                return std::ranges::equal(trim(json::text_view(value)), text, {}, ascii_fold, ascii_fold);
            };
            return equal(field) || std::ranges::any_of(json::array(field), equal);
        }
    } // namespace

    std::vector<LyricLine> parse_amll(std::string_view xml) {
        if (xml.empty() || xml.size() > (2u << 20)) {
            return {};
        }
        std::unique_ptr<XML_ParserStruct, decltype(&XML_ParserFree)> parser(XML_ParserCreate("UTF-8"), XML_ParserFree);
        if (!parser) {
            return {};
        }
        Paragraph state;
        XML_SetUserData(parser.get(), &state);
        if (xml.contains("<!DOCTYPE")) {
            return {};
        }
        XML_SetElementHandler(
            parser.get(),
            [](void *p, const char *name, const char **attrs) {
                static_cast<Paragraph *>(p)->begin(name, attrs);
            },
            [](void *p, const char *) {
                static_cast<Paragraph *>(p)->finish();
            });
        XML_SetCharacterDataHandler(parser.get(), [](void *p, const char *data, int n) {
            auto &s = *static_cast<Paragraph *>(p);
            if (s.aux) {
                s.aux->append(data, n);
            } else if (s.depth && !s.aux_depth) {
                s.line.text.append(data, n);
            }
        });
        if (XML_Parse(parser.get(), xml.data(), static_cast<int>(xml.size()), XML_TRUE) != XML_STATUS_OK) {
            return {};
        }
        std::ranges::stable_sort(state.lines, {}, &LyricLine::time);
        return std::move(state.lines);
    }

    Task<LyricCandidate> service_lyrics(Env &env, const Track &track, std::string_view service, std::string file) {
        const auto title = track.source == Source::bilibili ? bili::lyric_title(track.title) : trim(track.title);
        if (title.empty()) {
            co_return LyricCandidate{};
        }
        std::vector<LyricLine> lines;
        json::Value items;
        if (service == "AMLL" && !env.amll_url.empty()) {
            if (file.empty()) {
                const auto body = json::write(std::map<std::string_view, std::string_view>{{"query", title}, {"type", "title"}});
                net::Request req{.url = std::format("{}/api/search-lyrics", env.amll_url), .body = body, .headers = {"Content-Type: application/json"}};
                if (!json::read_lax(items, co_await read(env, std::move(req)))) {
                    co_return LyricCandidate{};
                }
                for (const auto &item : json::array(items)) {
                    if (!matches(item, "titles", title) && !matches(item, "title", title)) {
                        continue;
                    }
                    if (track.source != Source::bilibili && !track.artist.empty() && !matches(item, "artists", track.artist) && !matches(item, "artist", track.artist)) {
                        continue;
                    }
                    file = json::text(item, "file");
                    if (!file.empty()) {
                        break;
                    }
                }
            }
            if (!file.ends_with(".ttml") || file.contains('/') || file.contains('\\') || file.contains("..")) {
                co_return LyricCandidate{};
            }
            net::Request req{.url = std::format("{}/raw-lyrics/{}", env.amll_url, encoding::url_encode(file))};
            lines = parse_amll(co_await read(env, std::move(req)));
            if (!has_word_timing(lines)) {
                co_return LyricCandidate{};
            }
            const auto &last = lines.back();
            const double end = last.words.empty() ? last.time : last.words.back().time() + last.words.back().duration();
            if (track.duration && (end > track.duration + 3.0 || end + std::clamp(track.duration * 0.15, 30.0, 60.0) < track.duration)) {
                co_return LyricCandidate{};
            }
        } else if (service == "LRCLIB" && !env.lrclib_url.empty()) {
            net::Request req{.url = std::format("{}/api/search?track_name={}", env.lrclib_url, encoding::url_encode(title))};
            if (track.source != Source::bilibili && !track.artist.empty()) {
                req.url += std::format("&artist_name={}", encoding::url_encode(track.artist));
            }
            if (json::read_lax(items, co_await read(env, std::move(req)))) {
                lines = bili::match_lyrics(track.title, track.duration, items);
            }
            file = track.id;
        }
        if (lines.empty()) {
            co_return LyricCandidate{};
        }
        LyricCandidate result{.track = track, .lines = std::move(lines), .service = service};
        result.track.id = std::move(file);
        result.word_timed = has_word_timing(result.lines);
        result.has_romanization = has_romanization(result.lines);
        co_return result;
    }
} // namespace july
