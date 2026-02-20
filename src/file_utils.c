#define _POSIX_C_SOURCE 200809L

#include "../include/file_utils.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <dirent.h>
#include <errno.h>

#define INITIAL_LINE_CAP 64

/* --------------------------------------------------------------------------
 * FileLines
 * -------------------------------------------------------------------------- */

FileLines *file_lines_read(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) { perror(path); return NULL; }

    FileLines *fl = malloc(sizeof(FileLines));
    if (!fl) { fclose(f); return NULL; }

    int cap   = INITIAL_LINE_CAP;
    fl->lines = malloc(cap * sizeof(char *));
    fl->count = 0;

    char buf[4096];
    while (fgets(buf, sizeof(buf), f)) {
        size_t len = strlen(buf);
        if (len > 0 && buf[len - 1] == '\n') buf[--len] = '\0';

        if (fl->count == cap) {
            cap *= 2;
            fl->lines = realloc(fl->lines, cap * sizeof(char *));
        }
        fl->lines[fl->count++] = strdup(buf);
    }

    fclose(f);
    return fl;
}

FileLines *file_lines_empty(void)
{
    FileLines *fl = malloc(sizeof(FileLines));
    if (!fl) return NULL;
    fl->lines = NULL;
    fl->count = 0;
    return fl;
}

void file_lines_free(FileLines *fl)
{
    if (!fl) return;
    for (int i = 0; i < fl->count; i++) free(fl->lines[i]);
    free(fl->lines);
    free(fl);
}

/* --------------------------------------------------------------------------
 * path_is_dir
 * -------------------------------------------------------------------------- */

int path_is_dir(const char *path)
{
    struct stat st;
    if (stat(path, &st) != 0) return -1;
    return S_ISDIR(st.st_mode) ? 1 : 0;
}

/* --------------------------------------------------------------------------
 * dir_walk  — recursive, sorted
 * -------------------------------------------------------------------------- */

static int cmp_str(const void *a, const void *b)
{
    return strcmp(*(const char **)a, *(const char **)b);
}

static int walk_recursive(const char *root, const char *rel,
                           char ***out, int *count, int *cap)
{
    /* Build full path for this directory */
    char full[4096];
    if (rel[0] == '\0')
        snprintf(full, sizeof(full), "%s", root);
    else
        snprintf(full, sizeof(full), "%s/%s", root, rel);

    DIR *d = opendir(full);
    if (!d) { perror(full); return -1; }

    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0)
            continue;

        /* Relative path of this entry */
        char entry_rel[4096];
        if (rel[0] == '\0')
            snprintf(entry_rel, sizeof(entry_rel), "%s", ent->d_name);
        else
            snprintf(entry_rel, sizeof(entry_rel), "%s/%s", rel, ent->d_name);

        char entry_full[4096];
        snprintf(entry_full, sizeof(entry_full), "%s/%s", root, entry_rel);

        struct stat st;
        if (lstat(entry_full, &st) != 0) continue;

        if (S_ISDIR(st.st_mode)) {
            if (walk_recursive(root, entry_rel, out, count, cap) != 0) {
                closedir(d);
                return -1;
            }
        } else if (S_ISREG(st.st_mode)) {
            if (*count == *cap) {
                *cap *= 2;
                *out = realloc(*out, *cap * sizeof(char *));
            }
            (*out)[(*count)++] = strdup(entry_rel);
        }
        /* skip symlinks, devices, etc. */
    }

    closedir(d);
    return 0;
}

DirEntries *dir_walk(const char *root)
{
    DirEntries *de = malloc(sizeof(DirEntries));
    if (!de) return NULL;

    int cap  = 64;
    de->paths = malloc(cap * sizeof(char *));
    de->count = 0;

    if (walk_recursive(root, "", &de->paths, &de->count, &cap) != 0) {
        dir_entries_free(de);
        return NULL;
    }

    qsort(de->paths, de->count, sizeof(char *), cmp_str);
    return de;
}

void dir_entries_free(DirEntries *de)
{
    if (!de) return;
    for (int i = 0; i < de->count; i++) free(de->paths[i]);
    free(de->paths);
    free(de);
}