#include "crengine.h"
#include "lvdocview.h"
#include "lvxmlutils.h"
#include "testutil.h"
#include "../cr3gui/src/pb_device_profile.h"
#include "../cr3gui/src/settings.h"
#include <string>
lString32 openedCacheFile;
lString32 currentCacheDir;
lString32 pbSkinFileName;
DECL_DEF_CR_FONT_SIZES;

int main(int argc, char **argv) {
    CHECK(argc == 3);
    CHECK(pbdevice::modelNumber("PocketBook 632 (PB632)") == "632");
    CHECK(pbdevice::modelNumber(" PB743g ") == "743G");
    CHECK(pbdevice::modelNumber(NULL).empty());
    CHECK(pbdevice::dictionarySelectionDelay("PocketBook Touch HD 3 (PB632)") == 250);
    CHECK(pbdevice::dictionarySelectionDelay("PB629") == 1000);
    CHECK(pbdevice::dictionarySelectionDelay(NULL) == 1000);
    CHECK(pbdevice::identify("PocketBook 634") != NULL);
    CHECK(!pbdevice::supported("PB634", "U634.6.9.850"));
    CHECK(!pbdevice::supported("PB1030", "U1030.6.11.1437"));
    CHECK(!pbdevice::supported("PB632", NULL));
    CHECK(pbdevice::supported("PB743g", "U743G.6.11.9999"));
    CHECK(pbdevice::supported("PB743G", "U743g.6.12.1"));
    CHECK(pbdevice::supported("PB632", "U632.6.10.1"));
    CHECK(!pbdevice::supported("PB743G", "malformed"));
    CHECK(pbfirmware::apiLevel("U629.6.11.2020") == 611);
    CHECK(pbdevice::supported("PB629", "U629.6.11.2020"));
    CHECK(pbdevice::supported("PocketBook Verse (PB629)", "U629.6.11.2020"));
    CHECK(pbdevice::identify("PocketBook 629")->dpi == 212);
    CHECK(!pbdevice::supported("PB629", "U629.6.9.862"));
    CHECK(!pbdevice::supported("PB629K3", "U629.6.11.2020"));
    CHECK(InitFontManager(lString8::empty_str));
    CHECK(fontMan->RegisterFont(lString8(argv[1])));
    for (const pbdevice::Profile &profile : pbdevice::profiles) {
        const std::string firmware = profile.firmware ? profile.firmware :
            std::string("U") + profile.model + ".6.10.1";
        CHECK(pbdevice::supported(profile.model, firmware.c_str()));
        CRPropRef defaults = LVCreatePropsContainer();
        LVStreamRef stream = LVOpenFileStream(argv[2], LVOM_READ);
        CHECK(!stream.isNull() && defaults->loadFromStream(stream.get()));
        pbdevice::applyDefaults(defaults, profile);
        CHECK(defaults->getStringDef(PROP_FONT_FACE) == U"DejaVu Sans");
        const int fontSize = (42 * profile.dpi + 150) / 300;
        const int margin = (24 * profile.dpi + 150) / 300;
        CHECK(defaults->getIntDef(PROP_FONT_SIZE) == fontSize);
        CHECK(defaults->getIntDef(PROP_PAGE_MARGIN_LEFT) == margin);
        CHECK(defaults->getIntDef(PROP_PAGE_MARGIN_RIGHT) == margin);
        CHECK(defaults->getStringDef(PROP_HYPHENATION_DICT) == U"@algorithm");
        for (int rotation = 0; rotation < 2; ++rotation) {
            LVDocView view(8);
            LVArray<int> sizes(cr_font_sizes, sizeof(cr_font_sizes) / sizeof(int));
            view.setFontSizes(sizes, true);
            view.setDefaultFontFace(lString8("DejaVu Sans"));
            view.Resize(rotation ? profile.height : profile.width, rotation ? profile.width : profile.height);
            CRPropRef preferences = LVClonePropsContainer(defaults);
            view.propsUpdateDefaults(preferences);
            view.propsApply(preferences);
            std::string text = "<FictionBook><body><section><title><p>Shared device test</p></title>";
            for (int i=0; i<80; ++i) text += "<p>Reading on a shared PocketBook package. Привет!</p>";
            text += "</section></body></FictionBook>";
            LVStreamRef book = LVCreateMemoryStream(const_cast<char *>(text.data()), text.size(), true);
            CHECK(view.LoadDocument(book, U"shared.fb2"));
            view.Render();
            CHECK(view.getPageCount() > 0 && view.getFontSize() == fontSize);
            LVDrawBuf *pixels = view.getPageImage(0)->getDrawBuf();
            bool painted = false;
            for (int y=0; y<pixels->GetHeight() && !painted; y+=4)
                for (int x=0; x<pixels->GetWidth(); x+=4)
                    if (pixels->GetPixel(x,y) != pixels->GetPixel(0,0)) { painted=true; break; }
            CHECK(painted);
        }
        CRPropRef saved = LVClonePropsContainer(defaults);
        LVStreamRef user = LVCreateStringStream(lString8("crengine.font.size=49\ncrengine.page.margin.right=0\n"));
        CHECK(saved->loadFromStream(user.get()));
        pbdevice::applyDefaults(saved, profile);
        CHECK(saved->getIntDef(PROP_FONT_SIZE) == 49 && saved->getIntDef(PROP_PAGE_MARGIN_RIGHT) == 0);
        LVStreamRef book = LVCreateStringStream(lString8("crengine.font.size=32\n"));
        CHECK(saved->loadFromStream(book.get()));
        CHECK(saved->getIntDef(PROP_FONT_SIZE) == 32);
        printf("PASS: shared defaults, saved preferences, portrait/landscape rendering and firmware admission for %s\n", profile.model);
    }
    ShutdownFontManager();
    return 0;
}
