#ifndef CR3_DICTIONARY_DOWNLOAD_H
#define CR3_DICTIONARY_DOWNLOAD_H
class CRMenu;
namespace cr3dict { struct Entry; }
namespace dictview { struct DictionaryPreference; }
const cr3dict::Entry *pbSuggestedDictionaryDownload(const dictview::DictionaryPreference &preference);
const char *pbDictionaryDownloadLabel(const cr3dict::Entry &entry);
bool pbDictionaryDownloadInstalled(const cr3dict::Entry &entry);
void pbOfferDictionaryDownload(const cr3dict::Entry &entry);
CRMenu *pbCreateDictionaryDownloadsMenu(CRMenu *parent, int id);
void pbCancelDictionaryDownload(bool includeConnecting = true);
bool pbDictionaryDownloadBusy();
#endif
