#include "crengine.h"
#include "lvstreambuffer.h"
#include "lvstreamfragment.h"
#include "lvutf8.h"
#include "../crengine/src/lvstream/lvzipdecodestream.h"
#if defined(__linux__) && defined(_LINUX)
#include "../crengine/src/lvstream/lvfilemappedstream.h"
#endif
#include "testutil.h"
#include <cstring>
#include <limits>
lString32 pbSkinFileName, openedCacheFile, currentCacheDir;

static bool entryEquals(const LVContainerRef &archive, const lChar32 *name, const char *expected)
{
    LVStreamRef stream = archive->OpenStream(name, LVOM_READ);
    char bytes[16];
    lvsize_t count = 0;
    return !stream.isNull() && stream->Read(bytes, sizeof(bytes), &count) == LVERR_OK &&
           count == strlen(expected) && !memcmp(bytes, expected, count);
}

static int checkIncompleteDeflate()
{
    // Local file header for a DEFLATE entry declared longer than its data.
    unsigned char entry[36] = {0x50, 0x4b, 0x03, 0x04, 20};
    entry[8] = 8;
    entry[18] = 5;
    entry[22] = 10;
    entry[26] = 1;
    entry[30] = 'a';
    const unsigned char deflate[] = {0x4b, 0x4c, 0x4a, 0x06, 0}; // "abc"
    memcpy(entry + 31, deflate, sizeof(deflate));
    LVStreamRef data = LVCreateMemoryStream(entry, sizeof(entry), false, LVOM_READ);
    LVStreamRef decoded(LVZipDecodeStream::Create(data, 0, lString32("a"), 5, 10));
    CHECK(!decoded.isNull());
    lvpos_t reported = 42;
    CHECK(decoded->Seek(8, LVSEEK_SET, &reported) != LVERR_OK && reported == 42);
    CHECK(decoded->Seek(0, LVSEEK_SET, nullptr) == LVERR_OK);
    unsigned char bytes[10];
    lvsize_t count = 0;
    CHECK(decoded->Read(bytes, sizeof(bytes), &count) != LVERR_OK);
    lUInt32 crc = 42;
    CHECK(decoded->getcrc32(crc) != LVERR_OK && crc == 0);
    return 0;
}

static int checkMappedResize(const lString32 &path)
{
    CHECK(LVWriteFileAtomic(path, LVCreateStringStream(lString8("ABCDE"))));
    LVStreamRef stream = LVMapFileStream(path.c_str(), LVOM_APPEND, 0);
    CHECK(!stream.isNull() && stream->SetPos(5) == 5);
    CHECK(stream->GetReadBuffer(std::numeric_limits<lvpos_t>::max(), 2).isNull());
    auto view = stream->GetReadBuffer(0, 5);
    CHECK(!view.isNull() && stream->SetSize(3) != LVERR_OK);
    CHECK(!memcmp(view->getReadOnly(), "ABCDE", 5));
    view.Clear();
    CHECK(stream->SetSize(3) == LVERR_OK && stream->GetPos() == 3);
    view = stream->GetReadBuffer(0, 3);
    CHECK(!view.isNull() && !memcmp(view->getReadOnly(), "ABC", 3));
    view.Clear();
    CHECK(stream->SetSize(0) == LVERR_OK && stream->GetPos() == 0);
    CHECK(stream->SetSize(2) == LVERR_OK && stream->Write("XY", 2, nullptr) == LVERR_OK);
    stream.Clear();
    stream = LVOpenFileStream(path.c_str(), LVOM_READ);
    char bytes[2] = {};
    CHECK(!stream.isNull() && stream->GetSize() == 2);
    CHECK(stream->Read(bytes, sizeof(bytes), nullptr) == LVERR_OK && !memcmp(bytes, "XY", 2));
    return 0;
}

static int checkBufferedAppend(const lString32 &path)
{
    CHECK(LVWriteFileAtomic(path, LVCreateStringStream(lString8("AB"))));
    LVStreamRef file = LVOpenFileStream(path.c_str(), LVOM_APPEND);
    CHECK(!file.isNull());
    LVStreamRef stream = LVCreateBlockWriteStream(file, 8, 3);
    CHECK(!stream.isNull() && stream->SetPos(1) == 1);
    CHECK(stream->Write("C", 1, nullptr) == LVERR_OK);
    const char zeros[3] = {};
    CHECK(stream->Write(zeros, sizeof(zeros), nullptr) == LVERR_OK);
    CHECK(stream->Flush(true) == LVERR_OK && file->GetSize() == 5);
    CHECK(stream->Write("DEFGH", 5, nullptr) == LVERR_OK);
    CHECK(stream->GetSize() == 10 && stream->SetPos(0) == 0);
    const char expected[] = {'A', 'C', 0, 0, 0, 'D', 'E', 'F', 'G', 'H'};
    char bytes[sizeof(expected)] = {};
    lvsize_t count = 0;
    CHECK(stream->Read(bytes, sizeof(bytes), &count) == LVERR_OK);
    CHECK(count == sizeof(bytes) && !memcmp(bytes, expected, sizeof(bytes)));
    stream.Clear();
    file.Clear();
    file = LVOpenFileStream(path.c_str(), LVOM_READ);
    CHECK(!file.isNull() && file->GetSize() == sizeof(expected));
    CHECK(file->Read(bytes, sizeof(bytes), &count) == LVERR_OK);
    CHECK(count == sizeof(bytes) && !memcmp(bytes, expected, sizeof(bytes)));
    return 0;
}

#if defined(__linux__) && defined(_LINUX)
static int checkReleasedMapping(const lString32 &path)
{
    lString8 bytes;
    bytes.append(600 * 1024, 'x');
    memcpy(bytes.modify(), "ABCDE", 5);
    CHECK(LVWriteFileAtomic(path, LVCreateStringStream(bytes)));
    auto *mapped = LVFileMappedStream::CreateFileStream(path, LVOM_READ, 0);
    LVStreamRef stream(mapped);
    CHECK(!stream.isNull() && stream->SetPos(1) == 1);
    lUInt32 crc = 0;
    CHECK(stream->getcrc32(crc) == LVERR_OK && crc == lStr_crc32(0, bytes.c_str(), bytes.length()));
    CHECK(stream->GetPos() == 1);
    auto pinned = stream->GetReadBuffer(1, 4);
    CHECK(!pinned.isNull());
    mapped->releaseReadMapping();
    CHECK(!memcmp(pinned->getReadOnly(), "BCDE", 4));
    pinned.Clear();
    mapped->releaseReadMapping();
    auto copied = stream->GetReadBuffer(1, 4);
    CHECK(!copied.isNull() && !memcmp(copied->getReadOnly(), "BCDE", 4) && stream->GetPos() == 1);
    lUInt32 word;
    CHECK(stream->Read(&word) && word == 0x45444342u && stream->GetPos() == 5);
    CHECK(stream->Seek(-1, LVSEEK_END, nullptr) == LVERR_OK && stream->ReadByte() == 'x');
    CHECK(stream->ReadByte() == -1);
    return 0;
}
#endif

int main(int argc, char **argv) {
    CHECK(argc == 2);
    LVStreamFragment fragment(LVCreateStringStream(lString8("ABCDE")),1,2);
    CHECK(fragment.GetMode() == LVOM_READ);
    char bytes[128] = {}; lvsize_t count = 99;
    CHECK(fragment.Read(bytes,4,&count) == LVERR_OK && count == 2 && !memcmp(bytes,"BC",2));
    CHECK(fragment.Read(bytes,4,&count) == LVERR_OK && count == 0);
    CHECK(fragment.Seek(-1,LVSEEK_END,NULL) == LVERR_OK && fragment.GetPos() == 1);
    CHECK(fragment.Read(bytes,1,&count) == LVERR_OK && bytes[0] == 'C');
    CHECK(fragment.Seek(-3,LVSEEK_END,NULL) != LVERR_OK);
    CHECK(fragment.Seek(1,LVSEEK_END,NULL) != LVERR_OK);
    CHECK(fragment.Seek(std::numeric_limits<lvoffset_t>::min(),LVSEEK_CUR,NULL) != LVERR_OK);
    CHECK(fragment.Seek(0,LVSEEK_SET,NULL) == LVERR_OK && fragment.GetPos() == 0);
    LVStreamFragment empty(LVCreateStringStream(lString8("hidden")),0,0);
    CHECK(empty.Read(bytes,1,&count) == LVERR_OK && count == 0);
    const char *archives[] = {"utf8-stored.zip", "utf8-deflated.zip", "descriptor-stored.zip", "descriptor-deflated.zip", "legacy.zip", "ascii.zip"};
    for (int i = 0; i < 6; ++i) {
        lString32 file = Utf8ToUnicode(argv[1]) + lString32("/") + lString32(archives[i]);
        LVContainerRef arc = LVOpenArchieve(LVOpenFileStream(file.c_str(),LVOM_READ)); CHECK(!arc.isNull());
        lString32 name = i < 2 ? Utf8ToUnicode("Тест/章节-é.xhtml") : i == 4 ? Utf8ToUnicode("Тест.xhtml") : lString32("chapter.xhtml");
        LVStreamRef entry = arc->OpenStream(name.c_str(),LVOM_READ); CHECK(!entry.isNull());
        memset(bytes,0,sizeof(bytes)); count=0;
        CHECK(entry->Read(bytes,sizeof(bytes)-1,&count) == LVERR_OK);
        CHECK(count == 7 && !memcmp(bytes,"payload",7));
    }
    lString32 invalid = Utf8ToUnicode(argv[1]) + lString32("/invalid-utf8.zip");
    CHECK(LVOpenArchieve(LVOpenFileStream(invalid.c_str(),LVOM_READ)).isNull());
    const char *indexedArchives[] = {"indexed.zip", "indexed-local-headers.zip"};
    for (int i = 0; i < 2; ++i) {
        lString32 file = Utf8ToUnicode(argv[1]) + "/" + indexedArchives[i];
        LVContainerRef archive = LVOpenArchieve(LVOpenFileStream(file.c_str(), LVOM_READ));
        CHECK(!archive.isNull() && archive->GetObjectCount() == 154 - i);
        CHECK(entryEquals(archive, U"Тест/章节-é.xhtml", "first"));
        // Scan enough entries to make the following lookups use the index.
        for (int lookup = 0; lookup < 8; ++lookup)
            CHECK(archive->OpenStream(U"missing.xhtml", LVOM_READ).isNull());
        CHECK(entryEquals(archive, U"/Тест/章节-é.xhtml", "first"));
        CHECK(entryEquals(archive, U"Тест/章节-É.xhtml", "case"));
        CHECK(archive->OpenStream(U"//Тест/章节-é.xhtml", LVOM_READ).isNull());
        CHECK(!lStr_cmp(archive->GetObjectInfo(152)->GetName(), U"Тест/章节-é.xhtml"));
    }
    const lString32 emptyBook = Utf8ToUnicode(argv[1]) + "/empty.epub";
    CHECK(LVMapFileStream(emptyBook.c_str(), LVOM_READ, 0).isNull());
    lString32 rewindFile = Utf8ToUnicode(argv[1]) + "/rewind.zip";
    LVStreamRef mapped = LVMapFileStream(rewindFile.c_str(), LVOM_READ, 0);
    CHECK(!mapped.isNull());
    count = 99;
    CHECK(mapped->Read(bytes, 0, &count) == LVERR_OK && count == 0 && mapped->GetPos() == 0);
    LVContainerRef archive = LVOpenArchieve(mapped);
    CHECK(!archive.isNull());
    LVStreamRef chapter = archive->OpenStream(U"chapter.xhtml", LVOM_READ);
    CHECK(!chapter.isNull() && chapter->GetSize() == 50000);
    const auto readMatches = [&](lvpos_t position) {
        unsigned char block[128];
        lvsize_t size = 0;
        if (chapter->Read(block, sizeof(block), &size) != LVERR_OK || size != sizeof(block))
            return false;
        for (lvsize_t i = 0; i < size; ++i) {
            const lvpos_t offset = position + i;
            if (block[i] != (offset * 37 + offset / 251) % 256)
                return false;
        }
        return chapter->GetPos() == position + size;
    };
    CHECK(readMatches(0));
    CHECK(entryEquals(archive, U"other.xhtml", "other member"));
    CHECK(chapter->Seek(-64, LVSEEK_CUR, NULL) == LVERR_OK && readMatches(64));
    CHECK(chapter->Seek(25000, LVSEEK_SET, NULL) == LVERR_OK && readMatches(25000));
    CHECK(chapter->Seek(-80, LVSEEK_CUR, NULL) == LVERR_OK && readMatches(25048));
    CHECK(chapter->Seek(0, LVSEEK_SET, NULL) == LVERR_OK && readMatches(0));
    CHECK(checkIncompleteDeflate() == 0);
    CHECK(checkBufferedAppend(Utf8ToUnicode(argv[1]) + U"/buffered-append.bin") == 0);
    CHECK(checkMappedResize(Utf8ToUnicode(argv[1]) + U"/mapped-resize.bin") == 0);
#if defined(__linux__) && defined(_LINUX)
    CHECK(checkReleasedMapping(Utf8ToUnicode(argv[1]) + U"/released-mapping.bin") == 0);
#endif
    puts("PASS: fragment bounds, ZIP entries and seeks, incomplete DEFLATE, buffered append, mapped resize");
}
