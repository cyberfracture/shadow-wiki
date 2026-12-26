#include "path.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <fstream>
#include <map>
#include <mutex>
#include <nuski/core/crypto.h>
#include <nuski/core/fs.h>
#include <nuski/core/unicode_norm.h>
#include <set>
#include <shadowwiki/markdown.hpp>
#include <stdexcept>
#include <thread>
#include <utility>

namespace shadowwiki {
namespace {
using Json = nlohmann::json;
namespace fs = std::filesystem;
using namespace std::chrono_literals;
using Strings = std::vector<std::string>;
using Snapshot = std::shared_ptr<const Json>;
using Stamp = std::pair<fs::file_time_type, std::uintmax_t>;
std::string nameOf(const fs::path &p) {
    auto name = p.generic_u8string();
    return {name.begin(), name.end()};
}
bool skipped(const fs::path &path) {
    static const std::set<std::string> excluded = {"build",  "out",  "node_modules", "vendor",
                                                   "target", "dist", "__pycache__"};
    const auto name = nameOf(path.filename());
    return name.starts_with('.') || excluded.contains(name);
}
bool markdown(const fs::path &path) {
    auto suffix = nameOf(path.extension());
    std::transform(suffix.begin(), suffix.end(), suffix.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });
    return suffix == ".md" || suffix == ".markdown";
}
std::string readFile(const fs::path &path) {
    if (fs::is_symlink(path) || fs::canonical(path) != path || !fs::is_regular_file(path))
        throw std::runtime_error("Expected an ordinary local file at " + nameOf(path));
    const auto size = fs::file_size(path);
    if (size > 16 * 1024 * 1024)
        throw std::runtime_error("Page exceeds 16 MiB at " + nameOf(path));
    std::string s(size, '\0');
    std::ifstream f(path, std::ios::binary);
    if (!f.read(s.data(), std::streamsize(size)))
        throw std::runtime_error("Cannot read " + nameOf(path));
    if (s.starts_with("\xEF\xBB\xBF"))
        s.erase(0, 3);
    if (s.find('\0') != std::string::npos || !nuski::core::isValidUtf8(s))
        throw std::runtime_error("Expected UTF-8 text at " + nameOf(path));
    return s;
}
bool matches(const Strings &paths, const std::string &name) {
    return std::any_of(paths.begin(), paths.end(),
                       [&](const auto &p) { return name == p || name.starts_with(p + "/"); });
}
Strings paths(const Json &object, const std::string &key) {
    auto result = object.value(key, Strings{});
    for (auto &s : result) {
        if (s.ends_with('/'))
            s.pop_back();
        const auto p = shadowwiki::fromUtf8(s);
        if (s.empty() || p.is_absolute() || p.has_root_name() || *p.begin() == ".." ||
            p.lexically_normal() != p)
            throw std::runtime_error("Use relative paths in " + key);
    }
    return result;
}
struct Group {
    std::string title;
    Strings paths;
};
struct Settings {
    Strings include, exclude, archives;
    std::vector<Group> groups;
    Json home;
    explicit Settings(const fs::path &root) {
        auto file = root / ".shadow-wiki.json";
        auto cfg = fs::exists(file) ? Json::parse(readFile(file)) : Json::object();
        if (!cfg.is_object() || cfg.value("version", 1) != 1)
            throw std::runtime_error("Unsupported .shadow-wiki.json");
        include = paths(cfg, "include");
        exclude = paths(cfg, "exclude");
        archives = paths(cfg, "archives");
        std::string name = cfg.value("title", nameOf(root.filename()));
        home = {{"title", name},
                {"headline", cfg.value("headline", name)},
                {"description", cfg.value("description", "A live collection of Markdown pages.")},
                {"project", name},
                {"cards", Json::array()},
                {"categories", Json::array()}};
        if (cfg.contains("start"))
            home["start"] = "book/" + cfg.at("start").get<std::string>();
        if (!cfg.value("cards", Json::array()).is_array() ||
            !cfg.value("categories", Json::array()).is_array())
            throw std::runtime_error("Use arrays for cards and categories");
        for (const auto &card : cfg.value("cards", Json::array())) {
            if (home["cards"].size() >= 3)
                throw std::runtime_error("Choose at most three starting pages");
            home["cards"].push_back({{"page", "book/" + card.at("page").get<std::string>()},
                                     {"title", card.at("title").get<std::string>()},
                                     {"description", card.value("description", "")}});
        }
        categories(cfg.value("categories", Json::array()));
    }
    void categories(const Json &items) {
        std::set<std::string> used = {"All",    "Guide",  "Current",   "Archive",
                                      "Health", "Recent", "Bookmarks", "Reference"};
        for (const auto &value : items) {
            auto title = value.at("title").get<std::string>();
            if (title.empty() || !used.insert(title).second)
                throw std::runtime_error("Use a unique category name: " + title);
            groups.push_back({title, paths(value, "paths")});
            home["categories"].push_back(title);
        }
    }
    std::string group(const std::string &name) const {
        for (const auto &group : groups)
            if (matches(group.paths, name))
                return group.title;
        return "Guide";
    }
    bool accepts(const std::string &path) const {
        return (include.empty() || matches(include, path)) && !matches(exclude, path);
    }
};
using Inventory = std::map<std::string, Stamp>;
Inventory scan(const fs::path &root) {
    Inventory files;
    auto opts = fs::directory_options::skip_permission_denied;
    for (auto it = fs::recursive_directory_iterator(root, opts); it != fs::recursive_directory_iterator();
         ++it) {
        const auto &path = it->path();
        const bool config = path == root / ".shadow-wiki.json";
        if (it->is_symlink() || (!config && skipped(path))) {
            it.disable_recursion_pending();
            continue;
        }
        if (!it->is_regular_file() || (!config && !markdown(path)))
            continue;
        auto name = nameOf(path.lexically_relative(root));
        if (name.find('#') != name.npos)
            continue;
        files.emplace(name, Stamp{it->last_write_time(), it->file_size()});
    }
    return files;
}
struct Edition {
    fs::path root;
    Json home;
    Json pages = Json::array(), issues = Json::array();
    std::map<std::string, size_t> index;
    void add(Json page, const Settings &cfg, const std::string &name) {
        if (matches(cfg.archives, name))
            page["kind"] = "archive";
        page["group"] = cfg.group(name);
        index.emplace(page.at("id").get<std::string>(), pages.size());
        pages.push_back(std::move(page));
    }
    void issue(const std::string &id, int line, const std::string &error) {
        issues.push_back({{"page", id}, {"line", line}, {"message", error}, {"severity", "error"}});
    }
    bool fileExists(const std::string &id) const {
        if (!id.starts_with("book/"))
            return false;
        auto p = root / shadowwiki::fromUtf8(id.substr(5));
        std::error_code ec;
        return fs::exists(p, ec) && fs::canonical(p, ec) == p && !ec;
    }
    static bool anchored(const Json &page, const std::string &key) {
        auto &sections = page.at("sections");
        return std::any_of(sections.begin(), sections.end(),
                           [&](const Json &s) { return s.at("id") == key; });
    }
    void resolve(Json &page, const Json &ref) {
        const std::string target = ref.at("href");
        const auto pos = target.find('#');
        const auto id = target.substr(0, pos);
        auto match = index.find(id);
        const auto &from = page.at("id");
        if (match == index.end()) {
            if (!fileExists(id))
                issue(from, ref.at("line"), "Missing or invalid link: " + ref.at("raw").get<std::string>());
            return;
        }
        auto &dest = pages[match->second];
        if (pos != target.npos && pos + 1 < target.size() && !anchored(dest, target.substr(pos + 1)))
            issue(from, ref.at("line"), "Missing heading: " + ref.at("raw").get<std::string>());
        if (from == id)
            return;
        page["links"].push_back(target);
        dest["backlinks"].push_back(from);
    }
    bool landing(const std::string &id) {
        auto pos = id.find('#');
        auto dest = index.find(id.substr(0, pos));
        if (dest != index.end() && (pos == id.npos || anchored(pages[dest->second], id.substr(pos + 1))))
            return true;
        issue("book/.shadow-wiki.json", 1, "Missing landing page or heading: " + id);
        return false;
    }
    void configure() {
        if (home.contains("start") && !landing(home["start"]))
            home.erase("start");
        if (!home.contains("start") && index.contains("book/README.md"))
            home["start"] = "book/README.md";
        if (home.contains("start"))
            home["index"] = home["start"];
        auto &cards = home["cards"];
        for (auto i = cards.begin(); i != cards.end();) {
            if (!landing(i->at("page")))
                i = cards.erase(i);
            else
                ++i;
        }
        if (!cards.empty())
            return;
        for (const auto &p : pages) {
            if (p.at("kind") == "archive")
                continue;
            cards.push_back({{"page", p.at("id")}, {"title", p.at("title")}, {"description", p.at("path")}});
            if (cards.size() == 3)
                break;
        }
    }
    Json finish() {
        configure();
        for (auto &page : pages) {
            for (const auto &ref : page["references"])
                resolve(page, ref);
            page.erase("references");
        }
        Json book = {{"version", 1}, {"primary", "book/"}};
        book["pages"] = std::move(pages);
        book["home"] = std::move(home);
        book["diagnostics"] = std::move(issues);
        return book;
    }
};
class Compiler {
    fs::path root;
    Inventory previous;
    std::map<std::string, Json> cache;
    bool ready{};

  public:
    explicit Compiler(fs::path root) : root(std::move(root)) {}
    Snapshot refresh() {
        auto inputs = scan(root);
        if (ready && inputs == previous)
            return {};
        Settings cfg(root);
        Edition edition{root, cfg.home, Json::array(), Json::array(), {}};
        std::map<std::string, Json> next;
        for (const auto &[name, stamp] : inputs) {
            if (name == ".shadow-wiki.json" || !cfg.accepts(name))
                continue;
            const auto it = cache.find(name);
            if (it != cache.end() && previous.at(name) == stamp)
                next.emplace(name, it->second);
            else
                next.emplace(name, parseMarkdown(name, readFile(root / shadowwiki::fromUtf8(name))));
            edition.add(next.at(name), cfg, name);
        }
        auto result = std::make_shared<Json>(edition.finish());
        previous = std::move(inputs);
        cache = std::move(next);
        ready = true;
        return result;
    }
};
class Folder final : public Source {
    struct Version {
        Snapshot data;
        std::string note = "Opening Markdown…";
    };
    std::mutex mutex;
    Version pending, display;
    bool changed = false;
    std::jthread worker;
    void publish(Snapshot book, std::string error) {
        std::lock_guard lock(mutex);
        if (!book && error == pending.note)
            return;
        if (book)
            pending.data = std::move(book);
        pending.note = std::move(error);
        changed = true;
    }
    void run(std::stop_token token, const fs::path &folder) {
        Compiler compiler(folder);
        while (!token.stop_requested()) {
            try {
                publish(compiler.refresh(), {});
            } catch (const std::exception &e) {
                publish({}, std::string("Refresh failed · ") + e.what());
            }
            for (int i = 0; i < 12 && !token.stop_requested(); ++i)
                std::this_thread::sleep_for(25ms);
        }
    }

  public:
    explicit Folder(const fs::path &root) : worker([this, root](std::stop_token stop) { run(stop, root); }) {}
    bool poll() override {
        std::lock_guard lock(mutex);
        if (!std::exchange(changed, false))
            return false;
        display = pending;
        return true;
    }
    Snapshot catalog() const override { return display.data; }
    std::string status() const override { return display.note; }
};
} // namespace
nlohmann::json catalog(const std::filesystem::path &directory) {
    Compiler compiler(std::filesystem::canonical(directory));
    return *compiler.refresh();
}
Profile markdownProfile() {
    Profile profile;
    profile.connect = [](const fs::path &dir) { return std::make_unique<Folder>(dir); };
    profile.storage = [](const fs::path &dir) {
        const auto root = nuski::core::StandardPaths::configDir();
        return root.empty() ? fs::path{} : root / "shadow-wiki" / nuski::core::sha256Hex(nameOf(dir));
    };
    return profile;
}
} // namespace shadowwiki
