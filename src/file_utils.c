#define _POSIX_C_SOURCE 200809L

#include "../include/file_utils.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define INITIAL_LINE_CAP 64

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

void file_lines_free(FileLines *fl)
{
    if (!fl) return;
    for (int i = 0; i < fl->count; i++) free(fl->lines[i]);
    free(fl->lines);
    free(fl);
}