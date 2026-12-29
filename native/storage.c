/* The retail cache, 8 KiB battery image, manual snapshots and suspend
 * snapshots have independent lifetimes. All data lives outside the program. */
#include "storage.h"
#include "hd.h"
#include "platform/platform.h"
#include "data/assets.h"
#include "include/constants.h"
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

static int folder = -1, gate = -1;
static bool loaded, save_error, automatic;
static uint8_t sram[EB_SRAM_SIZE];

bool eb_set_folder(const char *path) {
    if (folder>=0 || !path || !*path || strlen(path)>=PATH_MAX) return false;
    char tmp[PATH_MAX];
    strcpy(tmp,path);
    for (char *c=tmp+1; *c; c++) {
        if (*c!='/') continue;
        *c=0;
        if (mkdir(tmp,0700)<0 && errno!=EEXIST) return false;
        *c='/';
    }
    if (mkdir(tmp,0700)<0 && errno!=EEXIST) return false;
    folder = open(tmp,O_RDONLY|O_DIRECTORY|O_CLOEXEC);
    if (folder<0) return false;
    gate = openat(folder,"session.lock",O_CREAT|O_CLOEXEC|O_NOFOLLOW|O_RDWR,0600);
    if (gate<0 || flock(gate,LOCK_EX|LOCK_NB)<0) {
        if (gate>=0) close(gate);
        close(folder);
        folder=gate=-1;
        return false;
    }
    return true;
}

static bool regular(int fd, size_t *length) {
    struct stat st;
    if (fd<0 || fstat(fd,&st)<0 || !S_ISREG(st.st_mode)) return false;
    *length=(size_t)st.st_size;
    return true;
}

static bool read_all(int fd, uint8_t *bytes, size_t len) {
    size_t actual;
    if (!regular(fd,&actual) || actual!=len) return false;
    while (len) {
        ssize_t n=read(fd,bytes,len);
        if (n<0 && errno==EINTR) continue;
        if (n<=0) return false;
        bytes+=n;
        len-=(size_t)n;
    }
    return true;
}

static bool replace_source(const char *name, const uint8_t *bytes, size_t len, int source) {
    char tmp[96];
    if (snprintf(tmp,sizeof tmp,".%s.tmp",name)>=(int)sizeof tmp) return false;
    /* The directory lock excludes other instances, including during recovery
     * from a stale temp file after a crash. Never follow symlinks. */
    unlinkat(folder,tmp,0);
    int fd=openat(folder,tmp,O_WRONLY|O_CLOEXEC|O_CREAT|O_EXCL|O_NOFOLLOW,0600);
    if (fd<0) return false;
    uint8_t block[32768];
    size_t offset=0;
    while (offset<len) {
        size_t chunk=len-offset;
        const uint8_t *p;
        if (source>=0) {
            if (chunk>sizeof block) chunk=sizeof block;
            ssize_t nr=pread(source,block,chunk,(off_t)offset);
            if (nr<0 && errno==EINTR) continue;
            if (nr<=0) break;
            chunk=(size_t)nr;
            p=block;
        } else p=bytes+offset;
        ssize_t n=write(fd,p,chunk);
        if (n<0 && errno==EINTR) continue;
        if (n<=0) break;
        offset+=(size_t)n;
    }
    bool ok=offset==len && fsync(fd)==0;
    if (close(fd)<0) ok=false;
    if (!ok || renameat(folder,tmp,folder,name)<0) {
        unlinkat(folder,tmp,0);
        return false;
    }
    return fsync(folder)==0;
}

static bool replace_file(const char *name,const uint8_t *bytes,size_t len) {
    return replace_source(name,bytes,len,-1);
}

EbResult eb_cache(void) {
    if (loaded) return EB_OK;
    int fd=openat(folder,EB_CACHE,O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
    if (fd<0) return errno==ENOENT ? EB_NO_CACHE : EB_CANNOT_OPEN;
    bool ok=read_all(fd,eb_data,PACK_BYTES);
    close(fd);
    if (!ok) return EB_BAD_CACHE;
    char hash[65];
    eb_hash(eb_data,PACK_BYTES,hash);
    loaded=!strcmp(hash,PACK_SHA);
    return loaded ? EB_OK : EB_BAD_CACHE;
}

EbResult eb_import_memory(const uint8_t *bytes, size_t len) {
    uint8_t *candidate=malloc(PACK_BYTES);
    if (!candidate) return EB_NO_MEMORY;
    EbResult result=eb_convert(bytes,len,candidate);
    if (result==EB_OK) {
        if (replace_file(EB_CACHE,candidate,PACK_BYTES)) {
            memcpy(eb_data,candidate,PACK_BYTES);
            loaded=true;
        } else result=EB_CANNOT_WRITE;
    }
    free(candidate);
    return result;
}

EbResult eb_import_path(const char *path) {
    int fd=open(path,O_RDONLY|O_NONBLOCK|O_CLOEXEC);
    if (fd<0) return EB_CANNOT_OPEN;
    size_t len;
    EbResult result=EB_INVALID_SIZE;
    if (regular(fd,&len) && (len==ROM_BYTES || len==ROM_BYTES+512)) {
        uint8_t *buf=malloc(len);
        if (!buf) result=EB_NO_MEMORY;
        else if (read_all(fd,buf,len)) result=eb_import_memory(buf,len);
        else result=EB_CANNOT_OPEN;
        free(buf);
    }
    close(fd);
    return result;
}

static unsigned little(const uint8_t *p) { return p[0] | (unsigned)p[1]<<8; }

/* Import only complete, checksummed retail SRAM. Both redundant copies must
 * be internally valid. They may legitimately differ after a power failure. */
bool eb_validate_sram(const uint8_t *bytes) {
    if (!loaded || little(bytes+8190)!=SRAM_VERSION) return false;
    const uint8_t *sig=ASSET_DATA(ASSET_DATA_SRAM_SIGNATURE_BIN);
    size_t len=ASSET_SIZE(ASSET_DATA_SRAM_SIGNATURE_BIN);
    for (int block=0;block<6;block++) {
        const uint8_t *p=bytes+block*1280;
        if (memcmp(p,sig,len)) return false;
        uint16_t sum=0, x=0;
        for (int i=32;i<1280;i+=2) {
            sum=(uint16_t)(sum+p[i]+p[i+1]);
            x^=(uint16_t)little(p+i);
        }
        if (sum!=little(p+28) || x!=little(p+30)) return false;
    }
    return true;
}

bool eb_install_sram(const uint8_t *bytes, size_t len) {
    if (len!=sizeof sram || !eb_validate_sram(bytes)) return false;
    int fd=openat(folder,EB_SRAM,O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
    if (fd>=0) {
        uint8_t old[EB_SRAM_SIZE];
        bool ok=read_all(fd,old,sizeof old);
        close(fd);
        if (!ok || !replace_file("before-import.srm",old,sizeof old)) return false;
    } else if (errno!=ENOENT) return false;
    if (!replace_file(EB_SRAM,bytes,len)) return false;
    memcpy(sram,bytes,len);
    return true;
}

bool eb_copy_sram(uint8_t *out) {
    if (!eb_validate_sram(sram)) return false;
    memcpy(out,sram,sizeof sram);
    return true;
}

bool eb_backup_sram(uint8_t *out) {
    int fd=openat(folder,"before-import.srm",O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
    if (fd<0) return false;
    bool ok=read_all(fd,out,EB_SRAM_SIZE);
    close(fd);
    return ok && eb_validate_sram(out);
}

bool platform_save_init(void) {
    int fd=openat(folder,EB_SRAM,O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
    if (fd<0) return errno==ENOENT;
    bool ok=read_all(fd,sram,sizeof sram);
    close(fd);
    if (!ok || little(sram+8190)!=SRAM_VERSION) return false;
    /* Let the original recovery logic fix a damaged copy only after backing up. */
    return eb_validate_sram(sram) || replace_file("before-repair.srm",sram,sizeof sram);
}

size_t platform_save_read(void *dst, size_t off, size_t size) {
    if (off>sizeof sram || size>sizeof sram-off) return 0;
    memcpy(dst,sram+off,size);
    return size;
}

bool platform_save_write(const void *src, size_t off, size_t size) {
    if (off>sizeof sram || size>sizeof sram-off) return false;
    uint8_t next[EB_SRAM_SIZE];
    memcpy(next,sram,sizeof sram);
    memcpy(next+off,src,size);
    /* The engine formats new SRAM in seven writes. Publish it only once
     * the version word arrives, avoiding an incomplete file after a crash. */
    if (little(next+8190)==SRAM_VERSION && !replace_file(EB_SRAM,next,sizeof next)) {
        save_error=true;
        return false;
    }
    memcpy(sram,next,sizeof next);
    return true;
}

bool eb_save_failed(void) {
    bool err=save_error;
    save_error=false;
    return err;
}

/* Snapshot payloads are versioned and checksummed by core/state_dump.c.
 * Its two generations survive loss of an entire slot. */
static const char *const names[2][2]={{"quick.0","quick.1"},{"suspend.0","suspend.1"}};
static uint8_t pending[384*1024];
/* The reset target never contains user progress and only lives in RAM. */
static struct { uint8_t *data; size_t size; } reset_state[2];
static bool use_reset;
void eb_boot_memory(bool enabled) { use_reset=enabled; }
static int writer=-1;
static size_t used;
static _Alignas(16) uint8_t scratch[32768];

void eb_use_snapshot(bool suspend) { automatic=suspend; }

bool eb_has_snapshot(bool suspend) {
    return faccessat(folder,names[suspend][0],R_OK,0)==0 ||
           faccessat(folder,names[suspend][1],R_OK,0)==0;
}

bool platform_savestate_begin(int slot) {
    if ((unsigned)slot>=2) return false;
    writer=slot;
    used=0;
    return true;
}

bool platform_savestate_write(int slot, size_t off, const void *src, size_t size) {
    if (slot!=writer || off>sizeof pending || size>sizeof pending-off) return false;
    if (off>used) memset(pending+used,0,off-used);
    memcpy(pending+off,src,size);
    if (off+size>used) used=off+size;
    return true;
}

bool platform_savestate_commit(int slot) {
    if ((unsigned)slot>=2 || slot!=writer || !used) return false;
    writer=-1;
    if (use_reset) {
        uint8_t *copy=malloc(used);
        if (!copy) return false;
        memcpy(copy,pending,used);
        free(reset_state[slot].data);
        reset_state[slot].data=copy;
        reset_state[slot].size=used;
        return true;
    }
    return replace_file(names[automatic][slot],pending,used);
}

size_t platform_savestate_read(int slot, size_t off, void *dst, size_t size) {
    if ((unsigned)slot>=2 || off>sizeof pending || size>sizeof pending-off) return 0;
    if (use_reset) {
        size_t n=reset_state[slot].size;
        if (off>=n) return 0;
        if (size>n-off) size=n-off;
        memcpy(dst,reset_state[slot].data+off,size);
        return size;
    }
    int fd=openat(folder,names[automatic][slot],O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
    if (fd<0) return 0;
    ssize_t n;
    do { n=pread(fd,dst,size,(off_t)off); } while(n<0 && errno==EINTR);
    close(fd);
    return n<0 ? 0 : (size_t)n;
}

void *platform_savestate_scratch(size_t *out) {
    *out=sizeof scratch;
    return scratch;
}

int eb_pack_scratch(void) {
    // An unlinked private copy keeps live reload safe even when an editor
    // truncates the selected path while the renderer is reading tiles.
    const char *name=".tiles.tmp";
    unlinkat(folder,name,0);
    int fd=openat(folder,name,O_CREAT|O_EXCL|O_NOFOLLOW|O_RDWR|O_CLOEXEC,0600);
    if (fd>=0 && unlinkat(folder,name,0)<0) { close(fd);return -1; }
    return fd;
}

bool eb_store_pack(int source,size_t length) {
    if (source<0 || length>EB_PACK_LIMIT) return false;
#ifdef __ANDROID__
    /* The Android document picker streams into a private file next to
     * textures.ebhd. Commit exactly the inode we parsed, with no second
     * file-sized allocation on disk. Test fixtures still use the copy path. */
    const char *staged=".textures.part";
    struct stat tmp, checked;
    if (!fstatat(folder,staged,&tmp,AT_SYMLINK_NOFOLLOW)) {
        if (fstat(source,&checked) || !S_ISREG(tmp.st_mode) || tmp.st_nlink!=1 ||
            tmp.st_dev!=checked.st_dev || tmp.st_ino!=checked.st_ino ||
            tmp.st_size!=(off_t)length || fchmod(source,0600) || fsync(source)) return false;
        if (renameat(folder,staged,folder,EB_PACK)) return false;
        return fsync(folder)==0;
    }
    if (errno!=ENOENT) return false;
#endif
    return replace_source(EB_PACK,NULL,length,source);
}

bool eb_read_controls(void *bytes,size_t length) {
    int fd=openat(folder,"controls.cfg",O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
    if (fd<0) return false;
    bool ok=read_all(fd,bytes,length);
    close(fd);
    return ok;
}

bool eb_store_controls(const void *bytes,size_t length) {
    return replace_file("controls.cfg",bytes,length);
}

uint8_t eb_graphics_preference(void) {
    uint8_t mode=0;
    int fd=openat(folder,"graphics.cfg",O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
    if (fd<0) return 0;
    bool ok=read_all(fd,&mode,1);
    close(fd);
    return ok ? mode:0;
}

bool eb_store_graphics(uint8_t mode) {
    return replace_file("graphics.cfg",&mode,1);
}
