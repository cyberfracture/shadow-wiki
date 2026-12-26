#pragma once

#include <nlohmann/json_fwd.hpp>

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace shadowwiki {

struct Hit {
    std::string url, title, subtitle;
    int line{};
    std::string preview{};
};

// Page pointers remain valid for this catalogue generation. Hits own their text
// so old UI actions can resolve durable anchors after a catalogue replacement.
class Model {
  public:
    void reset(std::shared_ptr<const nlohmann::json> catalog);
    const nlohmann::json *page(const std::string &url) const;
    std::string resolve(const std::string &url) const;
    int sourceLine(const std::string &url) const;
    std::string help(std::string key) const;
    std::vector<Hit> search(std::string query, bool history = false, std::size_t limit = 60) const;
    std::vector<Hit> reference(std::string filter, std::string query = {}) const;
    std::vector<Hit> browse(std::string group) const;
    std::vector<Hit> outline(const std::string &url) const;
    std::vector<Hit> related(const std::string &url) const;
    std::vector<Hit> local(const std::string &url) const;
    std::vector<Hit> health(const std::string &url = {}) const;

  private:
    struct Passage {
        Hit hit;
        std::string heading, text;
        std::vector<std::string> names;
        int weight{};
        bool archived{};
        std::string_view source;
    };

    std::shared_ptr<const nlohmann::json> catalog_;
    std::unordered_map<std::string, const nlohmann::json *> pages_;
    std::unordered_map<std::string, std::string> help_;
    std::vector<Passage> passages_;

    void index(const nlohmann::json &page);
};

} // namespace shadowwiki
