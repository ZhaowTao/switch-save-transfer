/* mtp_delpath: authoritative recursive tree walk via LIBMTP_Open_Raw_Device_Uncached,
   then delete objects whose full path contains the given substring (files first, then dirs). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libmtp.h>

typedef struct { uint32_t id, parent; int dir; char *name; } Node;
static Node *nodes = NULL;
static int nn = 0, cap = 0;
static void add(uint32_t id, uint32_t parent, int dir, const char *name) {
    if (nn == cap) { cap = cap ? cap * 2 : 8192; nodes = realloc(nodes, cap * sizeof(Node)); }
    nodes[nn].id = id; nodes[nn].parent = parent; nodes[nn].dir = dir;
    nodes[nn].name = strdup(name); nn++;
}
static Node *find(uint32_t id) {
    for (int i = 0; i < nn; i++) if (nodes[i].id == id) return &nodes[i];
    return NULL;
}
static void path_of(uint32_t id, char *out, size_t cap_) {
    Node *n = find(id);
    if (!n) { snprintf(out, cap_, "?%u", id); return; }
    if (n->parent == 0 || n->parent == 0xFFFFFFFF || n->parent == id || !find(n->parent)) {
        snprintf(out, cap_, "%s", n->name); return;
    }
    char tmp[4096]; path_of(n->parent, tmp, sizeof(tmp));
    snprintf(out, cap_, "%s/%s", tmp, n->name);
}
static void harvest(LIBMTP_mtpdevice_t *dev, uint32_t storage, uint32_t parent) {
    LIBMTP_file_t *f = LIBMTP_Get_Files_And_Folders(dev, storage, parent);
    for (LIBMTP_file_t *p = f; p; p = p->next) {
        if (!p->filename) continue;
        add(p->item_id, parent, p->filetype == LIBMTP_FILETYPE_FOLDER, p->filename);
        if (p->filetype == LIBMTP_FILETYPE_FOLDER) harvest(dev, storage, p->item_id);
    }
    LIBMTP_destroy_file_t(f);
}
int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: mtp_delpath <path_substr>\n"); return 1; }
    LIBMTP_Init();
    LIBMTP_raw_device_t *raw = NULL; int nraw = 0;
    LIBMTP_Detect_Raw_Devices(&raw, &nraw);
    if (!raw || nraw < 1) { fprintf(stderr, "no device\n"); return 2; }
    LIBMTP_mtpdevice_t *dev = LIBMTP_Open_Raw_Device_Uncached(&raw[0]);
    if (!dev) { fprintf(stderr, "open failed\n"); return 2; }
    LIBMTP_Get_Storage(dev, LIBMTP_STORAGE_SORTBY_NOTSORTED);
    uint32_t storage = dev->storage ? dev->storage->id : 65537;
    harvest(dev, storage, LIBMTP_FILES_AND_FOLDERS_ROOT);
    fprintf(stderr, "INDEXED %d\n", nn);
    int cnt = 0, fail = 0;
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < nn; i++) {
            if ((pass == 0) == (nodes[i].dir != 0)) continue;
            char path[4096]; path_of(nodes[i].id, path, sizeof(path));
            if (!strstr(path, argv[1])) continue;
            int ret = LIBMTP_Delete_Object(dev, nodes[i].id);
            printf("DEL %d %s %s\n", ret, ret == 0 ? "OK" : "FAIL", path);
            if (ret == 0) cnt++; else fail++;
        }
    }
    printf("DONE %d fail=%d\n", cnt, fail);
    return fail ? 3 : 0;
}
