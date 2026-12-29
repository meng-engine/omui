// omui.app.view:words — what applications' views say, in the person's language: each one's messages (its manifest's `messages`,
// D-454) given to omui's languages under its name.
export module omui.app.view:words;

import std;
import omui.app;

export namespace omui::app {

// The words of these, as their manifests have them now; again after one is found or read again.
void speak(const Apps& apps);
// Another whenever a word of theirs, or the person's language, is.
[[nodiscard]] std::uint64_t words_state();

}  // namespace omui::app
