#pragma once
#include "core/i18n.hpp"

namespace july::test {
    struct LanguageGuard {
        Language previous = language();
        ~LanguageGuard() {
            set_language(previous);
        }
    };
} // namespace july::test
