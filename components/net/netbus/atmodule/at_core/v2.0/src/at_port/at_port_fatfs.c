#include <fcntl.h>
#include <stdbool.h>
#include <string.h>
#include "at_fs.h"
#include "at_pal.h"
#include "bflb_boot2.h"
#include "bflb_flash.h"
#include "ff.h"
#include "diskio.h"

#define ERASE_SIZE 4096
#define SECTOR_SIZE 512
#define DRIVE "1:"

static uint32_t partition_addr;
static uint32_t partition_size;

static struct fat_volume {
    FATFS fs;
    FIL file;
    DIR dir;
    bool file_open;
    bool dir_open;
    uint32_t address;
    uint32_t size;
    uint8_t block[ERASE_SIZE];
} *volume;

static int disk_ready(void)
{
    return volume ? 0 : STA_NOINIT;
}

static bool in_range(LBA_t sector, UINT count)
{
    return volume && count && sector < volume->size / SECTOR_SIZE &&
           count <= volume->size / SECTOR_SIZE - sector;
}

static int read_sectors(BYTE *data, LBA_t sector, UINT count)
{
    if (!in_range(sector, count)) {
        return RES_PARERR;
    }
    return bflb_flash_read(volume->address + sector * SECTOR_SIZE, data, count * SECTOR_SIZE) ? RES_ERROR : RES_OK;
}

static int write_sectors(const BYTE *data, LBA_t sector, UINT count)
{
    if (!in_range(sector, count)) {
        return RES_PARERR;
    }
    uint32_t offset = sector * SECTOR_SIZE;
    uint32_t remaining = count * SECTOR_SIZE;
    while (remaining) {
        uint32_t within = offset % ERASE_SIZE;
        uint32_t base = volume->address + offset - within;
        uint32_t n = remaining < ERASE_SIZE - within ? remaining : ERASE_SIZE - within;
        if (bflb_flash_read(base, volume->block, ERASE_SIZE)) {
            return RES_ERROR;
        }
        if (memcmp(volume->block + within, data, n)) {
            memcpy(volume->block + within, data, n);
            if (bflb_flash_erase(base, ERASE_SIZE) || bflb_flash_write(base, volume->block, ERASE_SIZE)) {
                return RES_ERROR;
            }
        }
        offset += n;
        remaining -= n;
        data += n;
    }
    return RES_OK;
}

static int disk_control(BYTE cmd, void *arg)
{
    switch (cmd) {
    case CTRL_SYNC: return RES_OK;
    case GET_SECTOR_COUNT: *(LBA_t *)arg = volume->size / SECTOR_SIZE; return RES_OK;
    case GET_SECTOR_SIZE: *(WORD *)arg = SECTOR_SIZE; return RES_OK;
    case GET_BLOCK_SIZE: *(DWORD *)arg = ERASE_SIZE / SECTOR_SIZE; return RES_OK;
    default: return RES_PARERR;
    }
}

static int at_fat_init(void)
{
    uint32_t addr, size;
    partition_size = 0;
    if (bflb_boot2_partition_addr_active("fatfs", &addr, &size) ||
        !size || addr % ERASE_SIZE || size % ERASE_SIZE || size > UINT32_MAX - addr) {
        return -1;
    }
    partition_addr = addr;
    partition_size = size;
    return 0;
}

static int at_fat_unmount(void);

static int at_fat_mount(void)
{
    if (volume) {
        return 0;
    }
    if (!partition_size || pDiskioDriver[DEV_FLASH].disk_initialize) {
        return -1;
    }
    volume = at_calloc(1, sizeof(*volume));
    if (!volume) {
        return -1;
    }
    volume->address = partition_addr;
    volume->size = partition_size;
    FATFS_DiskioDriverTypeDef disk = {.disk_initialize = disk_ready, .disk_status = disk_ready,
        .disk_read = read_sectors, .disk_write = write_sectors, .disk_ioctl = disk_control};
    disk_driver_callback_init(DEV_FLASH, &disk);
    FRESULT result = f_mount(&volume->fs, DRIVE, 1);
#if FF_USE_MKFS
    if (result == FR_NO_FILESYSTEM) {
        uint8_t work[SECTOR_SIZE];
        const MKFS_PARM options = { .fmt = FM_ANY | FM_SFD, .au_size = ERASE_SIZE };
        result = f_mkfs(DRIVE, &options, work, sizeof(work));
        if (result == FR_OK) {
            result = f_mount(&volume->fs, DRIVE, 1);
        }
    }
#endif
    if (result != FR_OK) {
        at_fat_unmount();
        return -1;
    }
    return 0;
}

static int at_fat_unmount(void)
{
    if (!volume) {
        return 0;
    }
    if (volume->file_open || volume->dir_open || f_mount(NULL, DRIVE, 0) != FR_OK) {
        return -1;
    }
    FATFS_DiskioDriverTypeDef empty = {0};
    disk_driver_callback_init(DEV_FLASH, &empty);
    at_free(volume);
    volume = NULL;
    return 0;
}

/* Scope all operations to this drive, including root listing. */
static bool fat_path(const char *path, char *out, size_t capacity)
{
    if (!path || strpbrk(path, ":\\")) {
        return false;
    }
    if (!strcmp(path, ".")) {
        path = "";
    }
    while (*path == '/') {
        path++;
    }
    int n = snprintf(out, capacity, DRIVE "/%s", path);
    return n >= 0 && (size_t)n < capacity;
}

static int at_fat_open(const char *path, int flags)
{
    char name[AT_FILE_NAME_MAX + 4];
    if (!volume || volume->file_open || !fat_path(path, name, sizeof(name))) {
        return -1;
    }
    BYTE mode = FA_READ;
    if ((flags & O_ACCMODE) == O_WRONLY) {
        mode = FA_WRITE;
    } else if ((flags & O_ACCMODE) == O_RDWR) {
        mode = FA_READ | FA_WRITE;
    }
    if (flags & O_CREAT) {
        mode |= (flags & O_TRUNC) ? FA_CREATE_ALWAYS : FA_OPEN_ALWAYS;
    }
    volume->file_open = f_open(&volume->file, name, mode) == FR_OK;
    return volume->file_open ? 0 : -1;
}

static int at_fat_close(int fd)
{
    if (!volume || !volume->file_open || fd != 0) {
        return -1;
    }
    FRESULT result = f_close(&volume->file);
    volume->file_open = false;
    return result == FR_OK ? 0 : -1;
}

static size_t at_fat_read(int fd, void *data, size_t size)
{
    UINT n;
    if (!volume || !volume->file_open || fd != 0 || f_read(&volume->file, data, size, &n) != FR_OK) {
        return (size_t)-1;
    }
    return n;
}

static size_t at_fat_write(int fd, const void *data, size_t size)
{
    UINT n;
    if (!volume || !volume->file_open || fd != 0 || f_write(&volume->file, data, size, &n) != FR_OK) {
        return (size_t)-1;
    }
    return n;
}

static size_t at_fat_lseek(int fd, _off_t offset, int whence)
{
    if (!volume || !volume->file_open || fd != 0) {
        return (size_t)-1;
    }
    FIL *file = &volume->file;
    uint32_t origin;
    switch (whence) {
    case SEEK_SET:
        origin = 0;
        break;
    case SEEK_CUR:
        origin = f_tell(file);
        break;
    case SEEK_END:
        origin = f_size(file);
        break;
    default:
        return (size_t)-1;
    }
    if (offset < -(int64_t)origin || offset > (int64_t)UINT32_MAX - origin) {
        return (size_t)-1;
    }
    return f_lseek(file, (int64_t)origin + offset) == FR_OK ? f_tell(file) : (size_t)-1;
}

static size_t at_fat_stat(const char *path, struct stat *st)
{
    char name[AT_FILE_NAME_MAX + 4];
    FILINFO info;
    if (!volume || !fat_path(path, name, sizeof(name)) || f_stat(name, &info) != FR_OK) {
        return (size_t)-1;
    }
    st->st_size = info.fsize;
    return 0;
}

static int at_fat_remove(const char *path)
{
    char name[AT_FILE_NAME_MAX + 4];
    return volume && fat_path(path, name, sizeof(name)) && f_unlink(name) == FR_OK ? 0 : -1;
}

static at_dir_t at_fat_opendir(const char *path)
{
    char name[AT_FILE_NAME_MAX + 4];
    if (!volume || volume->dir_open || !fat_path(path, name, sizeof(name)) ||
        f_opendir(&volume->dir, name) != FR_OK) {
        return NULL;
    }
    volume->dir_open = true;
    return &volume->dir;
}

static int at_fat_readdir(at_dir_t dir, struct at_direct *entry)
{
    FILINFO info;
    if (!volume || !volume->dir_open || dir != &volume->dir || f_readdir(dir, &info) != FR_OK) {
        return -1;
    }
    if (!info.fname[0]) {
        return 1;
    }
    return strlcpy(entry->d_name, info.fname, sizeof(entry->d_name)) < sizeof(entry->d_name) ? 0 : -1;
}

static int at_fat_closedir(at_dir_t dir)
{
    if (!volume || !volume->dir_open || dir != &volume->dir) {
        return -1;
    }
    FRESULT result = f_closedir(dir);
    volume->dir_open = false;
    return result == FR_OK ? 0 : -1;
}

static int at_fat_space(uint32_t *free_bytes, uint32_t *total_bytes)
{
    FATFS *fs;
    DWORD clusters;
    if (!volume || f_getfree(DRIVE, &clusters, &fs) != FR_OK) {
        return -1;
    }
    *free_bytes = clusters * fs->csize * SECTOR_SIZE;
    *total_bytes = (fs->n_fatent - 2) * fs->csize * SECTOR_SIZE;
    return 0;
}

const struct at_fs_ops at_fatfs_ops = {
    .init = at_fat_init,
    .mount = at_fat_mount,
    .unmount = at_fat_unmount,
    .open = at_fat_open,
    .close = at_fat_close,
    .remove = at_fat_remove,
    .read = at_fat_read,
    .write = at_fat_write,
    .lseek = at_fat_lseek,
    .stat = at_fat_stat,
    .opendir = at_fat_opendir,
    .readdir = at_fat_readdir,
    .closedir = at_fat_closedir,
    .space = at_fat_space,
};
