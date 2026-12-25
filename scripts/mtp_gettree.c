/* mtp_gettree: index Switch DBI MTP objects by ID range, inspect/download by path substring.
   Avoids LIBMTP_Get_Files_And_Folders "cached device" bug on libmtp 1.1.23 + DBI. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <libmtp.h>

typedef struct { uint32_t id, parent, storage; uint64_t size; int dir; char *name; } Node;
static Node *nodes = NULL;
static int nn = 0, cap = 0;

static void add_node(uint32_t id, uint32_t parent, uint32_t storage, uint64_t size, int dir, const char *name) {
    if (nn == cap) { cap = cap ? cap * 2 : 8192; nodes = realloc(nodes, cap * sizeof(Node)); }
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
    while (e) { fprintf(stderr, "ERR %d: %s\n", e->errornumber, e->error_text); e = e->next; }
    LIBMTP_Clear_Errorstack(dev);
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage:\n  mtp_gettree list <path_substr>\n  mtp_gettree get <path_substr> <outdir>\n  mtp_gettree tree\n");
        return 1;
    }
    LIBMTP_Init();
    LIBMTP_mtpdevice_t *dev = LIBMTP_Get_First_Device();
    if (!dev) { fprintf(stderr, "no device\n"); return 2; }
    for (uint32_t id = 16777000; id <= 16790000; id++) {
        LIBMTP_file_t *f = LIBMTP_Get_Filemetadata(dev, id);
        if (f && f->filename && f->parent_id) {
            add_node(f->item_id, f->parent_id, (uint32_t)f->storage_id, f->filesize,
                     f->filetype == LIBMTP_FILETYPE_FOLDER, f->filename);
        }
        LIBMTP_destroy_file_t(f);
    }
    fprintf(stderr, "INDEXED %d\n", nn);
    const char *match = argc >= 3 ? argv[2] : "";
    if (strcmp(argv[1], "tree") == 0) match = "";
    int count = 0;
    for (int i = 0; i < nn; i++) {
        char path[4096];
        build_path(nodes[i].id, path, sizeof(path));
        if (!strstr(path, match)) continue;
        if (strcmp(argv[1], "list") == 0 || strcmp(argv[1], "tree") == 0) {
            printf("%u %s %llu %s\n", nodes[i].id, nodes[i].dir ? "DIR " : "FILE",
                   (unsigned long long)nodes[i].size, path);
            count++;
        } else if (strcmp(argv[1], "get") == 0 && argc >= 4) {
            if (nodes[i].dir) continue;
            const char *base = strrchr(path, '/'); base = base ? base + 1 : path;
            char out[4096];
            snprintf(out, sizeof(out), "%s/%s", argv[3], base);
            int ret = LIBMTP_Get_File_To_File(dev, nodes[i].id, out, NULL, NULL);
            if (ret != 0) { fprintf(stderr, "GET FAIL %s (%d)\n", path, ret); dump_err(dev); }
            else { printf("OK %llu %s -> %s\n", (unsigned long long)nodes[i].size, path, out); count++; }
        }
    }
    printf("DONE %d\n", count);
    return 0;
}
