#include "cri18n.h"
#include "../cr3gui/src/pb_ui_language.h"
#include "testutil.h"
#include <cstdlib>
#include <string>
#include <unistd.h>

class TestTranslator : public CRMoFileTranslator {
public:
    using CRMoFileTranslator::add;
    using CRMoFileTranslator::sort;
    using CRMoFileTranslator::getText;
    int checkEntries() {
        CHECK(_list.length() > 0);
        for (int i = 0; i < _list.length(); ++i)
            CHECK(!strcmp(getText(_list[i]->src.c_str()), _list[i]->dst.c_str()));
        // A valid, missing key beyond the catalog's final entry.
        lString8 missing = _list[_list.length() - 1]->src;
        missing += "~missing";
        CHECK(getText(missing.c_str()) == missing.c_str());
        return 0;
    }
};

static int checkInterfaceLanguage(const char *russianCatalog) {
    char temporary[] = "/tmp/cr3-interface-language-XXXXXX";
    CHECK(mkdtemp(temporary));
    const lString32 root = Utf8ToUnicode(temporary) + U"/";
    const lString32 preference = pbuilanguage::preferencePath(temporary);
    const lString32 primary = root + U"cr3/";
    CHECK(pbuilanguage::readPreference(preference) == pbuilanguage::system);
    CHECK(pbuilanguage::deviceLanguage(lString8("ua")) == "uk");
    CHECK(pbuilanguage::deviceLanguage(lString8("DE_DE")) == "de");
    CHECK(pbuilanguage::deviceLanguage(lString8("unknown")) == "en");
    CHECK(pbuilanguage::savePreference(preference, lString8("ru")));
    CHECK(!pbuilanguage::savePreference(preference, lString8("../ru")));
    CHECK(pbuilanguage::readPreference(preference) == "ru");

    CHECK(LVWriteFileAtomic(root + U"ru.mo", LVOpenFileStream(russianCatalog, LVOM_READ), false));
    CHECK(LVWriteFileAtomic(primary + U"ru.mo", LVCreateStringStream(lString8("damaged")), false));
    CHECK(!pbuilanguage::openCatalog(lString8("de"), primary, root));
    auto catalog = pbuilanguage::openCatalog(pbuilanguage::readPreference(preference), primary, root);
    CHECK(catalog);
    CRI18NTranslator::setTranslator(catalog.release());
    CHECK(_32("Interface language") == U"Язык интерфейса");
    CRI18NTranslator::setTranslator(nullptr);
    CHECK(_32("Interface language") == U"Interface language");
    CHECK(pbuilanguage::savePreference(preference, lString8(pbuilanguage::system)));
    CHECK(pbuilanguage::readPreference(preference) == pbuilanguage::system);

    CHECK(LVDeleteFile(root + U"ru.mo"));
    CHECK(LVDeleteFile(primary + U"ru.mo"));
    CHECK(LVDeleteFile(preference));
    CHECK(rmdir(UnicodeToUtf8(primary).c_str()) == 0);
    CHECK(rmdir(temporary) == 0);
    puts("PASS: persisted language choices, firmware locale aliases, catalog fallback and English reset");
    return 0;
}

int main(int argc, char **argv) {
    CHECK(argc == 2);
    // Exercise every hit and gap at multiple sizes, including empty/singleton
    // catalogs and both odd/even search ranges.
    for (int count = 0; count <= 40; ++count) {
        TestTranslator translator;
        for (int i = count - 1; i >= 0; --i) {
            char key[20];
            sprintf(key, "key-%03d", i * 2);
            translator.add(lString8(key), lString8("translated"));
        }
        translator.sort();
        CHECK(!strcmp(translator.getText(NULL), ""));
        CHECK(!strcmp(translator.getText(""), ""));
        for (int i = 0; i <= count * 2 + 1; ++i) {
            char key[20];
            sprintf(key, "key-%03d", i);
            const char *result = translator.getText(key);
            if (i % 2 == 0 && i / 2 < count)
                CHECK(!strcmp(result, "translated"));
            else
                CHECK(result == key);
        }
        CHECK(!strcmp(translator.getText("zzzz"), "zzzz"));
    }
    TestTranslator russian;
    CHECK(russian.openMoFile(Utf8ToUnicode(lString8(argv[1]))));
    CHECK(russian.checkEntries() == 0);
    CHECK(!strcmp(russian.getText("Check for updates"), "Проверить обновления"));
    CHECK(!strcmp(russian.getText("English dictionaries"), "Словари английского языка"));
    CHECK(!strcmp(russian.getText("Restart now"), "Перезапустить"));
    CHECK(!strcmp(russian.getText("[Algorithmic Hyphenation]"), "[Алгоритмические переносы]"));
    CHECK(strstr(russian.getText("Downloading $1: $2 KB"), "$1"));
    CHECK(strstr(russian.getText("Downloading $1: $2 KB"), "$2"));
    CHECK(checkInterfaceLanguage(argv[1]) == 0);
    puts("PASS: catalog hits and missing keys, including the Russian catalog upper boundary");
    return 0;
}
