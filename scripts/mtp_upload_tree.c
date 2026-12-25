/* mtp_upload_tree: recursively upload a local directory tree to Switch DBI MTP.
   usage: mtp_upload_tree <parent_path_substr> <new_folder_name> <local_dir>
   Indexes existing objects by ID range to avoid libmtp Get_Files_And_Folders cached-device bug. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>
#include <libmtp.h>

typedef struct { uint32_t id, parent, storage; int dir; char *name; } Node;
static Node *nodes = NULL;
static int nn = 0, cap = 0;

static void add_node(uint32_t id, uint32_t parent, uint32_t storage, int dir, const char *name) {
    if (nn == cap) { cap = cap ? cap * 2 : 8192; nodes = realloc(nodes, cap * sizeof(Node)); }
    nodes[nn].id = id; nodes[nn].parent = parent; nodes[nn].storage = storage;
    nodes[nn].dir = dir; nodes[nn].name = strdup(name); nn++;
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
static const char *base(const char *p) { const char *s = strrchr(p, '/'); return s ? s + 1 : p; }

static int ok = 0, fail = 0;
static void walk(LIBMTP_mtpdevice_t *dev, uint32_t parent, uint32_t storage, const char *local) {
    DIR *d = opendir(local);
    if (!d) { perror(local); fail++; return; }
    struct dirent *ent;
    while ((ent = readdir(d))) {
        if (!strcmp(ent->d_name, ".") || !strcmp(ent->d_name, "..")) continue;
        char full[4096]; snprintf(full, sizeof(full), "%s/%s", local, ent->d_name);
        struct stat st;
        if (stat(full, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            uint32_t sub = LIBMTP_Create_Folder(dev, ent->d_name, parent, storage);
            if (!sub) { fprintf(stderr, "MKDIR FAIL %s\n", full); dump_err(dev); fail++; }
            else { printf("MKDIR %u %s\n", sub, ent->d_name); walk(dev, sub, storage, full); }
        } else if (S_ISREG(st.st_mode)) {
            LIBMTP_file_t *md = LIBMTP_new_file_t();
            md->filename = strdup(ent->d_name);
            md->parent_id = parent; md->storage_id = storage; md->filesize = st.st_size;
            int ret = LIBMTP_Send_File_From_File(dev, full, md, NULL, NULL);
            if (ret != 0) { fprintf(stderr, "PUT FAIL %s (%d)\n", full, ret); dump_err(dev); fail++; }
            else { printf("OK %s (%lld)\n", ent->d_name, (long long)st.st_size); ok++; }
            LIBMTP_destroy_file_t(md);
        }
    }
    closedir(d);
}

int main(int argc, char **argv) {
    if (argc < 4) {
        fprintf(stderr, "usage: mtp_upload_tree <parent_path_substr> <new_folder_name> <local_dir>\n");
        return 1;
    }
    LIBMTP_Init();
    LIBMTP_mtpdevice_t *dev = LIBMTP_Get_First_Device();
    if (!dev) { fprintf(stderr, "no device\n"); return 2; }
    for (uint32_t id = 16777000; id <= 16790000; id++) {
        LIBMTP_file_t *f = LIBMTP_Get_Filemetadata(dev, id);
        if (f && f->filename && f->parent_id)
            add_node(f->item_id, f->parent_id, (uint32_t)f->storage_id,
                     f->filetype == LIBMTP_FILETYPE_FOLDER, f->filename);
        LIBMTP_destroy_file_t(f);
    }
    uint32_t parent = 0, storage = 65537;
    int exact = (argv[1][0] == '=');
    const char *want = exact ? argv[1] + 1 : argv[1];
    for (int i = 0; i < nn; i++) {
        if (!nodes[i].dir) continue;
        char path[4096]; build_path(nodes[i].id, path, sizeof(path));
        int hit = exact ? (strcmp(path, want) == 0) : (strstr(path, want) != NULL);
        if (hit) { parent = nodes[i].id; storage = nodes[i].storage;
            printf("PARENT %u %s\n", parent, path); break; }
    }
    if (!parent) { fprintf(stderr, "parent not found\n"); return 4; }
    uint32_t newid = LIBMTP_Create_Folder(dev, base(argv[2]), parent, storage);
    if (!newid) { fprintf(stderr, "mkdir failed\n"); dump_err(dev); return 5; }
    printf("CREATED %u %s\n", newid, base(argv[2]));
    walk(dev, newid, storage, argv[3]);
    printf("SUMMARY ok=%d fail=%d\n", ok, fail);
    return fail ? 7 : 0;
}
