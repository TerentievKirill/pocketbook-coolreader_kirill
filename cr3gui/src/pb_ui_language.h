#ifndef CR3_PB_UI_LANGUAGE_H
#define CR3_PB_UI_LANGUAGE_H

#include "cri18n.h"
#include "lvstreamutils.h"
#include <initializer_list>
#include <memory>

namespace pbuilanguage {

constexpr char property[] = "app.interface.language";
constexpr char system[] = "system";

inline lString32 preferencePath(const char *stateDirectory) {
    return lString32(stateDirectory) + U"/cr3/interface-language";
}

struct Language {
    const char *code;
    const char *name;
};

constexpr Language choices[] = {
    {"bg", "Български"}, {"ca", "Català"}, {"cs", "Čeština"},
    {"de", "Deutsch"}, {"en", "English"}, {"es", "Español"},
    {"et", "Eesti"}, {"fr", "Français"}, {"he", "עברית / Hebrew"},
    {"hu", "Magyar"}, {"it", "Italiano"}, {"lt", "Lietuvių"},
    {"nl", "Nederlands"}, {"pl", "Polski"}, {"pt", "Português"},
    {"ro", "Română"}, {"ru", "Русский"}, {"tr", "Türkçe"},
    {"uk", "Українська"}, {"zh", "简体中文 / Chinese"},
};

inline bool supported(const lString8 &code) {
    for (const Language &choice : choices)
        if (code == choice.code)
            return true;
    return false;
}

inline lString8 deviceLanguage(lString8 code) {
    code.lowercase();
    int separator = code.pos("-");
    if (separator < 0)
        separator = code.pos("_");
    if (separator >= 0)
        code = code.substr(0, separator);
    if (code == "ua")
        code = "uk";
    return supported(code) ? code : lString8("en");
}

inline lString8 readPreference(const lString32 &path) {
    LVStreamRef stream = LVOpenFileStream(path.c_str(), LVOM_READ);
    if (!stream.isNull() && stream->GetSize() == 2) {
        char bytes[2];
        lvsize_t count = 0;
        if (stream->Read(bytes, sizeof(bytes), &count) == LVERR_OK && count == sizeof(bytes)) {
            lString8 code(bytes, count);
            if (supported(code))
                return code;
        }
    }
    return lString8(system);
}

inline bool savePreference(const lString32 &path, const lString8 &code) {
    return (code == system || supported(code)) &&
        LVWriteFileAtomic(path, LVCreateStringStream(code), false);
}

inline std::unique_ptr<CRMoFileTranslator> openCatalog(const lString8 &code,
                                                      const lString32 &directory,
                                                      const lString32 &fallback) {
    if (!supported(code) || code == "en")
        return nullptr;
    const lString32 filename = Utf8ToUnicode(code) + U".mo";
    for (const lString32 &folder : {directory, fallback}) {
        lString32 path = folder + filename;
        if (LVFileExists(path)) {
            std::unique_ptr<CRMoFileTranslator> catalog(new CRMoFileTranslator);
            if (catalog->openMoFile(path))
                return catalog;
        }
    }
    return nullptr;
}

} // namespace pbuilanguage

#endif
