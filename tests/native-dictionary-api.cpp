#include "../cr3gui/src/pb_dictionary_engine.h"
#include "../cr3gui/src/pbdictionary.h"
#include "testutil.h"
#include <string>
lString32 pbSkinFileName,openedCacheFile,currentCacheDir,crCurrentLang;
static bool listsDictionary(const char *label) {
    for (char **names = pbEnumDictionaries(); names && *names; ++names) {
        if (!strcmp(*names, label))
            return true;
    }
    return false;
}

int main(int argc, char **argv) {
    CHECK(argc == 2);
    std::string storage(argv[1]);
    char **names=pbEnumDictionaries();CHECK(names&&names[0]);
    CHECK(pbOpenDictionary("Fixture English-Russian")&&!pbUsingStarDict());
    char *word=NULL,*translation=NULL;
    for(int round=0;round<100;++round) {
        CHECK(pbLookupWordExact(const_cast<char*>("house"),&word,&translation)==2);
        PbDictionary::ArticleSnapshot first(word,translation);
        CHECK(pbLookupNext(&word,&translation)==1&&!strcmp(word,"dog"));
        CHECK(strlen(translation)==12000&&translation[0]=='b');
        PbDictionary::ArticleSnapshot second(word,translation);
        CHECK(pbLookupNext(&word,&translation)==1&&!strcmp(word,"word"));
        CHECK(!strcmp(second.word(),"dog")&&second.translation()[0]=='b');
        CHECK(pbLookupNext(&word,&translation)==0&&!word&&!translation);
        CHECK(pbLookupPrevious(&word,&translation)==1&&!strcmp(word,"dog"));
        CHECK(pbLookupPrevious(&word,&translation)==1&&!strcmp(word,"house"));
        CHECK(pbLookupPrevious(&word,&translation)==0&&!word&&!translation);
        CHECK(!strcmp(first.word(),"house")&&!strcmp(first.translation(),"Exact translation"));
        CHECK(pbLookupWordExact(const_cast<char*>("missing"),&word,&translation)==0&&!word&&!translation);
        CHECK(pbLookupWord(const_cast<char*>("missing"),&word,&translation)==1&&!strcmp(word,"house"));
    }
    pbCloseDictionary();CHECK(pbLookupNext(&word,&translation)==0&&!word&&!translation);

    const char *manual = "Copied over USB (StarDict)";
    const char *shared = "Shared with KOReader (StarDict)";
    CHECK(!listsDictionary(manual));
    CHECK(!listsDictionary("Incomplete copy (StarDict)"));
    CHECK(!listsDictionary("Copy missing synonyms (StarDict)"));
    CHECK(listsDictionary(shared));
    CHECK(!rename((storage + "/incoming").c_str(),
                  (storage + "/system/dictionaries/French dictionary").c_str()));
    CHECK(listsDictionary(manual));
    CHECK(pbOpenDictionary(manual) && pbUsingStarDict());
    CHECK(pbLookupWordExact(const_cast<char *>("kočky"), &word, &translation) == 2);
    CHECK(!strcmp(word, "kočka") && !strcmp(translation, "cat"));
    CHECK(pbOpenDictionary(shared) && pbUsingStarDict());
    CHECK(pbLookupWordExact(const_cast<char *>("houses"), &word, &translation) == 2);
    CHECK(!strcmp(word, "house") && strstr(translation, "a building"));
    CHECK(pbOpenDictionary("Fixture English-Russian") && !pbUsingStarDict());
    pbCloseDictionary();
    CHECK(!rename((storage + "/system/dictionaries/French dictionary").c_str(),
                  (storage + "/incoming").c_str()));
    CHECK(!listsDictionary(manual));
    puts("PASS: manually copied StarDict and KOReader discovery, offline lookup, native switching and refresh");
    puts("PASS: firmware navigation ABI, bounded output buffers, changing words, next/previous, missing results and deferred article ownership");
}
