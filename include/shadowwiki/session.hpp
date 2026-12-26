#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace shadowwiki {

// Each tab remembers its own route through the wiki. Passing an empty folder
// keeps this history entirely in memory for embedded views.
class Session {
  public:
    explicit Session(std::filesystem::path storageFolder);
    void save() const;
    void visit(std::string url);
    void remember(std::string url, float y);
    void back();
    void forward();
    void newTab(std::string url);
    void closeTab();
    void switchTab(std::size_t index);
    void bookmark(std::string url);
    bool saved(const std::string &url) const;
    bool canBack() const;
    bool canForward() const;
    const std::string &url() const;
    float scroll() const;
    std::vector<std::string> tabs() const;
    std::size_t active() const { return active_; }

    std::vector<std::string> bookmarks, recent;
    bool dark{true};
    float zoom{1};

  private:
    struct Entry {
        std::string url{"home"};
        float y{};
    };

    struct Tab {
        std::vector<Entry> history{{}};
        std::size_t cursor{};
        Entry &position() { return history[cursor]; }
        const Entry &position() const { return history[cursor]; }
    };

    std::filesystem::path folder_;
    std::vector<Tab> tabs_{{}};
    std::size_t active_{};
    void record();
    void load();
};

} // namespace shadowwiki
