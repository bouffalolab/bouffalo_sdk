#ifndef __AT_FS_H__
#define __AT_FS_H__

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/stat.h>

typedef void *at_dir_t;

#define AT_FILE_NAME_MAX 128 

struct at_direct {
    uint8_t d_type;

    size_t d_size;

    char d_name[AT_FILE_NAME_MAX+1];
};

int at_fs_open(const char *path, int flags);

int at_fs_close(int fd);

int at_fs_remove(const char *path);

size_t at_fs_read(int fd, void *ptr, size_t size);

size_t at_fs_write(int fd, const void *ptr, size_t size);

size_t at_fs_lseek(int fd, _off_t offset, int whence);

at_dir_t at_fs_opendir(const char *path);

int at_fs_readdir(at_dir_t dirp, struct at_direct *res);

int at_fs_closedir(at_dir_t dir);

int at_load_file(const char *path, char **buf, int *n);

int at_filesize_get(const char *ph);
int at_read_file(const char *ph, int offset, char *buf, int len);
int at_write_file(const char *ph, int offset, const char *buf, int len);

size_t at_fs_stat(const char *path, struct stat *st);

enum at_fs_type {
    AT_FS_TYPE_NONE = -1,
    AT_FS_TYPE_FATFS = 0,
    AT_FS_TYPE_LITTLEFS = 1,
};

struct at_fs_ops {
    int (*init)(void);
    int (*mount)(void);
    int (*unmount)(void);
    int (*open)(const char *path, int flags);
    int (*close)(int fd);
    int (*remove)(const char *path);
    size_t (*read)(int fd, void *data, size_t size);
    size_t (*write)(int fd, const void *data, size_t size);
    size_t (*lseek)(int fd, _off_t offset, int whence);
    size_t (*stat)(const char *path, struct stat *st);
    at_dir_t (*opendir)(const char *path);
    int (*readdir)(at_dir_t dir, struct at_direct *entry);
    int (*closedir)(at_dir_t dir);
    int (*space)(uint32_t *free_bytes, uint32_t *total_bytes);
};

int at_fs_init(void);
/* Register at startup. The operation table and its callbacks must remain valid. */
int at_fs_register(enum at_fs_type type, const struct at_fs_ops *ops);
const struct at_fs_ops *at_fs_get_ops(void);
enum at_fs_type at_fs_get_type(void);
int at_fs_set_mount(bool mount);

int at_fs_unmount(void);
int at_fs_space(uint32_t *free_bytes, uint32_t *total_bytes);

#endif
