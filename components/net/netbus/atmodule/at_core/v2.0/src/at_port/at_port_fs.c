#include <errno.h>
#include "at_fs.h"

static const struct at_fs_ops *fs_ops;
static enum at_fs_type fs_type = AT_FS_TYPE_NONE;

int at_fs_register(enum at_fs_type type, const struct at_fs_ops *ops)
{
    if ((type != AT_FS_TYPE_FATFS && type != AT_FS_TYPE_LITTLEFS) || !ops) {
        return -EINVAL;
    }
    /* Keep the backend registered so mount can report an I/O error if storage is unavailable. */
    fs_ops = ops;
    fs_type = type;
    return ops->init();
}

int at_fs_init(void)
{
#if defined(CONFIG_ATMODULE_FS_LITTLEFS)
    extern const struct at_fs_ops at_littlefs_ops;
    return at_fs_register(AT_FS_TYPE_LITTLEFS, &at_littlefs_ops);
#elif defined(CONFIG_ATMODULE_FS_FATFS)
    extern const struct at_fs_ops at_fatfs_ops;
    return at_fs_register(AT_FS_TYPE_FATFS, &at_fatfs_ops);
#else
    return 0;
#endif
}

const struct at_fs_ops *at_fs_get_ops(void)
{
    return fs_ops;
}

enum at_fs_type at_fs_get_type(void)
{
    return fs_type;
}

int at_fs_set_mount(bool mount)
{
    if (!fs_ops) {
        return -EINVAL;
    }
    int ret = mount ? fs_ops->mount() : fs_ops->unmount();
    return ret == 0 ? 0 : -EIO;
}

int at_fs_open(const char *path, int flags)
{
    return fs_ops ? fs_ops->open(path, flags) : -1;
}

int at_fs_close(int fd)
{
    return fs_ops ? fs_ops->close(fd) : -1;
}

int at_fs_remove(const char *path)
{
    return fs_ops ? fs_ops->remove(path) : -1;
}

size_t at_fs_read(int fd, void *data, size_t size)
{
    return fs_ops ? fs_ops->read(fd, data, size) : 0;
}

size_t at_fs_write(int fd, const void *data, size_t size)
{
    return fs_ops ? fs_ops->write(fd, data, size) : 0;
}

size_t at_fs_lseek(int fd, _off_t offset, int whence)
{
    return fs_ops ? fs_ops->lseek(fd, offset, whence) : 0;
}

size_t at_fs_stat(const char *path, struct stat *st)
{
    return fs_ops ? fs_ops->stat(path, st) : (size_t)-1;
}

at_dir_t at_fs_opendir(const char *path)
{
    return fs_ops ? fs_ops->opendir(path) : NULL;
}

int at_fs_readdir(at_dir_t dir, struct at_direct *entry)
{
    return fs_ops ? fs_ops->readdir(dir, entry) : -1;
}

int at_fs_closedir(at_dir_t dir)
{
    return fs_ops ? fs_ops->closedir(dir) : -1;
}

int at_fs_unmount(void)
{
    return fs_ops ? fs_ops->unmount() : -1;
}

int at_fs_space(uint32_t *free_bytes, uint32_t *total_bytes)
{
    return fs_ops ? fs_ops->space(free_bytes, total_bytes) : -1;
}
