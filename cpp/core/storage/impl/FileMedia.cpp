#include "TVPPlatform.h"
#include "tjsCommHead.h"

#include <functional>
#include <mutex>
#include <string>
#include <unordered_map>
#include <sys/stat.h>

#if defined(TVP_PLATFORM_WINDOWS)
#include <filesystem>
#include <system_error>
#else
#include <dirent.h>
#endif

#include "IFileBackend.h"
#include "MsgIntf.h"
#include "Platform.h"
#include "StorageImpl.h"
#include "SysInitIntf.h"

#if defined(TVP_PLATFORM_WINDOWS)
#include <io.h>
#endif

//---------------------------------------------------------------------------
// tTVPFileMedia
//---------------------------------------------------------------------------
class tTVPFileMedia : public iTVPStorageMedia {
    tjs_uint RefCount;

public:
    tTVPFileMedia() { RefCount = 1; }

    ~tTVPFileMedia() override {}

    void AddRef() override { RefCount++; }

    void Release() override {
        if(RefCount == 1)
            delete this;
        else
            RefCount--;
    }

    void GetName(ttstr &name) override { name = TJS_W("file"); }

    void NormalizeDomainName(ttstr &name) override;

    void NormalizePathName(ttstr &name) override;

    bool CheckExistentStorage(const ttstr &name) override;

    tTJSBinaryStream *Open(const ttstr &name, tjs_uint32 flags) override;

    void GetListAt(const ttstr &name, iTVPStorageLister *lister) override;

    void GetLocallyAccessibleName(ttstr &name) override;

    void GetLocalName(ttstr &name);
};

//---------------------------------------------------------------------------
void tTVPFileMedia::NormalizeDomainName(ttstr &name) {
    // normalize domain name
    // make all characters small
    tjs_char *p = name.Independ();
    while(*p) {
        if(*p >= TJS_W('A') && *p <= TJS_W('Z'))
            *p += TJS_W('a') - TJS_W('A');
        p++;
    }
}

//---------------------------------------------------------------------------
void tTVPFileMedia::NormalizePathName(ttstr &name) {
    // normalize path name
    // make all characters small
    tjs_char *p = name.Independ();
    while(*p) {
        if(*p >= TJS_W('A') && *p <= TJS_W('Z'))
            *p += TJS_W('a') - TJS_W('A');
        p++;
    }
}

//---------------------------------------------------------------------------
bool tTVPFileMedia::CheckExistentStorage(const ttstr &name) {
    if(name.IsEmpty())
        return false;

    if(!TVPGetFileBackend())
        TVPInitFileBackend();

    IFileBackend *backend = TVPGetFileBackend();
    // 与 Open 一致：优先 IFileBackend
    if(backend && backend->Exists(name))
        return true;

    ttstr localName(name);
    GetLocalName(localName);

    if(backend && backend->Exists(localName))
        return true;

    return TVPCheckExistentLocalPath(localName);
}

//---------------------------------------------------------------------------
tTJSBinaryStream *tTVPFileMedia::Open(const ttstr &name, tjs_uint32 flags) {
    // open storage named "name".
    // currently only local/network(by OS) storage systems are
    // supported.
    if(name.IsEmpty())
        TVPThrowExceptionMessage(TVPCannotOpenStorage, TJS_W("\"\""));

    ttstr origname = name;
    ttstr _name(name);
    GetLocalName(_name);

    if(!TVPGetFileBackend())
        TVPInitFileBackend();

    if(auto stream = TVPGetFileBackend()->Open(origname, _name, flags))
        return stream.release();

    TVPThrowExceptionMessage(TVPCannotOpenStorage, origname);
    return nullptr;
}

//---------------------------------------------------------------------------
#if defined(TVP_PLATFORM_WINDOWS)
// The ANSI dirent shim the build ships converts paths and entry names through
// the C locale, so every non-ASCII character becomes '?' unless a UTF-8 locale
// is installed. Character material in Japanese games lives in folders such as
// "８－秀明", and the auto path table is built by listing those folders, so go
// through the wide API instead.
struct tTVPLocalDirEntry {
    std::string Name; // UTF-8
    unsigned short Mode;
    tjs_uint64 Size;
};

static std::vector<tTVPLocalDirEntry>
TVPListLocalDirEntries(const std::string &utf8folder) {
    std::vector<tTVPLocalDirEntry> entries;
    std::error_code ec;
    const auto folder = std::filesystem::u8path(utf8folder);
    for(const auto &entry : std::filesystem::directory_iterator(folder, ec)) {
        const auto status = entry.status();
        if(!std::filesystem::exists(status))
            continue;
        tTVPLocalDirEntry item;
        item.Name = entry.path().filename().u8string();
        item.Mode = std::filesystem::is_directory(status) ? S_IFDIR
            : std::filesystem::is_regular_file(status)    ? S_IFREG
                                                          : 0;
        item.Size =
            std::filesystem::is_regular_file(status) ? entry.file_size(ec) : 0;
        entries.push_back(std::move(item));
    }
    return entries;
}
#endif

//---------------------------------------------------------------------------
void TVPGetLocalFileListAt(
    const ttstr &name,
    const std::function<void(const ttstr &, tTVPLocalFileInfo *)> &cb) {
    std::string folder(name.AsU8String());
#if defined(TVP_PLATFORM_WINDOWS)
    for(auto &entry : TVPListLocalDirEntries(folder)) {
        if(entry.Name.size() <= 2 && (entry.Name == "." || entry.Name == ".."))
            continue;
        if(!(entry.Mode & S_IFREG))
            continue;
        std::string lowered(entry.Name);
        for(char &ch : lowered) {
            if(ch >= 'A' && ch <= 'Z')
                ch += 'a' - 'A';
        }
        tTVPLocalFileInfo info{};
        info.NativeName = entry.Name.c_str();
        info.Mode = entry.Mode;
        info.Size = entry.Size;
        cb(ttstr(lowered.c_str()), &info);
    }
#else
    DIR *dirp;
    dirent *direntp;
    tTVP_stat stat_buf;
    if((dirp = opendir(folder.c_str()))) {
        while((direntp = readdir(dirp)) != nullptr) {
            std::string fullpath = folder + "/" + direntp->d_name;
            if(!TVP_stat(fullpath.c_str(), stat_buf))
                continue;
            ttstr file(direntp->d_name);
            if(file.length() <= 2) {
                if(file == TJS_W(".") || file == TJS_W(".."))
                    continue;
            }
            tjs_char *p = file.Independ();
            while(*p) {
                // make all characters small
                if(*p >= TJS_W('A') && *p <= TJS_W('Z'))
                    *p += TJS_W('a') - TJS_W('A');
                p++;
            }
            tTVPLocalFileInfo info;
            info.NativeName = direntp->d_name;
            info.Mode = stat_buf.st_mode;
            info.Size = stat_buf.st_size;
            info.AccessTime = stat_buf.st_atime;
            info.ModifyTime = stat_buf.st_mtime;
            info.CreationTime = stat_buf.st_ctime;
            cb(file, &info);
        }
        closedir(dirp);
    }
#endif
}

//---------------------------------------------------------------------------
void tTVPFileMedia::GetListAt(const ttstr &_name, iTVPStorageLister *lister) {
    ttstr name(_name);
    GetLocalName(name);
    TVPGetLocalFileListAt(name,
                          [lister](const ttstr &name, tTVPLocalFileInfo *s) {
                              if(s->Mode & (S_IFREG)) {
                                  lister->Add(name);
                              }
                          });
}
static int _utf8_strcasecmp(const char *a, const char *b) {
    for(; *a && *b; ++a, ++b) {
        int ca = *a, cb = *b;
        if('A' <= ca && ca <= 'Z')
            ca += 'a' - 'A';
        if('A' <= cb && cb <= 'Z')
            cb += 'a' - 'A';
        int ret = ca - cb;
        if(ret)
            return ret;
    }
    return *a - *b;
}

#if !defined(TVP_PLATFORM_WINDOWS)
// Finds 'name' in 'directory' (which ends with '/') ignoring ASCII case and
// replaces it by the real entry name. Storage names are resolved for every
// existence check, so listing each folder on the way would dominate them,
// above all on Android shared storage.
static bool TVPMatchDirectoryEntry(const std::string &directory,
                                   std::string &name, bool isFolder) {
    static std::mutex mutex;
    static std::unordered_map<std::string, std::string> folders;
    static std::unordered_map<std::string, bool> ignoresCase;
    std::lock_guard<std::mutex> lock(mutex);

    struct stat st{}, other{};
    const std::string path = directory + name;
    if(isFolder) {
        const auto known = folders.find(path);
        if(known != folders.end()) {
            if(!stat((directory + known->second).c_str(), &st) &&
               S_ISDIR(st.st_mode)) {
                name = known->second;
                return true;
            }
            folders.erase(known);
        }
    } else {
        if(!stat(path.c_str(), &st))
            return true;
        // On a file system that ignores case the lookup above was final.
        auto known = ignoresCase.find(directory);
        if(known == ignoresCase.end()) {
            std::string swapped = directory;
            for(auto it = swapped.rbegin(); it != swapped.rend(); ++it)
                if((*it >= 'a' && *it <= 'z') || (*it >= 'A' && *it <= 'Z')) {
                    *it ^= 0x20;
                    break;
                }
            const bool ignores = swapped != directory &&
                !stat(directory.c_str(), &st) &&
                !stat(swapped.c_str(), &other) && st.st_ino == other.st_ino &&
                st.st_dev == other.st_dev;
            if(stat(directory.c_str(), &st))
                return false; // no such folder; do not remember that
            known = ignoresCase.emplace(directory, ignores).first;
        }
        if(known->second)
            return false;
    }

    DIR *dirp = opendir(directory.c_str());
    if(!dirp) // may be traversable without being listable
        return isFolder && !stat(path.c_str(), &st) && S_ISDIR(st.st_mode);
    bool found = false;
    while(const dirent *entry = readdir(dirp)) {
        if(!_utf8_strcasecmp(name.c_str(), entry->d_name)) {
            name = entry->d_name;
            found = true;
            break;
        }
    }
    closedir(dirp);
    if(found && isFolder)
        folders[path] = name;
    return found;
}
#endif

#if defined(TVP_PLATFORM_IOS)
const std::vector<std::string> &TVPGetApplicationHomeDirectory();
const std::vector<ttstr> &_getPrefixPath() {
    static std::vector<ttstr> ret;
    if(ret.empty()) {
        for(const std::string &path : TVPGetApplicationHomeDirectory()) {
            ret.emplace_back(path);
        }
    }
    return ret;
}
const std::vector<std::string> &_getHomeDir() {
    static std::vector<std::string> ret;
    if(ret.empty()) {
        for(const std::string &path : TVPGetApplicationHomeDirectory()) {
            ret.emplace_back(path + "/");
        }
    }
    return ret;
}
#endif

//---------------------------------------------------------------------------
void tTVPFileMedia::GetLocallyAccessibleName(ttstr &name) {
    ttstr newname;

    const tjs_char *ptr = name.c_str();

#if defined(TVP_PLATFORM_WINDOWS)
    if(TJS_strncmp(ptr, TJS_W("./"), 2)) {
        // differs from "./",
        // this may be a UNC file name.
        // UNC first two chars must be "\\\\" ?
        // AFAIK 32-bit version of Windows assumes that '/' can be
        // used as a path delimiter. Can UNC "\\\\" be replaced by
        // "//" though ?

        newname = ttstr(TJS_W("\\\\")) + ptr;
    } else {
        ptr += 2; // skip "./"
        if(!*ptr) {
            newname = TJS_W("");
        } else {
            tjs_char dch = *ptr;
            if(*ptr < TJS_W('a') || *ptr > TJS_W('z')) {
                newname = TJS_W("");
            } else {
                ptr++;
                if(*ptr != TJS_W('/')) {
                    newname = TJS_W("");
                } else {
                    newname = ttstr(dch) + TJS_W(":") + ptr;
                }
            }
        }
    }

    // change path delimiter to '\\'
    // tjs_char *pp = newname.Independ();
    // while(*pp) {
    //     if(*pp == TJS_W('/'))
    //         *pp = TJS_W('\\');
    //     pp++;
    // }
#else // posix
    if(!TJS_strncmp(ptr, TJS_W("./"), 2)) {
        ptr += 2; // skip "./"
        newname.Clear();
    }
#if defined(TVP_PLATFORM_IOS)
    {
        std::string prefix = "/";
        prefix += tTJSNarrowStringHolder(ptr).Buf;
        static const std::vector<ttstr> &prefixPath = _getPrefixPath();
        static const std::vector<std::string> &homeDir = _getHomeDir();
        for(int i = 0; i < prefixPath.size(); ++i) {
            const std::string &dir = homeDir[i];
            if(prefix.length() < dir.length())
                continue;
            std::string actualPrefix = prefix.substr(0, dir.length());
            if(!_utf8_strcasecmp(actualPrefix.c_str(), dir.c_str())) {
                newname = prefixPath[i];
                ptr += prefixPath[i].length();
                while(*ptr && *ptr == TJS_W('/'))
                    ++ptr;
                break;
            }
        }
    }
#endif
    while(*ptr) {
        const tjs_char *ptr_end = ptr;
        while(*ptr_end && *ptr_end != TJS_W('/'))
            ++ptr_end;
        if(ptr_end == ptr)
            break;
        const tjs_char *ptr_cur = ptr;
        ttstr component(ptr, ptr_end - ptr);
        while(*ptr_end && *ptr_end == TJS_W('/'))
            ++ptr_end;
        ptr = ptr_end;

        newname += "/";
        std::string entry = component.AsU8String();
        if(TVPMatchDirectoryEntry(newname.AsU8String(), entry, *ptr != 0)) {
            newname += entry.c_str();
            continue;
        }
#if defined(TVP_PLATFORM_ANDROID)
        // Android permits traversal of /data and /data/user without listing
        // them. Resume case matching once we reach the app-private directory.
        (void)ptr_cur;
        newname += component;
#else
        newname += ptr_cur;
        break;
#endif
    }

#endif
    name = newname;
}

//---------------------------------------------------------------------------
void tTVPFileMedia::GetLocalName(ttstr &name) {
    ttstr tmp = name;
    GetLocallyAccessibleName(tmp);
    if(tmp.IsEmpty())
        TVPThrowExceptionMessage(TVPCannotGetLocalName, name);
    name = tmp;
}
//---------------------------------------------------------------------------

//---------------------------------------------------------------------------
bool TVPCheckExistentLocalPath(const ttstr &name) {
    if(name.IsEmpty())
        return false;
    tTVP_stat s{};
    if(!TVP_stat(name.c_str(), s))
        return false;
    return (s.st_mode & S_IFREG) || (s.st_mode & S_IFDIR);
}

//---------------------------------------------------------------------------
iTVPStorageMedia *TVPCreateFileMedia() { return new tTVPFileMedia; }
