#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include "at_main.h"
#include "at_core.h"
#include "at_fs.h"
#include "at_pal.h"
#include "at_fs/at_fs_cmd.h"

#ifdef CONFIG_MBEDTLS_MD5
#include "mbedtls/md5.h"
#include "mbedtls/version.h"
#endif

#define AT_FS_DELETE          0
#define AT_FS_WRITE           1
#define AT_FS_READ            2
#define AT_FS_QUERY_SIZE      3
#define AT_FS_QUERY_LIST      4
#define AT_FS_MD5             5
#define AT_FS_SPACE           6

static int at_fs_mount_result(int ret)
{
    if (ret == -EINVAL) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    return ret == 0 ? AT_RESULT_CODE_OK : AT_RESULT_WITH_SUB_CODE(AT_SUB_IO_ERROR);
}

static int at_setup_fsmount(int argc, const char **argv)
{
    uint32_t mount;
    if (!at_cmd_parse_uint(argv[0], 1, &mount)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    return at_fs_mount_result(at_fs_set_mount(mount));
}

static int at_fs_receive_file(const struct at_fs_ops *ops, const char *filename,
                              uint32_t offset, uint32_t length)
{
    uint8_t *payload = at_malloc(length);
    if (!payload) {
        return -ENOMEM;
    }

    int fd = ops->open(filename, O_WRONLY | O_CREAT);
    int ret = -EIO;
    if (fd >= 0) {
        if (ops->lseek(fd, offset, SEEK_SET) == offset) {
            AT_CMD_RESPONSE(AT_CMD_MSG_WAIT_DATA);
            /* Flash writes can mask UART interrupts, so receive the entire payload first. */
            if (at_cmd_recv_exact(payload, length) == AT_RESULT_CODE_OK &&
                ops->write(fd, payload, length) == length) {
                ret = 0;
            }
        }
        if (ops->close(fd) != 0) {
            ret = -EIO;
        }
    }
    at_free(payload);
    return ret;
}

static int at_setup_fs(int argc, const char **argv)
{
    uint32_t type, op, offset = 0, length = 0;
    char filename[AT_FILE_NAME_MAX + 1] = {0};
    static uint8_t data[512];
    struct stat st;
    int fd, ret = 0;

    if (!at_cmd_parse_uint(argv[0], AT_FS_TYPE_LITTLEFS, &type) ||
        type != (uint32_t)at_fs_get_type() ||
        !at_cmd_parse_uint(argv[1], 6, &op)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    if (op == AT_FS_WRITE || op == AT_FS_READ) {
        if (argc != 5 || !at_cmd_parse_uint(argv[3], INT32_MAX, &offset) ||
            !at_cmd_parse_uint(argv[4], op == AT_FS_WRITE ? INT32_MAX - offset : INT32_MAX, &length) ||
            (op == AT_FS_WRITE && !length)) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
    } else if (argc != (op == AT_FS_SPACE ? 2 : 3)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (op != AT_FS_SPACE) {
        AT_CMD_PARSE_STRING(2, filename, sizeof(filename));
        if (!filename[0] ||
            (op == AT_FS_QUERY_LIST && strcmp(filename, ".") && strcmp(filename, "/"))) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
    }
    const struct at_fs_ops *ops = at_fs_get_ops();
    switch (op) {
    case AT_FS_DELETE:
        ret = ops->remove(filename);
        break;
    case AT_FS_WRITE:
        ret = at_fs_receive_file(ops, filename, offset, length);
        break;
    case AT_FS_READ: {
        fd = ops->open(filename, O_RDONLY);
        if (fd < 0) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_IO_ERROR);
        }
        if (ops->stat(filename, &st) != 0) {
            ret = -1;
        } else {
            uint32_t available = offset < st.st_size ? (uint32_t)st.st_size - offset : 0;
            if (length > available) {
                length = available;
            }
        }
        if (!ret && length && ops->lseek(fd, offset, SEEK_SET) != offset) {
            ret = -1;
        }
        for (uint32_t transferred = 0; !ret && transferred < length;) {
            uint32_t chunk = length - transferred;
            if (chunk > sizeof(data)) {
                chunk = sizeof(data);
            }
            if (ops->read(fd, data, chunk) != chunk ||
                at_write_data_without_filter(data, chunk) != (int)chunk) {
                ret = -1;
            }
            transferred += chunk;
        }
        if (ops->close(fd) != 0) {
            ret = -1;
        }
        break;
    }
    case AT_FS_QUERY_SIZE:
        ret = ops->stat(filename, &st);
        if (!ret) {
            at_report_string("%ld", (long)st.st_size);
        }
        break;
    case AT_FS_QUERY_LIST: {
        struct at_direct entry;
        at_dir_t dir = ops->opendir(filename);
        if (!dir) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_IO_ERROR);
        }
        while ((ret = ops->readdir(dir, &entry)) == 0) {
            if (strcmp(entry.d_name, ".") && strcmp(entry.d_name, "..")) {
                at_report_string("%s", entry.d_name);
            }
        }
        ret = ops->closedir(dir) != 0 || ret < 0;
        break;
    }
    case AT_FS_MD5: {
#if defined(CONFIG_MBEDTLS_MD5)
        mbedtls_md5_context ctx;
        uint8_t digest[16];
        char hex[33];
        fd = ops->open(filename, O_RDONLY);
        if (fd < 0) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_IO_ERROR);
        }
        mbedtls_md5_init(&ctx);
#if MBEDTLS_VERSION_MAJOR >= 3
        ret = mbedtls_md5_starts(&ctx);
#else
        ret = mbedtls_md5_starts_ret(&ctx);
#endif
        while (!ret) {
            size_t n = ops->read(fd, data, sizeof(data));
            if (!n) {
                break;
            }
            if (n > sizeof(data)) {
                ret = -1;
                break;
            }
#if MBEDTLS_VERSION_MAJOR >= 3
            ret = mbedtls_md5_update(&ctx, data, n);
#else
            ret = mbedtls_md5_update_ret(&ctx, data, n);
#endif
        }
        if (!ret) {
#if MBEDTLS_VERSION_MAJOR >= 3
            ret = mbedtls_md5_finish(&ctx, digest);
#else
            ret = mbedtls_md5_finish_ret(&ctx, digest);
#endif
        }
        mbedtls_md5_free(&ctx);
        if (ops->close(fd) != 0) {
            ret = -1;
        }
        if (!ret) {
            for (unsigned int i = 0; i < sizeof(digest); i++) {
                snprintf(hex + i * 2, 3, "%02x", digest[i]);
            }
            at_report_string("%s", hex);
        }
#else
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_UNSUPPORT_CMD);
#endif
        break;
    }
    case AT_FS_SPACE: {
        uint32_t free_bytes, total_bytes;
        ret = ops->space(&free_bytes, &total_bytes);
        if (!ret) {
            at_report_string("%u,%u", free_bytes, total_bytes);
        }
        break;
    }
    }
    return ret ? AT_RESULT_WITH_SUB_CODE(AT_SUB_IO_ERROR) : AT_RESULT_CODE_OK;
}

static const at_cmd_struct at_fs_commands[] = {
    {"+FS", NULL, at_setup_fs, NULL, 2, 5},
    {"+FSMOUNT", NULL, at_setup_fsmount, NULL, 1, 1},
    {NULL, NULL, NULL, NULL, 0, 0},
};

bool at_fs_cmd_register(void)
{
    if (at_fs_get_type() == AT_FS_TYPE_NONE) {
        return true;
    }
    return at_cmd_register(at_fs_commands, sizeof(at_fs_commands) / sizeof(at_fs_commands[0])) == 0;
}
