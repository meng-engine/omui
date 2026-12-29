// omui.app.view:words (words.cppm).
module omui.app.view;

import std;
import mlibs.hash;
import mlibs.i18n;
import mlibs.quote;
import omui.view;
import omui.app;

namespace omui::app {

namespace {

// By application: a hash of the words given for it.
std::map<std::string, std::uint64_t, std::less<>>& words_given() {
    static std::map<std::string, std::uint64_t, std::less<>> given;
    return given;
}

}  // namespace

std::uint64_t words_state() {
    mlibs::hash::Fnv1a all;
    all.str(omui::languages().tag());
    for (const auto& [name, code] : words_given()) all.str(name), all.u64(code);
    return all.value();
}

void speak(const Apps& apps) {
    std::map<std::string, std::uint64_t, std::less<>>& given = words_given();
    for (const Apps::One& one : apps.apps()) {
        // One that does not run too: its words are data, and its views are designed before they are used.
        const Manifest& manifest = *one.app;
        if (manifest.messages.empty()) continue;
        mlibs::hash::Fnv1a words;
        for (const auto& [language, messages] : manifest.messages)
            for (const auto& [key, message] : messages) words.str(language).str(key).str(message);
        if (const auto known = given.find(manifest.name); known != given.end() && known->second == words.value()) continue;
        given.insert_or_assign(manifest.name, words.value());
        for (const auto& [language, messages] : manifest.messages) {
            const auto locale = mlibs::i18n::Locale::parse(language);
            if (!locale) {
                std::println(std::cerr, "omui.app.view: `{}` speaks `{}`, which is no language's tag", manifest.name, language);
                continue;
            }
            std::string text;
            for (const auto& [key, message] : messages)
                text += std::format("{}{}:{}", text.empty() ? "" : ",", mlibs::quote::json(std::format("{}.{}", manifest.name, key)), mlibs::quote::json(message));
            if (const auto read = omui::languages().add_messages(*locale, std::format(R"({{"$format":"messages@1","messages":{{{}}}}})", text), std::format("{}.{}.messages", manifest.name, language)); !read)
                for (const auto& problem : read.error()) std::println(std::cerr, "omui.app.view: {}", problem.text());
        }
    }
}

}  // namespace omui::app
