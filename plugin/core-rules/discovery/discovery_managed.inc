// Included after the Core Rules player-persistence implementation. Use the
// existing catalog and its verified current-revision and file-identity checks.
#include "discovery_managed.h"
#include <bcrypt.h>

namespace pd2::persistence {
D2RL_PLUGIN_EXPORT auto Pd2rXResolveCompendiumManagedScopeV1(
    const wchar_t* profile,const char* name,const uint8_t* save,uint32_t saveSize,
    grail::ManagedScopeIdentity* output,uint32_t outputSize) noexcept -> grail::ManagedScopeResult {
    using Result=grail::ManagedScopeResult;
    if(!profile || !name || !save || saveSize<=0x14 || saveSize>4*1024*1024 ||
       !output || outputSize!=sizeof(*output)) return Result::Refused;
    *output={};
    try {
        std::error_code error;
        if(g_saveDir.empty() || !std::filesystem::equivalent(g_saveDir,profile,error) || error)
            return Result::Refused;
        std::array<uint8_t,32> digest{};
        if(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,const_cast<PUCHAR>(save),saveSize,
                      digest.data(),static_cast<ULONG>(digest.size()))!=0) return Result::Refused;
        HomeIdentity identity{};
        ProgressMode mode=ProgressMode::Unknown;
        if(!ResolveHomeIdentity(name,&digest,identity,nullptr,&mode)) return Result::Refused;
        if(!identity.account[0]) return Result::Unmanaged;
        if(mode==ProgressMode::Unknown || mode!=ModeFromSave({save,saveSize})) return Result::Refused;
        std::memcpy(output->profile,identity.account,sizeof output->profile);
        std::memcpy(output->character,identity.key,sizeof output->character);
        return Result::Verified;
    } catch(...) {
        return Result::Refused;
    }
}
}
