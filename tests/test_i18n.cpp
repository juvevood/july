#include <doctest/doctest.h>
#include "language_guard.hpp"

#include "core/i18n.hpp"
#include "media/types.hpp"

using namespace july;

TEST_CASE("cached card counts follow the selected language") {
    const july::test::LanguageGuard language_guard;
    const july::Card card{.subtitle = "DJ", .count = 12, .count_kind = july::Card::Count::songs};
    set_language(Language::en);
    CHECK(july::card_subtitle(card) == "12 songs · DJ");
    set_language(Language::zh);
    CHECK(july::card_subtitle(card) == "12 首 · DJ");
}

TEST_CASE("contextual translations disambiguate identical English keys") {
    const july::test::LanguageGuard language_guard;
    set_language(Language::en);
    CHECK(tr("Following") == "Following");
    CHECK(tr_ctx("nav", "Following") == "Following");
    set_language(Language::zh);
    CHECK(tr("Following") == "已关注");
    CHECK(tr_ctx("nav", "Following") == "关注");
    CHECK(tr_ctx("missing", "Play all") == "播放全部");
    CHECK(tr("Reduced") == "减弱");
    CHECK(tr("Page") == "页面");
    CHECK(trf("Qishui signing service request failed (HTTP {})", 404) == "汽水签名服务请求失败 (HTTP 404)");
}
