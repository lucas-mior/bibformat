#if !defined(BIB_IO_C)
#define BIB_IO_C

#include "cbase.h"
#include "bibformat.h"

#if OS_UNIX
#define BIB_TEMP_SUFFIX ".bibformat-XXXXXX"

static bool
bib_file_is_unchanged(char *path, BibDocument *original) {
    char *current = NULL;
    int32 size = read_entire_file(path, &current);
    bool unchanged = size == original->source_len;

    if (size < 0) {
        return false;
    }
    if (unchanged && size > 0) {
        unchanged = memcmp64(current, original->source, size) == 0;
    }
    free2(current, size + 1);
    if (!unchanged) {
        error("Input changed while formatting; refusing to replace it.\n");
    }
    return unchanged;
}

static bool
bib_atomic_write(char *path, String *output, BibDocument *original,
                 bool in_place) {
    struct stat info = {0};
    struct stat current = {0};
    bool exists = false;
    bool success = false;
    int32 path_len = strlen32(path);
    int32 suffix_len = strlen32(BIB_TEMP_SUFFIX);
    char *temp;
    mode_t permissions;
    int fd = -1;
    int64 offset = 0;

    if (lstat(path, &info) == 0) {
        exists = true;
        if (!S_ISREG(info.st_mode) || info.st_nlink != 1) {
            error("Refusing to replace a link or non-regular file: %s\n", path);
            return false;
        }
    } else if (errno != ENOENT) {
        error2("Cannot inspect output %s: %s\n", path, strerror(errno));
        return false;
    }
    if (in_place && (!exists || !bib_file_is_unchanged(path, original))) {
        return false;
    }
    temp = malloc2(path_len + suffix_len + 1);
    memcpy64(temp, path, path_len);
    memcpy64(temp + path_len, BIB_TEMP_SUFFIX, suffix_len + 1);
    fd = mkstemp(temp);
    if (fd < 0) {
        error2("Cannot create temporary output for %s: %s\n",
               path, strerror(errno));
        goto cleanup;
    }
    if (exists) {
        permissions = info.st_mode & 07777;
        if (fchown(fd, info.st_uid, info.st_gid) != 0) {
            error2("Cannot preserve output ownership: %s\n", strerror(errno));
            goto cleanup;
        }
    } else {
        mode_t mask = umask(0);
        umask(mask);
        permissions = 0666 & ~mask;
    }
    if (fchmod(fd, permissions) != 0) {
        error2("Cannot preserve output permissions: %s\n", strerror(errno));
        goto cleanup;
    }
    while (offset < output->len) {
        size_t length = (size_t)(output->len - offset);
        ssize_t written = write(fd, output->data + offset, length);

        if (written < 0 && errno == EINTR) {
            continue;
        }
        if (written <= 0) {
            error2("Could not write temporary bibliography: %s\n",
                   written == 0 ? "short write" : strerror(errno));
            goto cleanup;
        }
        offset += written;
    }
    if (fsync(fd) != 0) {
        error2("Cannot sync temporary bibliography: %s\n", strerror(errno));
        goto cleanup;
    }
    if (close(fd) != 0) {
        fd = -1;
        error2("Cannot close temporary output: %s\n", strerror(errno));
        goto cleanup;
    }
    fd = -1;
    if (in_place) {
        if (lstat(path, &current) != 0
                || current.st_dev != info.st_dev
                || current.st_ino != info.st_ino
                || !bib_file_is_unchanged(path, original)) {
            error("Input changed before replacement; refusing to overwrite.\n");
            goto cleanup;
        }
    }
    if (!in_place) {
        if (lstat(path, &current) == 0) {
            if (!exists || current.st_dev != info.st_dev
                    || current.st_ino != info.st_ino
                    || !S_ISREG(current.st_mode) || current.st_nlink != 1) {
                error("Output path changed before replacement.\n");
                goto cleanup;
            }
        } else if (exists || errno != ENOENT) {
            error("Output path changed before replacement.\n");
            goto cleanup;
        }
    }
    if (rename(temp, path) != 0) {
        error2("Cannot replace %s: %s\n", path, strerror(errno));
        goto cleanup;
    }
    success = true;
    {
        int32 slash = path_len - 1;
        int directory_fd;

        while (slash >= 0 && temp[slash] != '/') {
            slash -= 1;
        }
        if (slash < 0) {
            temp[0] = '.';
            temp[1] = '\0';
        } else if (slash == 0) {
            temp[1] = '\0';
        } else {
            temp[slash] = '\0';
        }
        directory_fd = open(temp, O_RDONLY | O_DIRECTORY);
        if (directory_fd < 0 || fsync(directory_fd) != 0) {
            error2("Warning: replaced %s but could not sync its directory.\n",
                   path);
        }
        if (directory_fd >= 0) {
            close(directory_fd);
        }
    }
cleanup:
    if (fd >= 0) {
        close(fd);
    }
    if (!success) {
        unlink(temp);
    }
    free2(temp, path_len + suffix_len + 1);
    return success;
}
#else
static bool
bib_atomic_write(char *path, String *output, BibDocument *original,
                 bool in_place) {
    (void)path;
    (void)output;
    (void)original;
    (void)in_place;
    error("Atomic file replacement is not available on this platform.\n");
    return false;
}
#endif

#endif /* BIB_IO_C */
