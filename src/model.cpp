#include "shadowwiki/model.hpp"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <nlohmann/json.hpp>
#include <nuski/core/unicode_norm.h>
#include <sstream>
#include <string_view>
#include <unordered_set>
#include <utility>

namespace shadowwiki {
namespace {
using Json = nlohmann::json;

// Optional fields may be missing on partially rendered pages. Avoid copying
// entire section arrays and page bodies while serving a single navigation click.
const Json &member(const Json &object, const char *field) {
    static const Json none;
    const auto it = object.find(field);
    return it != object.end() ? *it : none;
}

const std::string &stringOf(const Json &value) {
    static const std::string empty;
    auto text = value.get_ptr<const std::string *>();
    return text ? *text : empty;
}

const std::string &field(const Json &object, const char *name) { return stringOf(member(object, name)); }

int number(const Json &object, const char *name) {
    const auto &value = member(object, name);
    return value.is_number_integer() ? value.get<int>() : 0;
}

std::string lower(std::string_view text) {
    // Fold runs of non-ASCII characters together. Most paragraphs consist of
    // long ASCII runs and a few smart quotes. Avoid decoding every code point
    // in a large reference table just for those quotes.
    std::string result;
    result.reserve(text.size());
    for (std::size_t i = 0; i < text.size();) {
        const auto c = text[i];
        if (static_cast<unsigned char>(c) < 128) {
            result += c >= 'A' && c <= 'Z' ? static_cast<char>(c + 'a' - 'A') : c;
            ++i;
        } else {
            const auto start = i++;
            while (i < text.size() && static_cast<unsigned char>(text[i]) >= 128)
                ++i;
            result += nuski::core::caseFold(text.substr(start, i - start));
        }
    }
    return result;
}

std::string pageId(const std::string &url) { return url.substr(0, url.find('#')); }

std::string fragment(const std::string &url) {
    const auto separator = url.find('#');
    return separator == url.npos ? std::string{} : url.substr(separator + 1);
}

bool archive(const Json &page) {
    const auto &kind = field(page, "kind");
    return kind == "archive" || kind == "review" || kind == "plan";
}

bool secondary(const Json &page) { return member(page, "secondary") == true; }
std::string groupOf(const Json &page) {
    if (archive(page))
        return "Archive";
    auto group = field(page, "group");
    return group.empty() ? "Guide" : group;
}
std::string label(const Json &page) {
    const auto &origin = field(page, "origin");
    auto group = origin.empty() ? groupOf(page) : origin;
    const auto &kind = field(page, "kind");
    if (lower(group) == kind)
        return field(page, "path").empty() ? group : field(page, "path");
    return group + " · " + kind;
}

Hit pageHit(const Json &page) { return {field(page, "id"), field(page, "title"), label(page), 1}; }

Hit sectionHit(const Json &page, const Json &section) {
    auto hit = pageHit(page);
    const auto &id = field(section, "id");
    const auto &heading = field(section, "title");
    if (!id.empty())
        hit.url += '#' + id;
    if (!heading.empty() && heading != hit.title) {
        hit.subtitle = hit.title + " · " + hit.subtitle;
        hit.title = heading;
    }
    hit.line = number(section, "line");
    return hit;
}

bool namesAnchor(const Json &section, const std::string &anchor) {
    const auto &aliases = member(section, "aliases");
    return field(section, "id") == anchor ||
           std::find(aliases.begin(), aliases.end(), anchor) != aliases.end();
}

int authority(const Json &page) {
    const auto &kind = field(page, "kind");
    if (kind == "rule")
        return 0;
    if (!secondary(page) && (kind == "guide" || kind == "workflow"))
        return 1;
    return kind == "reference" ? 3 : 2;
}

std::vector<std::string> namesOf(const Json &section) {
    std::vector<std::string> names{lower(field(section, "title")), lower(field(section, "task"))};
    auto add = [&](const std::string &name) {
        names.push_back(lower(name));
        if (name.starts_with("help-"))
            names.push_back(lower(name.substr(5)));
    };
    add(field(section, "id"));
    for (const auto &alias : member(section, "aliases"))
        add(stringOf(alias));
    return names;
}

// Preserve the original spelling for display, even when matching folded text.
// Only clean the visible excerpt. A single section may be an entire source map.
std::string cleanExcerpt(std::string_view text) {
    std::string out;
    bool space = false;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto c = text[i];
        if (std::isspace(static_cast<unsigned char>(c)) || c == '|') {
            space = !out.empty();
            continue;
        }
        if (c == '`' || c == '*' || c == '[')
            continue;
        if (c == ']' && text.substr(i).starts_with("](")) {
            i = text.find(')', i);
            if (i == text.npos)
                break;
            continue;
        }
        if (space)
            out += ' ';
        space = false;
        out += c;
    }
    return out;
}

std::string excerpt(std::string_view source, std::size_t match = 0) {
    if (source.empty())
        return {};
    match = std::min(match, source.size());
    auto start = match > 45 ? match - 45 : 0;
    if (start > 0) {
        const auto word = source.find_first_of(" \t\n", start);
        if (word < match)
            start = word + 1;
        while (start > 0 && start < source.size() &&
               (static_cast<unsigned char>(source[start]) & 0xc0) == 0x80)
            --start;
    }
    const auto slice = nuski::core::truncateUtf8Bytes(source.substr(start), 330);
    const auto clean = cleanExcerpt(slice);
    auto visible = nuski::core::truncateUtf8Bytes(clean, 152);
    if (visible.size() < clean.size() || start + slice.size() < source.size())
        visible += "…";
    if (start > 0)
        visible.insert(0, "…");
    return visible;
}

struct Query {
    std::string phrase;
    std::vector<std::string> terms;

    explicit Query(std::string text) {
        std::istringstream input(lower(text));
        for (std::string term; input >> term;) {
            if (!terms.empty())
                phrase += ' ';
            phrase += term;
            terms.push_back(std::move(term));
        }
    }

    std::size_t position(const std::string &body) const {
        const auto phraseAt = body.find(phrase);
        if (phraseAt != body.npos)
            return phraseAt;
        for (const auto &term : terms) {
            const auto at = body.find(term);
            if (at != body.npos)
                return at;
        }
        return 0;
    }

    int match(const std::vector<std::string> &names, const std::string &heading,
              const std::string &body) const {
        if (std::find(names.begin(), names.end(), phrase) != names.end())
            return 0;
        if (heading.find(phrase) != heading.npos)
            return 1;
        bool titleOnly = true;
        for (const auto &term : terms) {
            if (heading.find(term) != heading.npos)
                continue;
            if (body.find(term) == body.npos)
                return -1;
            titleOnly = false;
        }
        if (titleOnly)
            return 2;
        return body.find(phrase) != body.npos ? 3 : 4;
    }
};

bool linkedTo(const Json &page, const std::string &id) {
    for (const auto &name : {"links", "backlinks"})
        for (const auto &link : member(page, name))
            if (pageId(stringOf(link)) == id)
                return true;
    return false;
}

bool sharesTopic(const Json &page, const Json &topics) {
    for (const auto &topic : member(page, "topics"))
        if (std::find(topics.begin(), topics.end(), topic) != topics.end())
            return true;
    return false;
}

void locate(Hit &hit, const Json &page) {
    const auto &sections = member(page, "sections");
    // Projected task lines refer back to JSON, whose original order can differ
    // from the generated module and task list. Preserve its exact source line.
    if (field(page, "kind") == "task" || !sections.is_array())
        return;
    const auto next =
        std::upper_bound(sections.begin(), sections.end(), hit.line,
                         [](int line, const Json &section) { return line < number(section, "line"); });
    if (next != sections.begin())
        hit.url = sectionHit(page, *std::prev(next)).url;
}
} // namespace

void Model::index(const Json &entry) {
    const auto &id = field(entry, "id");
    if (id.empty() || !pages_.emplace(id, &entry).second)
        return;
    // Only the primary source may define application help IDs.
    if (!secondary(entry)) {
        for (const auto &[key, anchor] : member(entry, "help").items())
            help_.emplace(key, id + '#' + stringOf(anchor));
    }
    for (const auto &section : member(entry, "sections")) {
        auto names = namesOf(section);
        std::string heading;
        for (const auto &name : names)
            heading += name + '\n';
        auto body = lower(field(section, "text"));
        if (number(section, "level") <= 1)
            body += '\n' + lower(field(entry, "path"));
        passages_.push_back({sectionHit(entry, section), std::move(heading), std::move(body),
                             std::move(names), authority(entry), archive(entry), field(section, "text")});
    }
}

void Model::reset(std::shared_ptr<const Json> catalog) {
    pages_.clear();
    help_.clear();
    passages_.clear();
    catalog_ = std::move(catalog);
    if (catalog_)
        for (const auto &entry : member(*catalog_, "pages"))
            index(entry);
}

std::string Model::help(std::string key) const {
    for (;;) {
        auto it = help_.find(key);
        if (it != help_.end())
            return it->second;
        const auto dot = key.rfind('.');
        if (dot == key.npos)
            return {};
        key.resize(dot);
    }
}

std::string Model::resolve(const std::string &url) const {
    const auto anchor = fragment(url);
    if (catalog_ && url.starts_with(catalog_->value("primary", "book/")) && anchor.starts_with("help-")) {
        auto it = help_.find(anchor.substr(5));
        if (it != help_.end())
            return it->second;
    }
    return pages_.contains(pageId(url)) ? url : std::string{};
}

const Json *Model::page(const std::string &url) const {
    const auto it = pages_.find(pageId(resolve(url)));
    return it == pages_.end() ? nullptr : it->second;
}

int Model::sourceLine(const std::string &url) const {
    const auto *entry = page(url);
    const auto anchor = fragment(url);
    if (!entry || anchor.empty())
        return 1;
    for (const auto &section : member(*entry, "sections"))
        if (namesAnchor(section, anchor))
            return std::max(1, number(section, "line"));
    return 1;
}

std::vector<Hit> Model::search(std::string query, bool history, std::size_t limit) const {
    const Query lookup(std::move(query));
    if (lookup.terms.empty() || !limit)
        return {};
    std::vector<std::pair<int, std::size_t>> matches;
    for (std::size_t i = 0; i < passages_.size(); ++i) {
        const auto &passage = passages_[i];
        if (!history && passage.archived)
            continue;
        const int quality = lookup.match(passage.names, passage.heading, passage.text);
        if (quality >= 0)
            matches.emplace_back(quality * 8 + (passage.archived ? 4 : 0) + passage.weight, i);
    }
    const auto count = std::min(matches.size(), limit);
    std::partial_sort(matches.begin(), matches.begin() + count, matches.end());
    std::vector<Hit> results;
    for (std::size_t i = 0; i < count; ++i) {
        const auto &passage = passages_[matches[i].second];
        auto hit = passage.hit;
        hit.preview = excerpt(passage.source, lookup.position(passage.text));
        results.push_back(std::move(hit));
    }
    return results;
}

std::vector<Hit> Model::reference(std::string filter, std::string query) const {
    const auto *entry = catalog_ ? page(field(*catalog_, "reference")) : nullptr;
    if (!entry)
        return {};
    const Query lookup(std::move(query));
    std::vector<std::pair<int, Hit>> matches;
    for (const auto &row : member(*entry, "inventory")) {
        if (filter != "All" && filter != field(row, "group"))
            continue;
        const auto &title = field(row, "title");
        const auto &subtitle = field(row, "subtitle");
        const auto &preview = field(row, "preview");
        const auto name = lower(title);
        const int score =
            lookup.terms.empty() ? 0 : lookup.match({name}, name, lower(subtitle + ' ' + preview));
        if (score >= 0)
            matches.emplace_back(score, Hit{field(row, "url"), title, subtitle, 1, excerpt(preview)});
    }
    std::stable_sort(matches.begin(), matches.end(), [](const auto &a, const auto &b) {
        if (a.first != b.first)
            return a.first < b.first;
        return a.second.title < b.second.title;
    });
    std::vector<Hit> results;
    results.reserve(matches.size());
    for (auto &match : matches)
        results.push_back(std::move(match.second));
    return results;
}

std::vector<Hit> Model::browse(std::string group) const {
    std::vector<Hit> results;
    if (catalog_)
        for (const auto &entry : member(*catalog_, "pages"))
            if (group == "All" || group == groupOf(entry) || (group == "Current" && !archive(entry)))
                results.push_back(pageHit(entry));
    return results;
}

std::vector<Hit> Model::outline(const std::string &url) const {
    std::vector<Hit> results;
    if (const auto *entry = page(url))
        for (const auto &section : member(*entry, "sections"))
            if (number(section, "level") > 1)
                results.push_back(sectionHit(*entry, section));
    return results;
}

std::vector<Hit> Model::related(const std::string &url) const {
    std::vector<Hit> results;
    const auto *entry = page(url);
    if (!entry)
        return results;
    std::unordered_set<std::string> seen;
    for (const auto *relation : {"links", "backlinks"}) {
        for (const auto &ref : member(*entry, relation)) {
            const auto to = resolve(stringOf(ref));
            const auto *target = page(to);
            if (!target || target == entry || !seen.insert(to).second)
                continue;
            auto hit = pageHit(*target);
            const auto anchor = fragment(to);
            for (const auto &section : member(*target, "sections"))
                if (!anchor.empty() && namesAnchor(section, anchor))
                    hit = sectionHit(*target, section);
            hit.url = to;
            if (std::string_view(relation) == "backlinks")
                hit.subtitle = "Linked here · " + hit.subtitle;
            results.push_back(std::move(hit));
        }
    }
    return results;
}

std::vector<Hit> Model::local(const std::string &url) const {
    std::vector<Hit> rules, tasks, guides;
    const auto *entry = page(url);
    if (!entry)
        return {};
    const auto &topics = member(*entry, "topics");
    for (const auto &candidate : member(*catalog_, "pages")) {
        if (!secondary(candidate) || archive(candidate) || &candidate == entry)
            continue;
        if (field(candidate, "kind") == "task") {
            for (const auto &section : member(candidate, "sections"))
                if (sharesTopic(section, topics)) {
                    auto task = sectionHit(candidate, section);
                    task.preview = excerpt(field(section, "text"));
                    tasks.push_back(std::move(task));
                }
        } else if (sharesTopic(candidate, topics) || linkedTo(*entry, field(candidate, "id")) ||
                   member(candidate, "always_related") == true) {
            auto &dest = field(candidate, "kind") == "rule" ? rules : guides;
            dest.push_back(pageHit(candidate));
        }
    }
    rules.insert(rules.end(), guides.begin(), guides.end());
    rules.insert(rules.end(), tasks.begin(), tasks.end());
    return rules;
}

std::vector<Hit> Model::health(const std::string &url) const {
    std::vector<Hit> results, warnings, archived;
    if (!catalog_)
        return results;
    const auto filter = pageId(resolve(url));
    for (const auto &diagnostic : member(*catalog_, "diagnostics")) {
        const auto &id = field(diagnostic, "page");
        if (!url.empty() && filter != id)
            continue;
        Hit hit{id, field(diagnostic, "message"), field(diagnostic, "severity") + " · " + id,
                number(diagnostic, "line")};
        if (hit.line > 0)
            hit.subtitle += ':' + std::to_string(hit.line);
        const auto *p = page(id);
        if (p)
            locate(hit, *p);
        if (field(diagnostic, "severity") == "error")
            results.push_back(std::move(hit));
        else if (p && archive(*p))
            archived.push_back(std::move(hit));
        else
            warnings.push_back(std::move(hit));
    }
    results.insert(results.end(), std::make_move_iterator(warnings.begin()),
                   std::make_move_iterator(warnings.end()));
    results.insert(results.end(), std::make_move_iterator(archived.begin()),
                   std::make_move_iterator(archived.end()));
    return results;
}
} // namespace shadowwiki
