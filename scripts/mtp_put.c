#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>
#include <libmtp.h>

static const char *base(const char *p) {
    const char *s = strrchr(p, '/');
    return s ? s + 1 : p;
}

static void dump_errors(LIBMTP_mtpdevice_t *dev) {
    LIBMTP_error_t *e = LIBMTP_Get_Errorstack(dev);
    while (e) { fprintf(stderr, "  [%d] %s\n", e->errornumber, e->error_text); e = e->next; }
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: mtp_put batch <parent_id> <storage_id> <local_dir>\n");
        return 1;
    }
    LIBMTP_Init();
    LIBMTP_mtpdevice_t *dev = LIBMTP_Get_First_Device();
    if (!dev) { fprintf(stderr, "no MTP device\n"); return 2; }

    if ((strcmp(argv[1], "batch") == 0 && argc >= 5) ||
        (strcmp(argv[1], "batch2") == 0 && argc >= 7)) {
        uint64_t parent = strtoull(argv[2], NULL, 10);
        uint64_t storage = strtoull(argv[3], NULL, 10);
        const char *dir = strcmp(argv[1], "batch2") == 0 ? argv[6] : argv[4];
        if (strcmp(argv[1], "batch2") == 0) {
            uint32_t p1 = LIBMTP_Create_Folder(dev, argv[4], parent, storage);
            if (p1 == 0) { fprintf(stderr, "mkdir1 failed\n"); dump_errors(dev); return 3; }
            printf("CREATED1 %u %s\n", p1, argv[4]);
            parent = p1;
        }
        uint32_t newid = LIBMTP_Create_Folder(dev, base(dir), parent, storage);
        if (newid == 0) { fprintf(stderr, "mkdir failed\n"); dump_errors(dev); return 3; }
        printf("CREATED %u %s\n", newid, base(dir));

        DIR *d = opendir(dir);
        if (!d) { perror("opendir"); return 3; }
        struct dirent *ent;
        int ok = 0, fail = 0;
        while ((ent = readdir(d))) {
            if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
            char full[4096];
            snprintf(full, sizeof(full), "%s/%s", dir, ent->d_name);
            struct stat st;
            if (stat(full, &st) != 0 || !S_ISREG(st.st_mode)) continue;
            LIBMTP_file_t *md = LIBMTP_new_file_t();
            md->filename = strdup(ent->d_name);
            md->parent_id = newid;
            md->storage_id = storage;
            md->filesize = st.st_size;
            int ret = LIBMTP_Send_File_From_File(dev, full, md, NULL, NULL);
            if (ret != 0) {
                fprintf(stderr, "FAIL %s (%d)\n", ent->d_name, ret);
                dump_errors(dev);
                fail++;
            } else {
                printf("OK %s (%lld bytes)\n", ent->d_name, (long long)st.st_size);
                ok++;
            }
            LIBMTP_destroy_file_t(md);
        }
        closedir(d);
        printf("SUMMARY ok=%d fail=%d parent=%u\n", ok, fail, newid);
        return fail ? 4 : 0;
    }
    fprintf(stderr, "bad args\n");
    return 1;
}
