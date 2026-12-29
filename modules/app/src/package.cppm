// omui.app:package — an application handed on: its directory as one signed file (`bundle@1`, mlibs.delivery.bundle), and the
// place where those of a person, a project or a machine are installed, each by its name, the version before it kept beside
// it.
//
//     auto packed = omui::app::pack("notes", key);                          // notes-0.1.0.bundle's bytes
//     omui::app::Applications mine(data / "applications");
//     auto notes = mine.install(packed->bytes, {.publisher = known});       // checked, then placed: notes->directory
//     (void)mine.back("notes");                                             // the version before again
export module omui.app:package;

import std;
import mlibs.crypto;
import :manifest;

export namespace omui::app {

inline constexpr std::string_view package_kind = "app";  // a bundle's, where it holds one

// Where this person's own are: the applications they installed, and what each keeps (empty: this system says no place).
struct Own {
    std::filesystem::path applications, state;
};
[[nodiscard]] Own own_places();
// The key a person's applications are signed by: the seed a file holds, or the one their system keeps, made on first use.
// Error: there is none that would be the same the next time.
[[nodiscard]] std::expected<mlibs::crypto::SigningKey, std::string> publisher_key(const std::optional<std::filesystem::path>& file = {});

struct Packed {
    std::string name, version, publisher;  // who signed it: the key's public half, as hex
    std::string bytes;
    std::size_t files = 0;
};
// The application of a directory, whole (what begins with `.` is left out: a history, a cache), named and versioned by its
// manifest and signed by `key`. Error: what its manifest lacks, or a file that cannot be read.
[[nodiscard]] std::expected<Packed, std::string> pack(const std::filesystem::path& directory, const mlibs::crypto::SigningKey& key);

// What a file offers, before it is installed: whose it is and what it is called, its signature and every file held to it; and
// its bytes' digest, by which it is known to be the same one later.
struct Offered {
    std::string name, version, publisher, digest;
};
[[nodiscard]] std::expected<Offered, std::string> offered(std::string_view bundle);

struct Installed {
    std::string           name, version, publisher;
    std::string           before;          // the version it took the place of, which is kept; empty: none was
    bool                  enabled = true;  // started where those installed are
    std::filesystem::path directory;       // this version's files
};

struct InstallOptions {
    std::optional<std::string> publisher;  // signed by this key alone (hex); none: whoever signed it, which is told
    bool replace = false;                  // this very version again, its files in place of those there
    // Asked before it is placed, its files apart from every other's: why it is not to be, by what the program that installs it
    // knows (it does not run, it asks more than is allowed). None: it is.
    std::function<std::expected<void, std::string>(const Manifest& app, const std::filesystem::path& directory)> check;
};

// The applications installed in a directory: `<name>/<version>/`, and `installed.json` (`installed@1`), which says which
// version of each is the one. Two programs may have the same directory: it is read as it is at each call, and what changes it
// is done by one at a time (`.lock` in it; the others wait).
class Applications {
public:
    explicit Applications(std::filesystem::path directory) : directory_(std::move(directory)) {}
    [[nodiscard]] const std::filesystem::path& directory() const noexcept { return directory_; }

    [[nodiscard]] std::vector<Installed>   all() const;
    [[nodiscard]] std::optional<Installed> find(std::string_view name) const;
    // A bundle checked — its signature, every file, that its manifest says the name and version it is sent as — unpacked apart,
    // asked about (`check`), and placed: nothing is other until then. Error: why it was not.
    std::expected<Installed, std::string> install(std::string_view bundle, const InstallOptions& options = {});
    // The version before in its place, and it is kept as the one before. Error: none is kept.
    std::expected<Installed, std::string> back(std::string_view name);
    std::expected<Installed, std::string> enable(std::string_view name, bool enabled);
    // Taken away, both its versions. What it kept of a person's is not here, and stays.
    std::expected<void, std::string> remove(std::string_view name);

private:
    std::expected<void, std::string> record(const std::vector<Installed>& all) const;
    [[nodiscard]] std::filesystem::path place(std::string_view name, std::string_view version) const;
    std::filesystem::path directory_;
};

}  // namespace omui::app
