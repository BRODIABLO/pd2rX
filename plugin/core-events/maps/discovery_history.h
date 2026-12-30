#pragma once

#include "catalogue_identity.h"
#include "discovery_storage.h"
#include "discovery_managed.h"
#include <charconv>
#include <cstring>
#include <filesystem>
#include <cstdio>
#include <memory>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#pragma comment(lib,"ole32.lib")
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace grail {
namespace fs=std::filesystem;

struct CharacterScope {
    std::string name;
    std::string instance;
    bool hardcore;
};

inline std::string characterName(const char* data) {
    if(!data) return {};
    std::string name;
    for(size_t i=0;i<16;++i) {
        char c=data[i];
        if(c=='\0') break;
        if(c>='A' && c<='Z') c=static_cast<char>(c-'A'+'a');
        if(!((c>='a' && c<='z') || c=='_' || c=='-')) return {};
        name+=c;
    }
    if(name.size()<2 || name.size()>15 ||
       name=="con" || name=="prn" || name=="aux" || name=="nul") return {};
    return name;
}

inline bool managedUuid(std::string_view value) noexcept {
    if(value.size()!=36) return false;
    for(size_t pos=0;pos<value.size();++pos) {
        const char c=value[pos];
        if(pos==8 || pos==13 || pos==18 || pos==23) {
            if(c!='-') return false;
        } else if(!((c>='0' && c<='9') || (c>='a' && c<='f'))) {
            return false;
        }
    }
    return true;
}

inline std::optional<CharacterScope> readCharacterScope(const fs::path& profile,const std::string& name,
                                                         ResolveManagedScope resolve=nullptr) {

    if(name.empty()) return {};
    // D2R modern save header, documented in the d2rAI-toolkit knowledge base (saves.md).
    // Read both the header and file identity through one handle so replacing the
    // path between those reads cannot associate a name with a different save.
    const auto path=profile/(name+".d2s");
    const HANDLE raw=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                                 nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(raw==INVALID_HANDLE_VALUE) return {};
    const std::unique_ptr<void,decltype(&CloseHandle)> save(raw,CloseHandle);
    FILE_BASIC_INFO info{};
    if(!GetFileInformationByHandleEx(save.get(),FileBasicInfo,&info,sizeof info) ||
       (info.FileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))) return {};
    LARGE_INTEGER size{};
    if(!GetFileSizeEx(save.get(),&size) || size.QuadPart<0x12b+16 || size.QuadPart>4*1024*1024) return {};
    std::vector<uint8_t> bytes(static_cast<size_t>(size.QuadPart));
    DWORD read{};
    if(!ReadFile(save.get(),bytes.data(),static_cast<DWORD>(bytes.size()),&read,nullptr) ||
       read!=bytes.size()) return {};
    const auto read32=[&](size_t at) {
        return uint32_t(bytes[at]) | (uint32_t(bytes[at+1])<<8)
             | (uint32_t(bytes[at+2])<<16) | (uint32_t(bytes[at+3])<<24);
    };
    const bool extended=bytes[6]=='R' && bytes[7]=='D';
    const bool retail=read32(4)==0x69;
    if(read32(0)!=0xaa55aa55u || (!extended && !retail) ||
       name!=characterName(reinterpret_cast<const char*>(bytes.data()+0x12b))) return {};
    const auto created=read32(0x1c);
    const bool hardcore=(read32(0x14)&4)!=0;
    if(resolve) {
        ManagedScopeIdentity identity{};
        const auto result=resolve(profile.c_str(),name.c_str(),bytes.data(),read,&identity,sizeof identity);
        if(result==ManagedScopeResult::Verified) {
            const std::string_view owner(identity.profile,36), character(identity.character,36);
            if(!managedUuid(owner) || !managedUuid(character)) return {};
            return CharacterScope{name,"managed-"+std::string(owner)+"-"+std::string(character),hardcore};
        }
        if(result!=ManagedScopeResult::Unmanaged) return {};
    } else {
        // With no resolver, a present catalog could contain a conflicting
        // enrollment. Never grant filesystem-scope credit in that case.
        std::error_code error;
        if(fs::exists(profile/"pd2r-player.sqlite3",error) || error) return {};
    }
    if(created) return CharacterScope{name,std::to_string(created),hardcore};

    // Some valid saves have no native creation time. Use the Windows file
    // instance in that case, as Core Rules does for unmanaged characters.
    // A new file instance or a different native class gets a different key.
    FILE_ID_INFO id{};
    if(info.CreationTime.QuadPart<=0 || !GetFileInformationByHandleEx(save.get(),FileIdInfo,&id,sizeof id) ||
       std::all_of(std::begin(id.FileId.Identifier),std::end(id.FileId.Identifier),[](uint8_t byte) { return byte==0; }))
        return {};
    char key[88]{};
    int offset=std::snprintf(key,sizeof key,"file-c%02x-%016llx-%016llx-",
                             static_cast<unsigned>(bytes[0x18]),
                             static_cast<unsigned long long>(id.VolumeSerialNumber),
                             static_cast<unsigned long long>(info.CreationTime.QuadPart));
    for(const auto byte:id.FileId.Identifier) {
        std::snprintf(key+offset,3,"%02x",static_cast<unsigned>(byte));
        offset+=2;
    }
    return CharacterScope{name,key,hardcore};
}

// Every Softcore character of a save profile shares one record of discoveries, and every Hardcore character another.
inline fs::path sharedHistoryDirectory(const fs::path& profile,bool hardcore) {
    return profile/"pd2rx-compendium"/"season14-history-v2"/(hardcore?"hc":"sc");
}

inline fs::path characterHistories(const fs::path& profile,bool hardcore) {
    return profile/"pd2rx-compendium"/"season14-history-v1"/(hardcore?"hc":"sc");
}

// One character's own directory. It holds the character's multiplayer delivery identity and outbox, and the
// discoveries saved while each character had a separate record.
inline fs::path characterDirectory(const fs::path& profile,const CharacterScope& scope) {
    return characterHistories(profile,scope.hardcore)
          /(scope.instance.starts_with("managed-")?scope.instance:scope.name+"-"+scope.instance);
}

inline constexpr int historyIdentity(int type,int record) noexcept {
    if(record<0 || record>=recordLimit) return -1;
    return type==2 ? record : catalogue_identity::discoveryKey(type,record);
}

inline bool absent(const std::error_code& error) noexcept {
    return error==std::errc::no_such_file_or_directory;
}

template<class Visit>
bool forEachMarker(const fs::path& root,Visit visit) {
    for(int type=0;type<3;++type) {
        std::error_code error;
        fs::directory_iterator entry(root/std::to_string(type),error),end;
        if(absent(error)) continue;
        for(; !error && entry!=end; entry.increment(error)) {
            const auto status=entry->symlink_status(error);
            if(error) break;
            if(!fs::is_directory(status)) continue;
            const auto text=entry->path().filename().string();
            int record=-1;
            const auto [ptr,parse]=std::from_chars(text.data(),text.data()+text.size(),record);
            if(parse!=std::errc{} || ptr!=text.data()+text.size() || text!=std::to_string(record)) continue;
            const int key=historyIdentity(type,record);
            if(key>=0 && !visit(type,key)) return false;
        }
        if(error) return false;
    }
    return true;
}

inline std::optional<DiscoverySnapshot> readHistory(const fs::path& directory) {
    DiscoverySnapshot rows{};
    if(!forEachMarker(directory,[&](int type,int key) {
        rows[type].insert(key);
        return true;
    })) return {};
    return rows;
}

// The record for the character in play. "Not loaded" (no character, or a read that failed) is not "nothing recorded"
// (BRODIABLO/Diablo#1876).
struct HistoryRecord {
    DiscoverySnapshot rows{};
    bool loaded{};
    void clear() noexcept { rows={}; loaded=false; }
    bool load(const fs::path& directory) {
        clear();
        if(const auto read=readHistory(directory)) {
            rows=*read;
            loaded=true;
        }
        return loaded;
    }
    // False leaves `output` as it is.
    bool copyTo(DiscoverySnapshot& output) const noexcept {
        if(loaded) output=rows;
        return loaded;
    }
};

enum class WriteResult { Saved, Duplicate, Failed };
enum class WritePoint { BeforeParents, AfterParents, AfterMarker };

// The canonical empty directory is the commit. Parent scaffolding records
// nothing and there is no partial marker file to load after an interrupted write.
template<class Observe>
WriteResult writeMarker(const fs::path& root,int type,int key,Observe observe) {
    if(root.empty() || historyIdentity(type,key)!=key || key<0) return WriteResult::Failed;
    const auto parent=root/std::to_string(type);
    std::error_code error;
    observe(WritePoint::BeforeParents);
    fs::create_directories(parent,error);
    if(error) return WriteResult::Failed;
    observe(WritePoint::AfterParents);
    const auto marker=parent/std::to_string(key);
    if(fs::create_directory(marker,error)) {
        observe(WritePoint::AfterMarker);
        return WriteResult::Saved;
    }
    if(!error && fs::is_directory(fs::symlink_status(marker,error)) && !error) return WriteResult::Duplicate;
    return WriteResult::Failed;
}

inline WriteResult writeMarker(const fs::path& root,int type,int key) {
    return writeMarker(root,type,key,[](WritePoint) {});
}

// Copies the discoveries of every character's own record into the shared one, and leaves the originals in place. It
// runs on each load, so an interrupted copy finishes next time. False: some of them could not be copied.
inline bool mergeCharacterHistories(const fs::path& profile,bool hardcore) {
    const auto shared=sharedHistoryDirectory(profile,hardcore);
    auto known=readHistory(shared);
    if(!known) return false;
    bool complete=true;
    std::error_code error;
    fs::directory_iterator entry(characterHistories(profile,hardcore),error),end;
    if(absent(error)) return true;
    for(; !error && entry!=end; entry.increment(error)) {
        std::error_code unreadable;
        if(!fs::is_directory(entry->symlink_status(unreadable))) {
            complete=complete && !unreadable;
            continue;
        }
        const bool copied=forEachMarker(entry->path(),[&](int type,int key) {
            if((*known)[type].contains(key)) return true;
            if(writeMarker(shared,type,key)==WriteResult::Failed) return false;
            (*known)[type].insert(key);
            return true;
        });
        complete=complete && copied;
    }
    return complete && !error;
}

// The transport identity belongs to the verified character scope, so
// reconnecting from a fresh process can still prove which save was approved.
inline uint64_t deliveryToken(const fs::path& scope) {
    if(scope.empty()) return 0;
    const auto path=scope/"delivery-token-v1";
    const auto readToken=[&]() -> uint64_t {
        const HANDLE file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                                      FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if(file==INVALID_HANDLE_VALUE) return 0;
        const std::unique_ptr<void,decltype(&CloseHandle)> handle(file,CloseHandle);
        FILE_ATTRIBUTE_TAG_INFO info{};
        LARGE_INTEGER size{};
        uint64_t token{};
        DWORD count{};
        return GetFileInformationByHandleEx(file,FileAttributeTagInfo,&info,sizeof info) &&
               !(info.FileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) &&
               GetFileSizeEx(file,&size) && size.QuadPart==sizeof token &&
               ReadFile(file,&token,sizeof token,&count,nullptr) && count==sizeof token ? token : 0;
    };
    if(const auto token=readToken()) return token;
    std::error_code error;
    fs::create_directories(scope,error);
    if(error) return 0;
    GUID random{};
    uint64_t token{};
    if(FAILED(CoCreateGuid(&random))) return 0;
    std::memcpy(&token,&random,sizeof token);
    if(!token) return 0;
    const auto temporary=scope/("delivery-token-"+std::to_string(token)+".tmp");
    const HANDLE file=CreateFileW(temporary.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,
                                  FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE) return 0;
    DWORD count{};
    const bool written=WriteFile(file,&token,sizeof token,&count,nullptr) &&
                       count==sizeof token && FlushFileBuffers(file);
    CloseHandle(file);
    if(written && MoveFileExW(temporary.c_str(),path.c_str(),MOVEFILE_WRITE_THROUGH)) return token;
    DeleteFileW(temporary.c_str());
    return readToken(); // A concurrent initial join may have published its token first.
}

inline fs::path outboxRecipient(const fs::path& scope,uint64_t token) {
    char key[17]{};
    std::snprintf(key,sizeof key,"%016llx",static_cast<unsigned long long>(token));
    return scope/"delivery-outbox-v1"/key;
}

template<class Visit>
bool forEachPendingDelivery(const fs::path& scope,Visit visit) {
    std::error_code error;
    fs::directory_iterator entry(scope/"delivery-outbox-v1",error),end;
    if(absent(error)) return true;
    for(; !error && entry!=end; entry.increment(error)) {
        const auto status=entry->symlink_status(error);
        if(error) break;
        if(!fs::is_directory(status)) continue;
        const auto key=entry->path().filename().string();
        uint64_t token{};
        const auto [ptr,parse]=std::from_chars(key.data(),key.data()+key.size(),token,16);
        if(key.size()!=16 || parse!=std::errc{} || ptr!=key.data()+key.size() || !token) continue;
        if(!forEachMarker(entry->path(),[&](int type,int record) { return visit(token,type,record); })) return false;
    }
    return !error;
}

inline bool retireDelivery(const fs::path& scope,uint64_t token,int type,int record) {
    const auto path=outboxRecipient(scope,token)/std::to_string(type)/std::to_string(record);
    std::error_code error;
    // A second host approval for this same canonical identity can share the
    // marker. The first acknowledgement already established the guest save.
    const auto status=fs::symlink_status(path,error);
    if(absent(error)) return true;
    if(error || !fs::is_directory(status)) return false;
    fs::remove(path,error);
    return !error || absent(error);
}

// The old trial wrote mod-wide markers without a character or game mode.
// Keep converted identities there as an unattributed archive. The loader
// only reads a scoped history for credit, and leaves the old tree intact.
inline std::optional<DiscoverySnapshot> convertLegacy(const fs::path& original,const fs::path& archive) {
    DiscoverySnapshot rows{};
    if(!forEachMarker(original,[&](int type,int key) {
        if(writeMarker(archive,type,key)==WriteResult::Failed) return false;
        rows[type].insert(key);
        return true;
    })) return {};
    return rows;
}
}
