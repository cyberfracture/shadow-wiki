#pragma once
#include <filesystem>
#include <functional>
#include <memory>
#include <nlohmann/json_fwd.hpp>
#include <string>

namespace shadowwiki {
// The UI takes snapshots on its own thread. Producers can publish while the
// reader paints, and retain the previous snapshot if a refresh fails.
class Source {
  public:
    virtual ~Source() = default;
    virtual bool poll() = 0;
    virtual std::shared_ptr<const nlohmann::json> catalog() const = 0;
    virtual std::string status() const = 0;
};

struct Profile {
    using Path = std::filesystem::path;
    std::function<std::unique_ptr<Source>(const Path &)> connect;
    std::function<Path(const Path &)> storage;
    Path primaryRoot;
    std::string primary = "book/", secondary;
    std::string resetLabel = "Choose a folder", contextLabel = "Project notes";
    std::string highlightLabel = "Show in application", fallback = "home";
};
bool openSource(const std::filesystem::path &file, int line);
} // namespace shadowwiki
