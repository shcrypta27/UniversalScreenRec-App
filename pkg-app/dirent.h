#ifndef PS4_DIRENT_COMPAT_H
#define PS4_DIRENT_COMPAT_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <orbis/libkernel.h>

struct dirent {
    char d_name[256];
};

typedef struct {
    int fd;
    char buf[4096];
    int buf_pos;
    int buf_end;
    struct dirent current;
} DIR;

static inline DIR *opendir(const char *path) {
    int fd = sceKernelOpen(path, 0x0000, 0777);
    if (fd < 0) return NULL;
    DIR *d = (DIR *)calloc(1, sizeof(DIR));
    if (!d) {
        sceKernelClose(fd);
        return NULL;
    }
    d->fd = fd;
    return d;
}

static inline struct dirent *readdir(DIR *d) {
    if (!d) return NULL;
    while (1) {
        if (d->buf_pos >= d->buf_end) {
            int n = sceKernelGetdents(d->fd, d->buf, sizeof(d->buf));
            if (n <= 0) return NULL;
            d->buf_pos = 0;
            d->buf_end = n;
        }
        uint8_t *ptr = (uint8_t *)(d->buf + d->buf_pos);
        uint16_t reclen = *(uint16_t *)(ptr + 4);
        uint8_t namlen = *(uint8_t *)(ptr + 7);
        if (reclen == 0) return NULL;
        d->buf_pos += reclen;

        size_t copy_len = (namlen < sizeof(d->current.d_name) - 1) ? namlen : (sizeof(d->current.d_name) - 1);
        memcpy(d->current.d_name, ptr + 8, copy_len);
        d->current.d_name[copy_len] = '\0';
        return &d->current;
    }
}

static inline int closedir(DIR *d) {
    if (!d) return -1;
    sceKernelClose(d->fd);
    free(d);
    return 0;
}

#endif
