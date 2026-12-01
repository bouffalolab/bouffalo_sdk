#include <errno.h>
#include <reent.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <fcntl.h>
#include "lfs.h"
#include "lfs_port.h"
#include "at_fs.h"
#include "at_pal.h"

#define FS_CACHE_SIZE 512
static struct fs_handles {
    struct {
        lfs_file_t file;
        struct lfs_file_config config;
        uint8_t cache[FS_CACHE_SIZE];
    } files[FOPEN_MAX];
    lfs_file_t *fd_table[FOPEN_MAX];
    lfs_dir_t dirs[FOPEN_MAX];
    bool dir_used[FOPEN_MAX];
} *handles;
static lfs_t *lfs = NULL;
static SemaphoreHandle_t mount_lock;

#ifndef LFS_MOUNTPOINT
#define LFS_MOUNTPOINT "/lfs"
#endif 

#ifndef LFS_MOUNT_PT_NAME
#define LFS_MOUNT_PT_NAME "media"
#endif 

static struct lfs_context lfs_ctx = { .partition_name = LFS_MOUNT_PT_NAME };
static struct lfs_config lfs_cfg = { .read_size = 256,
                                     .prog_size = 256,
                                     .lookahead_size = 256,
                                     .cache_size = FS_CACHE_SIZE,
                                     .block_size = 4096,
                                     .block_cycles = 500
                                   };

static int32_t mode_convert(int32_t flags)
{
    int32_t mode, res = 0;

    mode = flags & O_ACCMODE;
    if (mode == O_RDONLY) {
        res |= LFS_O_RDONLY;
    } else if (mode == O_WRONLY) {
        res |= LFS_O_WRONLY;
    } else if (mode == O_RDWR) {
        res |= LFS_O_RDWR;
    }

    if (flags & O_CREAT) {
        res |= LFS_O_CREAT;
    }
    if (flags & O_EXCL) {
        res |= LFS_O_EXCL;
    }
    if (flags & O_TRUNC) {
        res |= LFS_O_TRUNC;
    }
    if (flags & O_APPEND) {
        res |= LFS_O_CREAT | LFS_O_APPEND;
    }
    return res;
}

static int lfs_ret_value_convert(int lfs_ret) __attribute__((unused));
static int lfs_ret_value_convert(int lfs_ret)
{
    int ret;

    if (lfs_ret > 0) {
        return lfs_ret;
    }

    switch(lfs_ret) {
        case LFS_ERR_OK: ret = 0; break;
        case LFS_ERR_IO: ret = -EIO; break;
        case LFS_ERR_CORRUPT: ret = -EIO; break;
        case LFS_ERR_NOENT: ret = -ENOENT; break;
        case LFS_ERR_EXIST: ret = -EEXIST; break;
        case LFS_ERR_NOTDIR: ret = -ENOTDIR; break;
        case LFS_ERR_ISDIR: ret = -EISDIR; break;
        case LFS_ERR_NOTEMPTY: ret = -ENOTEMPTY; break;
        case LFS_ERR_BADF: ret = -EBADF; break;
        case LFS_ERR_FBIG: ret = -EFBIG; break;
        case LFS_ERR_INVAL: ret = -EINVAL; break;
        case LFS_ERR_NOSPC: ret = -ENOSPC; break;
        case LFS_ERR_NOMEM: ret = -ENOMEM; break;
        case LFS_ERR_NOATTR: ret = -ENODATA; break;
        case LFS_ERR_NAMETOOLONG: ret = -ENAMETOOLONG; break;
        default: ret = lfs_ret; break;
    }

    return ret;
}

static int open_locked(const char *path, int flags)
{
    int fd = -1;
    lfs_file_t *fp = NULL;
    int res;
    char dirpath[sizeof(LFS_MOUNTPOINT "/") + AT_FILE_NAME_MAX];

    if (lfs == NULL || path == NULL) {
        return -1;
    }

    for (int i = 0; i < FOPEN_MAX; i++) {
        if (handles->fd_table[i] == NULL) {
            handles->fd_table[i] = &handles->files[i].file;
            fd = i;
            break;
        }
    }

    if (fd == -1) {
        return -1;
    }

    fp = &handles->files[fd].file;
    handles->files[fd].config.buffer = handles->files[fd].cache;
    if (snprintf(dirpath, sizeof(dirpath), LFS_MOUNTPOINT"/%s", path) >= (int)sizeof(dirpath)) {
        handles->fd_table[fd] = NULL;
        return -1;
    }
    res = lfs_file_opencfg(lfs, fp, dirpath, mode_convert(flags), &handles->files[fd].config);

    if (res != LFS_ERR_OK) {
        handles->fd_table[fd] = NULL;
        return -1;
    }

    handles->fd_table[fd] = fp;

    return 0x4000 | fd;
}

static at_dir_t opendir_locked(const char *path)
{
    int fresult;
    lfs_dir_t *ldir;
    char dirpath[sizeof(LFS_MOUNTPOINT "/") + AT_FILE_NAME_MAX];

    if (lfs == NULL) {
        return NULL;
    }

    int i;
    for (i = 0; i < FOPEN_MAX && handles->dir_used[i]; i++) {
    }
    if (i == FOPEN_MAX || snprintf(dirpath, sizeof(dirpath), LFS_MOUNTPOINT"/%s", path) >= (int)sizeof(dirpath)) {
        return NULL;
    }

    ldir = &handles->dirs[i];
    fresult = lfs_dir_open(lfs, ldir, dirpath);
    if (fresult != LFS_ERR_OK) {
        return NULL;
    }
    handles->dir_used[i] = true;
    return (at_dir_t)ldir;
}

static int at_littlefs_readdir(at_dir_t dirp, struct at_direct *res)
{
    struct lfs_info info;
    int fresult;

    if (lfs == NULL) {
        return -1;
    }

    fresult = lfs_dir_read(lfs, (lfs_dir_t *)dirp, &info);
    if (fresult <= 0) {
        return fresult < 0 ? -1 : 1;
    }
    res->d_type = info.type;
    return strlcpy(res->d_name, info.name, sizeof(res->d_name)) < sizeof(res->d_name) ? 0 : -1;
}

static int closedir_locked(at_dir_t dir)
{
    int fresult;

    if (lfs == NULL) {
        return -1;
    }

    fresult = lfs_dir_close(lfs, (lfs_dir_t *)dir); 
    if (fresult != LFS_ERR_OK) {
        return fresult;
    }

    handles->dir_used[(lfs_dir_t *)dir - handles->dirs] = false;

    return 0;
}

static int remove_locked(const char *path)
{
    int fresult;
    char dirpath[sizeof(LFS_MOUNTPOINT "/") + AT_FILE_NAME_MAX];

    if (lfs == NULL) {
        return -1;
    }

    if (snprintf(dirpath, sizeof(dirpath), LFS_MOUNTPOINT"/%s", path) >= (int)sizeof(dirpath)) {
        return -1;
    }
    fresult = lfs_remove(lfs, dirpath);
    if (fresult != LFS_ERR_OK) {
        return fresult;
    }

    return 0;
}

static int close_locked(int fd)
{
    int fresult;
    lfs_file_t *fp;

    if (lfs == NULL) {
        return -1;
    }
    fd &= ~0x4000;

    if ((fd < 0) || (fd >= FOPEN_MAX) || (handles->fd_table[fd] == NULL)) {
        return -1;
    }

    fp = handles->fd_table[fd];

    fresult = lfs_file_close(lfs, fp);
    handles->fd_table[fd] = NULL;
    return fresult;
}

static size_t at_littlefs_read(int fd, void *ptr, size_t size)
{
    int fresult;
    lfs_file_t *fp;

    if (lfs == NULL) {
        return -1;
    }
    fd &= ~0x4000;

    if ((fd < 0) || (fd >= FOPEN_MAX) || (handles->fd_table[fd] == NULL)) {
        return -1;
    }

    fp = handles->fd_table[fd];

    fresult = lfs_file_read(lfs, fp, ptr, size);
    if (fresult < 0) {
        //reent->_errno = lfs_ret_value_convert(fresult);
    }

    return fresult;
}

static size_t at_littlefs_write(int fd, const void *ptr, size_t size)
{
    int fresult;
    lfs_file_t *fp;

    if (lfs == NULL) {
        return -1;
    }
    fd &= ~0x4000;

    if ((fd < 0) || (fd >= FOPEN_MAX) || (handles->fd_table[fd] == NULL)) {
        return -1;
    }

    fp = handles->fd_table[fd];

    fresult = lfs_file_write(lfs, fp, ptr, size);
    if (fresult < 0) {
        //reent->_errno = lfs_ret_value_convert(fresult);
    }

    return fresult;
}

static size_t stat_locked(const char *path, struct stat *st)
{
    int fresult;
    int path_len;
    struct lfs_info fsinfo;
    char dirpath[sizeof(LFS_MOUNTPOINT "/") + AT_FILE_NAME_MAX];

    if (lfs == NULL || path == NULL || st == NULL) {
        return -1;
    }
    
    path_len = snprintf(dirpath, sizeof(dirpath), LFS_MOUNTPOINT"/%s", path);
    if (path_len < 0 || path_len >= (int)sizeof(dirpath)) {
        return -1;
    }
    fresult = lfs_stat(lfs, dirpath, &fsinfo);
    if (fresult < 0) {
        return fresult;
    }
    st->st_size = fsinfo.size;

    return fresult;
}

static size_t at_littlefs_lseek(int fd, _off_t offset, int whence)
{
    int fresult;
    lfs_file_t *fp;

    if (lfs == NULL) {
        return -1;
    }
    fd &= ~0x4000;
    if ((fd < 0) || (fd >= FOPEN_MAX) || (handles->fd_table[fd] == NULL)) {
        return -1;
    }

    fp = handles->fd_table[fd];

    fresult = lfs_file_seek(lfs, fp, offset, whence);
    if (fresult != LFS_ERR_OK) {
        //reent->_errno = lfs_ret_value_convert(fresult);
    }

    return fresult;
}

static int mount_fs(void)
{
    int ret = 0;
    struct lfs_info stat;

    if (lfs) {
        return 0;
    }
    if (lfs_cfg.block_count) {
        ret = lfs_mount(&lfs_ctx.lfs, &lfs_cfg);
        if (ret == LFS_ERR_CORRUPT) {
            ret = lfs_format(&lfs_ctx.lfs, &lfs_cfg);
            if (!ret) {
                ret = lfs_mount(&lfs_ctx.lfs, &lfs_cfg);
            }
        }
        if (ret) {
            return -1;
        }
        lfs = &lfs_ctx.lfs;
    } else {
        lfs = lfs_xip_init(&lfs_ctx, &lfs_cfg);
    }
    if (!lfs) {
        return -1;
    }
    handles = at_calloc(1, sizeof(*handles));
    if (!handles) {
        lfs_unmount(lfs);
        lfs = NULL;
        return -1;
    }

    ret = lfs_stat(lfs, LFS_MOUNTPOINT, &stat);
    if (ret == LFS_ERR_OK) {
        ret = stat.type == LFS_TYPE_DIR ? 0 : LFS_ERR_NOTDIR;
    } else if (ret == LFS_ERR_NOENT) {
        ret = lfs_mkdir(lfs, LFS_MOUNTPOINT);
    }
    if (ret != LFS_ERR_OK) {
        lfs_unmount(lfs);
        lfs = NULL;
        at_free(handles);
        handles = NULL;
        errno = -ret;
        return -1;
    }
    return ret;
}

static int unmount_locked(void)
{
    if (!lfs) {
        return 0;
    }
    for (int i = 0; i < FOPEN_MAX; i++) {
        if (handles->fd_table[i] || handles->dir_used[i]) {
            return -1;
        }
    }
    if (lfs_unmount(lfs) != 0) {
        return -1;
    }
    lfs = NULL;
    at_free(handles);
    handles = NULL;
    return 0;
}

static int space_locked(uint32_t *free_bytes, uint32_t *total_bytes)
{
    if (!lfs) {
        return -1;
    }
    lfs_ssize_t used = lfs_fs_size(lfs);
    if (used < 0 || (lfs_size_t)used > lfs_cfg.block_count) {
        return -1;
    }
    *total_bytes = lfs_cfg.block_count * lfs_cfg.block_size;
    *free_bytes = *total_bytes - (uint32_t)used * lfs_cfg.block_size;
    return 0;
}

static int at_littlefs_mount(void);

static int at_littlefs_init(void)
{
    if (!mount_lock) {
        mount_lock = xSemaphoreCreateMutex();
    }
    return at_littlefs_mount();
}

static int at_littlefs_mount(void)
{
    if (!mount_lock) {
        return -1;
    }
    xSemaphoreTake(mount_lock, portMAX_DELAY);
    int ret = mount_fs();
    xSemaphoreGive(mount_lock);
    return ret;
}

static int at_littlefs_open(const char *path, int flags)
{
    if (!mount_lock) {
        return -1;
    }
    xSemaphoreTake(mount_lock, portMAX_DELAY);
    int ret = open_locked(path, flags);
    xSemaphoreGive(mount_lock);
    return ret;
}

static at_dir_t at_littlefs_opendir(const char *path)
{
    if (!mount_lock) {
        return NULL;
    }
    xSemaphoreTake(mount_lock, portMAX_DELAY);
    at_dir_t ret = opendir_locked(path);
    xSemaphoreGive(mount_lock);
    return ret;
}

static int at_littlefs_closedir(at_dir_t dir)
{
    if (!mount_lock) {
        return -1;
    }
    xSemaphoreTake(mount_lock, portMAX_DELAY);
    int ret = closedir_locked(dir);
    xSemaphoreGive(mount_lock);
    return ret;
}

static int at_littlefs_remove(const char *path)
{
    if (!mount_lock) {
        return -1;
    }
    xSemaphoreTake(mount_lock, portMAX_DELAY);
    int ret = remove_locked(path);
    xSemaphoreGive(mount_lock);
    return ret;
}

static int at_littlefs_close(int fd)
{
    if (!mount_lock) {
        return -1;
    }
    xSemaphoreTake(mount_lock, portMAX_DELAY);
    int ret = close_locked(fd);
    xSemaphoreGive(mount_lock);
    return ret;
}

static size_t at_littlefs_stat(const char *path, struct stat *st)
{
    if (!mount_lock) {
        return (size_t)-1;
    }
    xSemaphoreTake(mount_lock, portMAX_DELAY);
    size_t ret = stat_locked(path, st);
    xSemaphoreGive(mount_lock);
    return ret;
}

static int at_littlefs_unmount(void)
{
    if (!mount_lock) {
        return -1;
    }
    xSemaphoreTake(mount_lock, portMAX_DELAY);
    int ret = unmount_locked();
    xSemaphoreGive(mount_lock);
    return ret;
}

static int at_littlefs_space(uint32_t *free_bytes, uint32_t *total_bytes)
{
    if (!mount_lock) {
        return -1;
    }
    xSemaphoreTake(mount_lock, portMAX_DELAY);
    int ret = space_locked(free_bytes, total_bytes);
    xSemaphoreGive(mount_lock);
    return ret;
}

const struct at_fs_ops at_littlefs_ops = {
    .init = at_littlefs_init,
    .mount = at_littlefs_mount,
    .unmount = at_littlefs_unmount,
    .open = at_littlefs_open,
    .close = at_littlefs_close,
    .remove = at_littlefs_remove,
    .read = at_littlefs_read,
    .write = at_littlefs_write,
    .lseek = at_littlefs_lseek,
    .stat = at_littlefs_stat,
    .opendir = at_littlefs_opendir,
    .readdir = at_littlefs_readdir,
    .closedir = at_littlefs_closedir,
    .space = at_littlefs_space,
};
