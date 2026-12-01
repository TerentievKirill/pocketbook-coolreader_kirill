#ifndef PB_DICTIONARY_H_INCLUDED
#define PB_DICTIONARY_H_INCLUDED
#include "lvstring.h"
#include "lvutf8.h"
#include "lvxmlutils.h"
#include <regex.h>
#include <set>
#include <string>
#include <vector>

namespace PbDictionary {
// Suggestion rows are plain text, regardless of the dictionary's storage format.
inline lString32 preview(const char *translation) {
    const size_t limit = 32768;
    std::string input(translation ? translation : "", translation ? strnlen(translation, limit) : 0);
    std::string text;
    for (size_t i = 0; i < input.size(); ++i) {
        char c = input[i];
        if (c == 1 || c == 2 || c == 3) continue; // legacy PocketBook style markers
        if (c == '<' && i + 1 < input.size()) {
            size_t start = i + 1;
            if (input[start] == '/') ++start;
            bool tag = start < input.size() && ((input[start] >= 'a' && input[start] <= 'z') ||
                (input[start] >= 'A' && input[start] <= 'Z') || input[start] == '!' || input[start] == '?');
            if (tag) {
                char quote = 0; size_t end = start;
                for (; end < input.size(); ++end) {
                    char next = input[end];
                    if (quote) { if (next == quote) quote = 0; }
                    else if (next == '\'' || next == '"') quote = next;
                    else if (next == '>') break;
                }
                if (end < input.size()) { text += ' '; i = end; continue; }
            }
        }
        text += c;
    }
    lString32 value = Utf8ToUnicode(text.c_str());
    PreProcessXmlString(value, 0);
    value.trim();
    return value.substr(0, 256);
}
// Deferred UI updates outlive native lookup buffers and suggestion menu rows.
class ArticleSnapshot {
    lString8 _word, _translation;
    bool _present = false;
public:
    ArticleSnapshot() {}
    ArticleSnapshot(const char *word, const char *translation) { set(word, translation); }
    void set(const char *word, const char *translation) {
        lString8 nextWord(word ? word : ""), nextTranslation(translation ? translation : "");
        _word = nextWord; _translation = nextTranslation; _present = word != NULL;
    }
    void clear() { _present = false; _word.clear(); _translation.clear(); }
    bool present() const { return _present; }
    const char *word() const { return _word.c_str(); }
    const char *translation() const { return _translation.c_str(); }
};
// While the list is open, the backend cursor stays on the last displayed entry.
// Move from there instead of looking up a boundary word that may have duplicates.
class EntryPages {
    using Step = int (*)(char **, char **);
    Step next, previous;
    std::vector<ArticleSnapshot> page;
    bool earlier = false, later = false;

    static ArticleSnapshot step(Step move) {
        char *word = nullptr, *translation = nullptr;
        if (move(&word, &translation) && word && *word)
            return ArticleSnapshot(word, translation);
        return ArticleSnapshot();
    }
    static bool hasNeighbor(Step away, Step back) {
        if (!step(away).present())
            return false;
        step(back);
        return true;
    }
public:
    EntryPages(Step next, Step previous) : next(next), previous(previous) {}
    const std::vector<ArticleSnapshot> &entries() const { return page; }

    void start(const ArticleSnapshot &first, int count, bool positioned) {
        page.assign(1, first);
        earlier = later = false;
        if (!positioned)
            return;
        earlier = hasNeighbor(previous, next);
        while (static_cast<int>(page.size()) < count) {
            ArticleSnapshot entry = step(next);
            if (!entry.present())
                return;
            page.push_back(entry);
        }
        later = hasNeighbor(next, previous);
    }
    bool nextPage(int count) {
        if (!later)
            return false;
        ArticleSnapshot first = step(next);
        if (!first.present()) {
            later = false;
            return false;
        }
        start(first, count, true);
        return true;
    }
    bool previousPage(int count) {
        if (!earlier)
            return false;
        for (size_t i = 1; i < page.size(); ++i)
            if (!step(previous).present())
                return false;
        std::vector<ArticleSnapshot> preceding;
        while (static_cast<int>(preceding.size()) < count) {
            ArticleSnapshot entry = step(previous);
            if (!entry.present())
                break;
            preceding.push_back(entry);
        }
        earlier = false;
        if (preceding.empty())
            return false;
        if (static_cast<int>(preceding.size()) == count)
            earlier = hasNeighbor(previous, next);
        later = true;
        // Return the cursor to the last row of the previous page.
        for (size_t i = 1; i < preceding.size(); ++i)
            step(next);
        page.assign(preceding.rbegin(), preceding.rend());
        return true;
    }
};
class RedirectPatterns {
    regex_t patterns[2];
    bool valid[2];
public:
    RedirectPatterns() {
        const char *rules[] = {
            "^[\n\t ]+\\([^\\)]+\\)[\t ]+(to|of|see|from)[\t ]+([a-z]+)[\\. \t\n]+$",
            "^[\n\t ]+\\([^\\)]+\\)[\t ]+([a-z\\.]+[ ])?(to|of|see|from)[\t ]+([a-z]+)[\\. \n\t]+$"
        };
        for (int i = 0; i < 2; ++i) valid[i] = regcomp(&patterns[i], rules[i], REG_ICASE | REG_EXTENDED) == 0;
    }
    ~RedirectPatterns() {
        for (int i = 0; i < 2; ++i) if (valid[i]) regfree(&patterns[i]);
    }
    lString32 find(const char *translation) const {
        if (!translation) return lString32();
        size_t length = strlen(translation);
        for (int i = 0; i < 2; ++i) {
            regmatch_t matches[5];
            if (!valid[i] || regexec(&patterns[i], translation, 5, matches, 0)) continue;
            int capture = i == 0 ? 2 : 3;
            regoff_t first = matches[capture].rm_so, last = matches[capture].rm_eo;
            if (first >= 0 && last > first && static_cast<size_t>(last) <= length)
                return Utf8ToUnicode(lString8(translation + first, last - first));
        }
        return lString32();
    }
private:
    RedirectPatterns(const RedirectPatterns &);
    RedirectPatterns &operator=(const RedirectPatterns &);
};
inline lString32 redirectFor(const char *translation) {
    static RedirectPatterns patterns;
    return patterns.find(translation);
}

class RedirectChain {
    std::set<std::string> visited;
    static std::string key(lString32 word) {
        word.lowercase();
        return UnicodeToUtf8(word).c_str();
    }
public:
    bool canFollow(const lString32 &word) const {
        return !word.empty() && visited.size() < 16 && !visited.count(key(word));
    }
    void add(const lString32 &word) { visited.insert(key(word)); }
};
}
#endif
