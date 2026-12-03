#ifndef CR3_DICTIONARY_UI_H
#define CR3_DICTIONARY_UI_H
#include "crgui.h"
#include <algorithm>
#include <cstdlib>

namespace dictview {
inline CRGUIAcceleratorTableRef withPageKeys(CRGUIAcceleratorTableRef dictionary,
                                             CRGUIAcceleratorTableRef reader)
{
    if (reader.isNull())
        return dictionary;
    CRGUIAcceleratorTableRef keys(dictionary.isNull() ? new CRGUIAcceleratorTable()
                                                       : new CRGUIAcceleratorTable(*dictionary));
    for (int command : {DCMD_PAGEUP, DCMD_PAGEDOWN}) {
        int key, flags;
        if (reader->findCommandKey(command, 0, key, flags) && !keys->findKeyAccelerator(key, flags))
            keys->add(key, flags, command, 0);
    }
    return keys;
}

inline int titleHeight(const lvRect &window, bool showToolbar) {
    const int row = std::min(window.height()/4, window.width() >= 1000 ? 72 : 56);
    return showToolbar ? 2 * row : row;
}
// The same rectangles drive painting and touch input, in every orientation.
struct Header {
    lvRect buttons[7];
    Header(const lvRect &rc, bool showToolbar, bool showEntries = false) {
        int middle = showToolbar ? rc.top + rc.height()/2 : rc.bottom;
        int closeWidth = std::max(80, rc.width()/7);
        buttons[0] = lvRect(rc.left,rc.top,rc.right-closeWidth,middle);
        buttons[1] = lvRect(rc.right-closeWidth,rc.top,rc.right,middle);
        if (!showToolbar) {
            if (showEntries) {
                const int width = std::min(buttons[0].width() / 3, std::max(90, rc.width() / 6));
                buttons[4] = lvRect(buttons[0].right - width, rc.top, buttons[0].right, middle);
                buttons[0].right -= width;
            }
            return;
        }
        const int order[] = {6,4,5,2,3};
        for (int i=0;i<5;++i)
            buttons[order[i]] = lvRect(rc.left+rc.width()*i/5,middle,rc.left+rc.width()*(i+1)/5,rc.bottom);
    }
    int hit(int x,int y) const {
        for (int i=0;i<7;++i) if (buttons[i].isPointInside(lvPoint(x,y))) return i;
        return -1;
    }
};
enum class TouchAction { None, Tap, PreviousPage, NextPage };
class TouchGesture {
    lvPoint origin;
    int threshold = 0;
    bool active = false, inScrollableArea = false, moved = false, cancelled = false;

public:
    bool captured() const { return active; }
    void begin(lvPoint point, bool scrollable, const lvRect &panel) {
        origin = point;
        active = true;
        inScrollableArea = scrollable;
        moved = cancelled = false;
        threshold = std::max(24, std::min(48, std::min(panel.width(), panel.height()) / 12));
    }
    void move(lvPoint point) {
        moved = moved || std::max(std::abs(point.x - origin.x), std::abs(point.y - origin.y)) > threshold / 3;
    }
    void cancel() { cancelled = true; }
    void reset() { active = false; }
    TouchAction release(lvPoint point) {
        if (!active)
            return TouchAction::None;
        reset();
        if (cancelled)
            return TouchAction::None;
        int dy = point.y - origin.y;
        if (inScrollableArea && std::abs(dy) >= threshold && std::abs(dy) > std::abs(point.x - origin.x))
            return dy < 0 ? TouchAction::NextPage : TouchAction::PreviousPage;
        move(point);
        return moved ? TouchAction::None : TouchAction::Tap;
    }
};
inline lString32 articlePosition(int page, int pageCount, int visiblePages) {
    if (visiblePages <= 0 || pageCount <= visiblePages)
        return lString32();
    int screens = (pageCount + visiblePages - 1) / visiblePages;
    return lString32::itoa(std::min(screens, std::max(0, page) / visiblePages + 1)) + U" / " + lString32::itoa(screens);
}
struct PageNavigation {
    lvRect previous, counter, next;
    lString32 position;
    bool canGoBack = false, canGoForward = false;

    PageNavigation() = default;
    PageNavigation(const lvRect &caption, int page, int pageCount, int visiblePages)
        : PageNavigation(caption, visiblePages > 0 && page > 0, visiblePages > 0 && page + visiblePages < pageCount,
                         articlePosition(page, pageCount, visiblePages)) {}
    PageNavigation(const lvRect &caption, bool back, bool forward, const lString32 &label = lString32())
        : position(label), canGoBack(back), canGoForward(forward) {
        const int button = std::min((caption.width() - 36) / 8, caption.height());
        if ((!back && !forward) || button <= 0)
            return;
        const int left = caption.right - button * 4;
        previous = lvRect(left, caption.top, left + button, caption.bottom);
        next = lvRect(caption.right - button, caption.top, caption.right, caption.bottom);
        counter = lvRect(previous.right, caption.top, next.left, caption.bottom);
    }
};
struct Entries {
    lvRect area;
    int count;
    explicit Entries(const lvRect &rc) : area(rc),
        count(std::max(1,rc.height()/(rc.width()>=1000?96:76))) {}
    lvRect row(int i) const { return lvRect(area.left,area.top+area.height()*i/count,area.right,area.top+area.height()*(i+1)/count); }
    int hit(int x,int y,int available) const {
        if (!area.isPointInside(lvPoint(x,y))) return -1;
        for (int i=0;i<std::min(count,available);++i) if (row(i).isPointInside(lvPoint(x,y))) return i;
        return -1;
    }
};
inline LVFontRef font(int size,bool bold=false) {
    return fontMan->GetFont(size,bold?700:400,false,css_ff_sans_serif,lString8("Liberation Sans, DejaVu Sans"));
}
inline lString32 fit(lString32 text, LVFontRef f, int width) {
    if (width<=0 || f.isNull()) return lString32();
    if (f->getTextWidth(text.c_str(),text.length())<=static_cast<unsigned>(width)) return text;
    int low=0,high=text.length();
    while (low<high) {
        int middle=(low+high+1)/2;
        lString32 candidate=text.substr(0,middle)+U"…";
        if (f->getTextWidth(candidate.c_str(),candidate.length())<=static_cast<unsigned>(width)) low=middle;
        else high=middle-1;
    }
    return text.substr(0,low)+U"…";
}
inline void label(LVDrawBuf &buf,CRRectSkinRef skin,const lvRect &rc,const lString32 &text,int size,bool bold=false,bool center=false) {
    lvRect padded(rc); padded.left+=10; padded.right-=10;
    LVFontRef f=font(size,bold);
    skin->drawText(buf,padded,fit(text,f,padded.width()),f,0,0xffffff,
        SKIN_VALIGN_CENTER | (center?SKIN_HALIGN_CENTER:SKIN_HALIGN_LEFT));
}
inline void dropdown(LVDrawBuf &buf,const lvRect &rc) {
    // Draw the indicator ourselves: reader fonts may not contain U+25BE.
    int x=rc.right-24, y=(rc.top+rc.bottom)/2-4;
    for (int row=0;row<8;++row) buf.FillRect(x-8+row,y+row,x+8-row,y+row+1,0);
}
inline void pageArrow(LVDrawBuf &buf, lvRect rect, bool down, bool enabled) {
    rect.shrinkBy(lvRect(4, 6, 4, 6));
    if (rect.isEmpty()) return;
    const lUInt32 color = enabled ? 0x000000 : 0xaaaaaa;
    buf.DrawFrame(rect, color, 1);
    const int size = std::min(10, std::min(rect.width() / 4, rect.height() / 4));
    const int x = (rect.left + rect.right) / 2;
    const int y = (rect.top + rect.bottom - size) / 2;
    for (int row = 0; row < size; ++row) {
        const int half = down ? size - row - 1 : row;
        buf.FillRect(x - half, y + row, x + half + 1, y + row + 1, color);
    }
}
inline void pageCaption(LVDrawBuf &buf, CRRectSkinRef skin, const PageNavigation &navigation,
                        int size, bool browsingEntries, bool touchSupported) {
    lvRect row = navigation.counter;
    const lString32 title = Utf8ToUnicode(browsingEntries ? _("Entries") : _("Definition"));
    const bool showSwipe = !browsingEntries && touchSupported;
    const int lines = 1 + (!navigation.position.empty() ? 1 : 0) + (showSwipe ? 1 : 0);
    const int lineHeight = row.height() / lines;
    if (lineHeight <= 0) return;
    row.bottom = row.top + lineHeight;
    label(buf, skin, row, title, std::min(size, lineHeight), true, true);
    if (!navigation.position.empty()) {
        row.top = row.bottom;
        row.bottom += lineHeight;
        label(buf, skin, row, navigation.position, std::min(size, lineHeight), false, true);
    }
    if (showSwipe) {
        row.top = row.bottom;
        row.bottom += lineHeight;
        label(buf, skin, row, Utf8ToUnicode(_("Swipe ↑↓")), std::min(size - 2, lineHeight), false, true);
    }
}
inline void header(LVDrawBuf &buf,CRRectSkinRef skin,const lvRect &rc,const lString32 &caption,int selected,bool active,bool showToolbar,
                   const PageNavigation &navigation = PageNavigation(), bool showEntries = false,
                   bool browsingEntries = false, bool touchSupported = false) {
    skin->draw(buf,rc);
    Header layout(rc,showToolbar,showEntries);
    const char *labels[]={"",_("Close"),_("Google"),_("Wikipedia"),_("Entries"),_("Pick word"),_("Search")};
    int size=std::max(14,std::min(rc.width()>=1000?30:24,layout.buttons[0].height()/2));
    for (int i=0;i<7;++i) {
        const lvRect &r=layout.buttons[i];
        if (r.isEmpty()) continue;
        lvRect text(r);
        if (i == 0) {
            if (!navigation.previous.isEmpty()) {
                text.right = navigation.previous.left;
                pageCaption(buf, skin, navigation, std::max(14, size - 9), browsingEntries, touchSupported);
                pageArrow(buf, navigation.previous, false, navigation.canGoBack);
                pageArrow(buf, navigation.next, true, navigation.canGoForward);
            }
            dropdown(buf, text);
            text.right -= 36;
        }
        label(buf,skin,text,i==0?caption:lString32(labels[i]),size,i==0,i!=0);
        buf.FillRect(r.left,r.bottom-1,r.right,r.bottom,0);
        if (i!=0) buf.FillRect(r.left,r.top,r.left+1,r.bottom,0);
        if (active && selected==i) buf.InvertRect(r.left+2,r.top+2,r.right-2,r.bottom-2);
    }
}
inline void entry(LVDrawBuf &buf,CRRectSkinRef skin,const lvRect &rc,const lString32 &word,const lString32 &preview,bool selected) {
    buf.FillRect(rc,0xffffff);
    lvRect title(rc),detail(rc); title.bottom=rc.top+rc.height()/2; detail.top=title.bottom;
    int size=std::max(16,std::min(34,rc.height()/3));
    label(buf,skin,title,word,size,true);
    label(buf,skin,detail,preview,size-3);
    buf.FillRect(rc.left,rc.bottom-1,rc.right,rc.bottom,0xaaaaaa);
    if (selected) buf.InvertRect(rc.left+2,rc.top+2,rc.right-2,rc.bottom-2);
}
inline lString32 entrySummary(lString32 text) {
    // A row should show the meaning before a dictionary's long list of IPA
    // variants. Pronunciation remains intact in the full article.
    int start=0;
    while (start<text.length() && text[start]==U'/') {
        int end=start+1;
        while (end<text.length() && text[end]!=U'/') ++end;
        if (end==text.length() || (end+1<text.length() && text[end+1]!=U' ' && text[end+1]!=U',')) break;
        int next=end+1;
        while (next<text.length() && (text[next]==U' ' || text[next]==U',')) ++next;
        if (next==text.length()) break;
        start=next;
    }
    if (start) text=text.substr(start);
    return text;
}
inline lString32 name(lString32 raw, const char **code = nullptr) {
    if (code) *code = nullptr;
    int suffix = raw.pos(U" (StarDict)");
    lString32 plain = suffix < 0 ? raw : raw.substr(0, suffix);
    const struct {
        const char *code;
        const char *original;
        const char *label;
    } names[] = {
        {"cs-cs", "reader.dict CS", _("Czech definitions")},
        {"cs-en", "čeština-English FreeDict+WikDict dictionary", _("Czech → English")},
        {"cs-ru", "čeština-Русский FreeDict+WikDict dictionary", _("Czech → Russian")},
        {"de-de", "reader.dict DE", _("German definitions")},
        {"de-en", "Deutsch-English FreeDict+WikDict dictionary (de-en)", _("German → English")},
        {"en-en", "reader.dict EN", _("English definitions")},
        {"en-cs", "English-čeština FreeDict+WikDict dictionary", _("English → Czech")},
        {"en-de", "English-Deutsch FreeDict+WikDict dictionary (en-de)", _("English → German")},
        {"en-es", "English-español FreeDict+WikDict dictionary (en-es)", _("English → Spanish")},
        {"en-fr", "English-français FreeDict+WikDict dictionary (en-fr)", _("English → French")},
        {"en-pl", "English-język polski FreeDict+WikDict dictionary (en-pl)", _("English → Polish")},
        {"en-ru", "English-Русский FreeDict+WikDict dictionary (en-ru)", _("English → Russian")},
        {"es-es", "reader.dict ES", _("Spanish definitions")},
        {"es-en", "español-English FreeDict+WikDict dictionary (es-en)", _("Spanish → English")},
        {"fr-fr", "reader.dict FR", _("French definitions")},
        {"fr-en", "français-English FreeDict+WikDict dictionary (fr-en)", _("French → English")},
        {"pl-pl", "reader.dict PL", _("Polish definitions")},
        {"pl-en", "język polski-English FreeDict+WikDict dictionary (pl-en)", _("Polish → English")},
        {"ru-ru", "reader.dict RU", _("Russian definitions")},
        {"ru-cs", "Русский-čeština FreeDict+WikDict dictionary", _("Russian → Czech")},
        {"ru-en", "Русский-English FreeDict+WikDict dictionary (ru-en)", _("Russian → English")},
        {"uk-uk", "reader.dict UK", _("Ukrainian definitions")},
    };
    for (const auto &name : names) {
        if (plain == lString32("ReaderTools ") + name.code || plain == lString32(name.original)) {
            if (code) *code = name.code;
            return lString32(name.label);
        }
    }
    return raw;
}
inline bool relevantSuggestion(lString32 query, lString32 headword) {
    query.lowercase();
    headword.lowercase();
    return !query.empty() && headword.startsWith(query);
}
inline lString8 bookDictionaryKey(const lString32 &filename) {
    if (filename.empty()) return lString8();
    const lString8 bytes = UnicodeToUtf8(filename);
    const char digits[] = "0123456789abcdef";
    lString8 key("cr3.pocketbook.book.dictionary.");
    for (int i = 0; i < bytes.length(); ++i) {
        unsigned char byte = static_cast<unsigned char>(bytes[i]);
        key << digits[byte >> 4] << digits[byte & 15];
    }
    return key;
}
inline lString32 primaryLanguage(lString32 language) {
    language.lowercase();
    int sep = language.pos(U"-");
    if (sep < 0) sep = language.pos(U"_");
    if (sep >= 0) language = language.substr(0, sep);
    if (language == "eng") return lString32("en");
    if (language == "ces" || language == "cze") return lString32("cs");
    if (language == "deu" || language == "ger") return lString32("de");
    if (language == "spa") return lString32("es");
    if (language == "fra" || language == "fre") return lString32("fr");
    if (language == "pol") return lString32("pl");
    if (language == "rus") return lString32("ru");
    if (language == "ukr") return lString32("uk");
    return language;
}
inline lString32 queryLanguage(lString32 word, lString32 bookLanguage, const lString32 &from, const lString32 &to) {
    word.lowercase();
    bool latin = false, cyrillic = false, russian = false, ukrainian = false;
    for (int i = 0; i < word.length(); ++i) {
        lChar32 ch = word[i];
        latin |= (ch >= U'a' && ch <= U'z') || ((ch >= 0x00c0 && ch <= 0x024f) && (lGetCharProps(ch) & CH_PROP_ALPHA));
        cyrillic |= ch >= 0x0400 && ch <= 0x052f;
        russian |= ch == U'ы' || ch == U'э' || ch == U'ё' || ch == U'ъ';
        ukrainian |= ch == U'і' || ch == U'ї' || ch == U'є' || ch == U'ґ';
    }
    if (latin == cyrillic || (russian && ukrainian)) return lString32();
    if (russian || ukrainian) return lString32(russian ? "ru" : "uk");
    for (const lString32 &language : {primaryLanguage(bookLanguage), from, to}) {
        if (cyrillic ? (language == "ru" || language == "uk") :
            (language == "en" || language == "cs" || language == "de" ||
             language == "es" || language == "fr" || language == "pl"))
            return language;
    }
    return lString32();
}
struct DictionaryPreference {
    lString32 current, from, to, source, preferred;
    DictionaryPreference(const lString32 &book, const lString32 &ui)
        : source(primaryLanguage(book)), preferred(primaryLanguage(ui)) {}
    DictionaryPreference(const lString32 &word, const lString32 &book, const lString32 &ui, const lString32 &selected) {
        const char *code = nullptr;
        name(selected, &code);
        if (code) current = lString32(code);
        from = current.substr(0, 2);
        to = current.substr(3, 2);
        source = queryLanguage(word, book, from, to);
        preferred = primaryLanguage(ui);
    }
    int score(const lString32 &pair) const {
        if (source.empty() || pair == current || pair.substr(0, 2) != source) return 0;
        lString32 target = pair.substr(3, 2);
        if (source == to && target == from && from != to) return 10;
        if (target == to && target != source) return 8;
        if (target == preferred && target != source) return 6;
        if (target == source) return 4;
        return 2;
    }
};
inline int suggestDictionary(const DictionaryPreference &preference, char **installed, int count, int selected) {
    if (preference.source.empty()) return -1;
    int choice = -1, best = 0;
    for (int i = 0; i < count; ++i) {
        if (i == selected) continue;
        const char *code = nullptr;
        lString32 raw = Utf8ToUnicode(installed[i]);
        name(raw, &code);
        if (!code) continue;
        int score = preference.score(lString32(code));
        if (score && raw.pos(U" (StarDict)") >= 0) ++score;
        if (score > best) {
            best = score;
            choice = i;
        }
    }
    return choice;
}
struct MissLayout {
    lvRect message, suggestion, edit;
    MissLayout(lvRect body, bool hasSuggestion) {
        const int row = std::min(body.width() >= 1000 ? 62 : 52, body.height() / (hasSuggestion ? 3 : 2));
        message = lvRect(body.left, body.top, body.right, body.top + row);
        if (hasSuggestion)
            suggestion = lvRect(body.left, message.bottom, body.right, message.bottom + row);
        const int top = hasSuggestion ? suggestion.bottom : message.bottom;
        edit = lvRect(body.left, top, body.right, top + row);
    }
};
inline void missAction(LVDrawBuf &buf, CRRectSkinRef skin, const lvRect &rc, const lString32 &text, bool selected) {
    if (rc.isEmpty()) return;
    buf.FillRect(rc.left + 10, rc.top, rc.right - 10, rc.top + 1, 0xaaaaaa);
    label(buf, skin, rc, text, std::min(28, rc.height()/2), true);
    if (selected) buf.InvertRect(rc.left + 2, rc.top + 2, rc.right - 2, rc.bottom - 2);
}

}
#endif
