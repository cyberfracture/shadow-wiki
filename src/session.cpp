#include "shadowwiki/session.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <nlohmann/json.hpp>
#include <string_view>
#include <system_error>
#include <utility>

namespace shadowwiki {
namespace {
namespace fs = std::filesystem;
using Json = nlohmann::json;
constexpr std::size_t maxHistory = 64, maxBookmarks = 256, maxRecent = 24, maxTabs = 24;
constexpr std::size_t maxBytes = 4 * 1024 * 1024;

bool valid(const std::string &url) {
    return !url.empty() && url.size() <= 2048 && url.find('\0') == url.npos;
}

float offset(float y) { return std::isfinite(y) && y >= 0 ? y : 0; }

std::string_view pageOf(std::string_view url) { return url.substr(0, url.find('#')); }

std::string_view identity(std::string_view url) {
    const auto anchor = url.find("#help-");
    if (anchor != url.npos)
        return url.substr(anchor);
    return url;
}

std::vector<std::string> urls(const Json &list, std::size_t limit) {
    std::vector<std::string> out;
    if (list.is_array()) {
        for (const auto &value : list) {
            if (out.size() == limit)
                break;
            auto url = value.get_ptr<const std::string *>();
            if (url && valid(*url))
                out.push_back(*url);
        }
    }
    return out;
}

Json readSession(const fs::path &file) {
    if (!fs::is_regular_file(file) || fs::is_symlink(file))
        return {};
    const auto size = fs::file_size(file);
    if (size > maxBytes)
        return {};
    std::ifstream input(file, std::ios::binary);
    std::string data(static_cast<std::size_t>(size), '\0');
    if (!input.read(data.data(), static_cast<std::streamsize>(data.size())))
        return {};
    return Json::parse(data, nullptr, false);
}

void publish(const fs::path &folder, const std::string &data) {
    if (data.size() > maxBytes)
        return;
    fs::create_directories(folder);
    // Reserve a unique staging area so concurrent readers never share a draft.
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto temp = folder / (".session-" + std::to_string(stamp));
    if (!fs::create_directory(temp))
        return;
    const auto draft = temp / "session.json";
    std::error_code error;
    std::ofstream output(draft, std::ios::binary);
    output << data;
    output.close();
    if (output)
        fs::rename(draft, folder / "session.json", error);
    fs::remove(draft, error);
    fs::remove(temp, error);
}
} // namespace

Session::Session(std::filesystem::path storageFolder) {
    if (storageFolder.empty())
        return;
    try {
        folder_ = fs::absolute(storageFolder).lexically_normal();
        load();
    } catch (const std::exception &) {
        // Session storage is optional. A malformed or unavailable file must
        // never prevent a reader from opening the actual documentation.
    }
}

void Session::load() {
    if (fs::weakly_canonical(folder_) != folder_)
        return;
    auto data = readSession(folder_ / "session.json");
    if (!data.is_object() || data.value("version", 0) != 1 || !data.at("tabs").is_array())
        return;
    std::vector<Tab> restored;
    for (const auto &tab : data.at("tabs")) {
        if (restored.size() == maxTabs)
            break;
        if (!tab.at("history").is_array() || tab.at("history").empty() ||
            tab.at("history").size() > maxHistory)
            return;
        Tab item;
        item.history.clear();
        for (const auto &entry : tab.at("history")) {
            const auto target = entry.at("url").get<std::string>();
            if (!valid(target))
                return;
            item.history.push_back({target, offset(entry.value("y", 0.0f))});
        }
        item.cursor = std::min(item.history.size() - 1, tab.value("cursor", std::size_t{}));
        restored.push_back(std::move(item));
    }
    if (restored.empty())
        return;
    const auto index = std::min(restored.size() - 1, data.value("active", std::size_t{}));
    const auto scale = data.value("zoom", 1.0f);
    const auto midnight = data.value("dark", true);
    bookmarks = urls(data["bookmarks"], maxBookmarks);
    recent = urls(data["recent"], maxRecent);
    tabs_ = std::move(restored);
    active_ = index;
    zoom = std::clamp(scale, 0.5f, 3.0f);
    dark = midnight;
}

void Session::save() const {
    if (folder_.empty())
        return;
    try {
        if (fs::weakly_canonical(folder_) != folder_)
            return;
        Json state{{"version", 1}, {"active", active_},      {"zoom", zoom},
                   {"dark", dark}, {"bookmarks", bookmarks}, {"recent", recent}};
        for (const auto &tab : tabs_) {
            Json history = Json::array();
            for (const auto &item : tab.history)
                history.push_back({{"url", item.url}, {"y", item.y}});
            state["tabs"].push_back({{"history", std::move(history)}, {"cursor", tab.cursor}});
        }
        publish(folder_, state.dump());
    } catch (const std::exception &) {
        // A read-only project or a failed write leaves the last session usable.
    }
}

const std::string &Session::url() const { return tabs_[active_].position().url; }
float Session::scroll() const { return tabs_[active_].position().y; }
bool Session::canBack() const { return tabs_[active_].cursor != 0; }
bool Session::canForward() const {
    const auto &tab = tabs_[active_];
    return tab.cursor + 1 < tab.history.size();
}

void Session::record() {
    if (url() == "home" || url().starts_with("group/"))
        return;
    std::erase_if(recent, [&](const auto &seen) { return pageOf(seen) == pageOf(url()); });
    recent.insert(recent.begin(), url());
    if (recent.size() > maxRecent)
        recent.pop_back();
}

void Session::remember(std::string target, float y) {
    if (!valid(target))
        return;
    auto &entry = tabs_[active_].position();
    if (!recent.empty() && recent.front() == entry.url)
        recent.front() = target;
    entry = {std::move(target), offset(y)};
}

void Session::visit(std::string target) {
    if (!valid(target) || target == url())
        return;
    auto &tab = tabs_[active_];
    tab.history.resize(tab.cursor + 1);
    if (tab.history.size() == maxHistory)
        tab.history.erase(tab.history.begin());
    tab.history.push_back({std::move(target)});
    tab.cursor = tab.history.size() - 1;
    record();
}

void Session::back() {
    if (canBack()) {
        --tabs_[active_].cursor;
        record();
    }
}

void Session::forward() {
    if (canForward()) {
        ++tabs_[active_].cursor;
        record();
    }
}

void Session::newTab(std::string target) {
    if (tabs_.size() == maxTabs)
        return;
    auto &tab = tabs_.emplace_back();
    if (valid(target))
        tab.position().url = std::move(target);
    active_ = tabs_.size() - 1;
    record();
}

void Session::closeTab() {
    tabs_.erase(tabs_.begin() + active_);
    if (tabs_.empty())
        tabs_.emplace_back();
    active_ = std::min(active_, tabs_.size() - 1);
    record();
}

void Session::switchTab(std::size_t index) {
    if (index < tabs_.size()) {
        active_ = index;
        record();
    }
}

std::vector<std::string> Session::tabs() const {
    std::vector<std::string> out;
    for (const auto &tab : tabs_)
        out.push_back(tab.position().url);
    return out;
}

bool Session::saved(const std::string &target) const {
    return std::any_of(bookmarks.begin(), bookmarks.end(),
                       [&](const auto &old) { return identity(old) == identity(target); });
}

void Session::bookmark(std::string target) {
    const auto removed =
        std::erase_if(bookmarks, [&](const auto &old) { return identity(old) == identity(target); });
    if (!removed && valid(target) && bookmarks.size() < maxBookmarks)
        bookmarks.insert(bookmarks.begin(), std::move(target));
}
} // namespace shadowwiki
