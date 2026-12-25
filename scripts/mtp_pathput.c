#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>
#include <libmtp.h>

typedef struct { uint32_t id, parent; uint32_t storage; uint64_t size; int dir; char *name; } Node;
static Node *nodes = NULL;
static int nn = 0, cap = 0;

static void add_node(uint32_t id, uint32_t parent, uint32_t storage, uint64_t size, int dir, const char *name) {
    if (nn == cap) { cap = cap ? cap * 2 : 4096; nodes = realloc(nodes, cap * sizeof(Node)); }
    nodes[nn].id = id; nodes[nn].parent = parent; nodes[nn].storage = storage;
    nodes[nn].size = size; nodes[nn].dir = dir; nodes[nn].name = strdup(name);
    nn++;
}
static Node *find_node(uint32_t id) {
    for (int i = 0; i < nn; i++) if (nodes[i].id == id) return &nodes[i];
    return NULL;
}
static void build_path(uint32_t id, char *out, size_t cap_) {
    Node *n = find_node(id);
    if (!n) { snprintf(out, cap_, "?%u", id); return; }
    if (n->parent == 0 || n->parent == 0xFFFFFFFF || n->parent == id || !find_node(n->parent)) {
        snprintf(out, cap_, "%s", n->name); return;
    }
    char tmp[4096];
    build_path(n->parent, tmp, sizeof(tmp));
    snprintf(out, cap_, "%s/%s", tmp, n->name);
}
static void dump_err(LIBMTP_mtpdevice_t *dev) {
    LIBMTP_error_t *e = LIBMTP_Get_Errorstack(dev);
    while (e) { fprintf(stderr, "  [%d] %s\n", e->errornumber, e->error_text); e = e->next; }
    LIBMTP_Clear_Errorstack(dev);
}
static const char *base(const char *p) { const char *s = strrchr(p, '/'); return s ? s + 1 : p; }

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "usage:\n  mtp_pathput find <path_substr>\n  mtp_pathput del <path_substr>\n  mtp_pathput batch <parent_substr> <newdir> <local_dir>\n");
        return 1;
    }
    LIBMTP_Init();
    LIBMTP_mtpdevice_t *dev = LIBMTP_Get_First_Device();
    if (!dev) { fprintf(stderr, "no device\n"); return 2; }
    uint32_t lo = 16777000, hi = 16790000;
    for (uint32_t id = lo; id <= hi; id++) {
        LIBMTP_file_t *f = LIBMTP_Get_Filemetadata(dev, id);
        if (f && f->filename && f->parent_id) {
            add_node(f->item_id, f->parent_id, (uint32_t)f->storage_id, f->filesize,
                     f->filetype == LIBMTP_FILETYPE_FOLDER, f->filename);
        }
        LIBMTP_destroy_file_t(f);
    }
    fprintf(stderr, "INDEXED %d\n", nn);

    if (strcmp(argv[1], "find") == 0) {
        for (int i = 0; i < nn; i++) {
            char path[4096]; build_path(nodes[i].id, path, sizeof(path));
            if (strstr(path, argv[2])) printf("%u %s %s\n", nodes[i].id, nodes[i].dir ? "DIR " : "FILE", path);
        }
        return 0;
    }
    if (strcmp(argv[1], "del") == 0) {
        int cnt = 0;
        for (int pass = 0; pass < 2; pass++) {
            for (int i = 0; i < nn; i++) {
                char path[4096]; build_path(nodes[i].id, path, sizeof(path));
                if (!strstr(path, argv[2])) continue;
                if ((pass == 0) == (nodes[i].dir != 0)) continue;
                int ret = LIBMTP_Delete_Object(dev, nodes[i].id);
                printf("DEL %d %s %s\n", ret, path, ret == 0 ? "OK" : "FAIL");
                if (ret != 0) dump_err(dev);
                cnt++;
            }
        }
        return 0;
    }
    if (strcmp(argv[1], "batch") == 0 && argc >= 5) {
        uint32_t parent = 0;
        for (int i = 0; i < nn; i++) {
            if (!nodes[i].dir) continue;
            char path[4096]; build_path(nodes[i].id, path, sizeof(path));
            if (strstr(path, argv[2])) { parent = nodes[i].id; printf("PARENT %u %s\n", parent, path); break; }
        }
        if (!parent) { fprintf(stderr, "parent not found\n"); return 4; }
        uint32_t newid = LIBMTP_Create_Folder(dev, base(argv[3]), parent, 65537);
        if (newid == 0) { fprintf(stderr, "mkdir failed\n"); dump_err(dev); return 5; }
        printf("CREATED %u %s\n", newid, base(argv[3]));
        DIR *d = opendir(argv[4]);
        if (!d) { perror("opendir"); return 6; }
        struct dirent *ent; int ok = 0, fail = 0;
        while ((ent = readdir(d))) {
            if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
            char full[4096]; snprintf(full, sizeof(full), "%s/%s", argv[4], ent->d_name);
            struct stat st; if (stat(full, &st) != 0 || !S_ISREG(st.st_mode)) continue;
            LIBMTP_file_t *md = LIBMTP_new_file_t();
            md->filename = strdup(ent->d_name);
            md->parent_id = newid; md->storage_id = 65537; md->filesize = st.st_size;
            int ret = LIBMTP_Send_File_From_File(dev, full, md, NULL, NULL);
            if (ret != 0) { fprintf(stderr, "FAIL %s (%d)\n", ent->d_name, ret); dump_err(dev); fail++; }
            else { printf("OK %s (%lld)\n", ent->d_name, (long long)st.st_size); ok++; }
            LIBMTP_destroy_file_t(md);
        }
        closedir(d);
        printf("SUMMARY ok=%d fail=%d\n", ok, fail);
        return fail ? 7 : 0;
    }
    return 1;
}
