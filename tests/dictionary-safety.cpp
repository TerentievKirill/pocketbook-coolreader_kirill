#include "../cr3gui/src/pbdictionary.h"
#include "testutil.h"
#include <string>
int main() {
    CHECK(PbDictionary::articleHtml("<head>&", " [ˈwɜːd]\r\n\003noun\001 & < 3\n\002example\ncontinued", false) ==
        "<html><body><h2 class=\"dict-headword\"><b>&lt;head&gt;&amp;</b></h2>"
        "<p><i>[ˈwɜːd]</i><br/><b>noun</b> &amp; &lt; 3<br/><i>example<br/>continued</i></p></body></html>");
    CHECK(PbDictionary::nativeArticleBody("/dev/null is a device") == "<p>/dev/null is a device</p>");
    CHECK(PbDictionary::nativeArticleBody("/ˈwɜːd/ noun") == "<p><i>/ˈwɜːd/</i> noun</p>");
    CHECK(PbDictionary::nativeArticleBody("<div><em>word</em> &amp; meaning</div>\n") ==
        "<div><em>word</em> &amp; meaning</div>\n");
    CHECK(PbDictionary::articleHtml("word", "<ol><li>definition</li></ol>", true).pos("<ol><li>definition</li></ol>") >= 0);
    // Native SDIC dictionaries can contain exactly the same HTML as StarDict.
    CHECK(PbDictionary::preview("<div>/<font color=\"gray\">med.s(ı)n</font>/, <font color='green'>noun</font><div>лекарство &amp; медицина</div>") ==
        lString32("/ med.s(ı)n /, noun лекарство & медицина"));
    CHECK(PbDictionary::preview("<b title='a > b'>medicine</b> &lt;3 &#8212; препарат") == lString32("medicine <3 — препарат"));
    CHECK(PbDictionary::preview("\002bold\001 \003strong\001\nplain") == lString32("bold strong plain"));
    CHECK(PbDictionary::preview("a < b > c, 1 < 3") == lString32("a < b > c, 1 < 3"));
    CHECK(PbDictionary::preview("unfinished <tag") == lString32("unfinished <tag"));
    CHECK(PbDictionary::preview(NULL).empty());
    CHECK(PbDictionary::preview(std::string(500,'a').c_str()).length() == 256);
    PbDictionary::ArticleSnapshot pending;
    {
        std::string word = "house", translation(12000, 'x');
        pending.set(word.c_str(), translation.c_str());
        word.assign(1000, 'z'); translation.assign(20000, 'y');
    }
    CHECK(pending.present() && !strcmp(pending.word(), "house"));
    CHECK(strlen(pending.translation()) == 12000 && pending.translation()[0] == 'x');
    PbDictionary::ArticleSnapshot retained(pending.word(), pending.translation());
    pending.clear();
    CHECK(!pending.present() && !strcmp(retained.word(), "house"));
    CHECK(strlen(retained.translation()) == 12000);
    char buffer[256];
    for (int length : {255, 256, 300}) {
        std::string source(length, 'a');
        LVCopyUtf8(buffer, sizeof(buffer), source.c_str());
        CHECK(strlen(buffer) == static_cast<size_t>(length < 256 ? length : 255));
    }
    std::string russian;
    for (int i = 0; i < 150; ++i) russian += "я";
    LVCopyUtf8(buffer, sizeof(buffer), russian.c_str());
    CHECK(strlen(buffer) == 254 && LVIsValidUtf8(buffer, strlen(buffer)));
    LVCopyUtf8(buffer, 1, "book"); CHECK(buffer[0] == 0);
    LVCopyUtf8(buffer, sizeof(buffer), NULL); CHECK(buffer[0] == 0);
    CHECK(!LVIsValidUtf8("\xc0\x80", 2));
    CHECK(!LVIsValidUtf8("\xed\xa0\x80", 3));
    CHECK(!LVIsValidUtf8("\xf4\x90\x80\x80", 4));
    CHECK(PbDictionary::redirectFor(NULL).empty());
    std::string longWord(300, 'a');
    std::string article = " (n.) see " + longWord + ".\n";
    CHECK(PbDictionary::redirectFor(article.c_str()) == lString32(longWord.c_str()));
    for (int i = 0; i < 1000; ++i) {
        CHECK(PbDictionary::redirectFor(" (n.) see apple.\n") == lString32("apple"));
        CHECK(PbDictionary::redirectFor("not a redirect").empty());
    }
    PbDictionary::RedirectChain chain;
    chain.add(lString32("A")); CHECK(!chain.canFollow(lString32("a")));
    CHECK(chain.canFollow(lString32("B"))); chain.add(lString32("B"));
    CHECK(!chain.canFollow(lString32("A")));
    for (int i = 2; i < 16; ++i) { lString32 next = lString32::itoa(i); CHECK(chain.canFollow(next)); chain.add(next); }
    CHECK(!chain.canFollow(lString32("seventeenth")));
    puts("PASS: dictionary bounds, UTF-8, redirects and cycle/hop guards");
}
