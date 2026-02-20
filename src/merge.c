#define _POSIX_C_SOURCE 200809L

#include "../include/merge.h"
#include "../include/file_utils.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <errno.h>
#include <libgen.h>

/* --------------------------------------------------------------------------
 * Helpers
 * -------------------------------------------------------------------------- */

static int streq(const char *a, const char *b)
{
    if (a == b) return 1;
    if (!a || !b) return 0;
    return strcmp(a, b) == 0;
}

static int cmp_str(const void *a, const void *b)
{
    return strcmp(*(const char **)a, *(const char **)b);
}

static int mkdir_p(const char *path)
{
    char tmp[4096];
    snprintf(tmp, sizeof(tmp), "%s", path);
    size_t len = strlen(tmp);
    if (len > 0 && tmp[len - 1] == '/') tmp[len - 1] = '\0';
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return -1;
            *p = '/';
        }
    }
    if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return -1;
    return 0;
}

/* --------------------------------------------------------------------------
 * Core line-aligned 3-way merge (single file)
 * -------------------------------------------------------------------------- */

static int merge_into(const FileLines *base, const FileLines *ours,
                      const FileLines *theirs, FILE *out)
{
    int conflicts = 0;
    int iB = 0, iO = 0, iT = 0;
    int nB = base->count, nO = ours->count, nT = theirs->count;

    int maxN = nB;
    if (nO > maxN) maxN = nO;
    if (nT > maxN) maxN = nT;

    for (int step = 0; step < maxN; step++) {
        const char *b = (iB < nB) ? base->lines[iB]   : NULL;
        const char *o = (iO < nO) ? ours->lines[iO]   : NULL;
        const char *t = (iT < nT) ? theirs->lines[iT] : NULL;

        if (!b && !o && !t) break;

        /* Base ended, both sides still have lines (both appended) */
        if (!b && o && t) {
            fprintf(out, "%s\n", o);
            fprintf(out, "%s\n", t);
            iO++; iT++;
            continue;
        }

        if (!b && o && !t) { fprintf(out, "%s\n", o); iO++; continue; }
        if (!b && !o && t) { fprintf(out, "%s\n", t); iT++; continue; }

        if (streq(o, t)) {
            if (o) fprintf(out, "%s\n", o);
            iB += (b != NULL); iO += (o != NULL); iT += (t != NULL);
            continue;
        }

        if (streq(o, b) && t) {
            fprintf(out, "%s\n", t);
            iB += (b != NULL); iO += (o != NULL); iT += (t != NULL);
            continue;
        }

        if (streq(t, b) && o) {
            fprintf(out, "%s\n", o);
            iB += (b != NULL); iO += (o != NULL); iT += (t != NULL);
            continue;
        }

        conflicts = 1;
        fprintf(out, "<<<<<<< ours\n");
        if (o) fprintf(out, "%s\n", o);
        fprintf(out, "=======\n");
        if (t) fprintf(out, "%s\n", t);
        fprintf(out, ">>>>>>> theirs\n");

        iB += (b != NULL); iO += (o != NULL); iT += (t != NULL);
    }

    return conflicts;
}

int merge_three_way(const char *base_path,
                    const char *ours_path,
                    const char *theirs_path,
                    const char *out_path)
{
    FileLines *base   = file_lines_read(base_path);
    FileLines *ours   = file_lines_read(ours_path);
    FileLines *theirs = file_lines_read(theirs_path);

    if (!base || !ours || !theirs) {
        file_lines_free(base); file_lines_free(ours); file_lines_free(theirs);
        return -1;
    }

    FILE *out = (out_path[0] == '-' && out_path[1] == '\0')
                ? stdout : fopen(out_path, "w");
    if (!out) {
        perror(out_path);
        file_lines_free(base); file_lines_free(ours); file_lines_free(theirs);
        return -1;
    }

    int conflicts = merge_into(base, ours, theirs, out);

    if (out != stdout) fclose(out);
    file_lines_free(base); file_lines_free(ours); file_lines_free(theirs);
    return conflicts ? 1 : 0;
}

int merge_two_way(const char *ours_path,
                  const char *theirs_path,
                  const char *out_path)
{
    FileLines *empty  = file_lines_empty();
    FileLines *ours   = file_lines_read(ours_path);
    FileLines *theirs = file_lines_read(theirs_path);

    if (!empty || !ours || !theirs) {
        file_lines_free(empty); file_lines_free(ours); file_lines_free(theirs);
        return -1;
    }

    FILE *out = (out_path[0] == '-' && out_path[1] == '\0')
                ? stdout : fopen(out_path, "w");
    if (!out) {
        perror(out_path);
        file_lines_free(empty); file_lines_free(ours); file_lines_free(theirs);
        return -1;
    }

    int conflicts = merge_into(empty, ours, theirs, out);

    if (out != stdout) fclose(out);
    file_lines_free(empty); file_lines_free(ours); file_lines_free(theirs);
    return conflicts ? 1 : 0;
}

/* --------------------------------------------------------------------------
 * merge_trees
 *
 * Walks the union of all three trees. For each relative path:
 *
 *   only in ours       -> copy ours to out
 *   only in theirs     -> copy theirs to out
 *   only in base       -> file deleted on both sides, omit
 *   ours == theirs     -> copy (no conflict, pick either)
 *   ours == base       -> take theirs
 *   theirs == base     -> take ours
 *   all differ         -> 3-way merge, flag conflict
 *   new on both sides  -> 2-way merge (empty base)
 * -------------------------------------------------------------------------- */

/* Read file or return empty FileLines if path is NULL */
static FileLines *read_or_empty(const char *path)
{
    return path ? file_lines_read(path) : file_lines_empty();
}

/* True if file exists at path */
static int file_exists(const char *path)
{
    struct stat st;
    return (stat(path, &st) == 0 && S_ISREG(st.st_mode));
}

static int copy_file(const char *src, const char *dst)
{
    FILE *in  = fopen(src, "rb");
    FILE *out = fopen(dst, "wb");
    if (!in || !out) {
        if (in)  fclose(in);
        if (out) fclose(out);
        perror(src);
        return -1;
    }
    char buf[8192];
    size_t nr;
    int rc = 0;
    while ((nr = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, nr, out) != nr) { rc = -1; break; }
    }
    fclose(in);
    fclose(out);
    return rc;
}

int merge_trees(const char *base_dir,
                const char *ours_dir,
                const char *theirs_dir,
                const char *out_dir)
{
    DirEntries *db = dir_walk(base_dir);
    DirEntries *do_ = dir_walk(ours_dir);
    DirEntries *dt = dir_walk(theirs_dir);

    if (!db || !do_ || !dt) {
        dir_entries_free(db); dir_entries_free(do_); dir_entries_free(dt);
        return -1;
    }

    /* Build union of all relative paths (all three lists are sorted) */
    int total = db->count + do_->count + dt->count;
    char **all = malloc(total * sizeof(char *));
    int n = 0;

    for (int i = 0; i < db->count;  i++) all[n++] = db->paths[i];
    for (int i = 0; i < do_->count; i++) all[n++] = do_->paths[i];
    for (int i = 0; i < dt->count;  i++) all[n++] = dt->paths[i];

    /* Sort and deduplicate */
    qsort(all, n, sizeof(char *), cmp_str);

    int any_conflict = 0;
    int any_error    = 0;

    const char *prev = NULL;
    for (int i = 0; i < n; i++) {
        const char *rel = all[i];
        if (prev && strcmp(rel, prev) == 0) continue; /* deduplicate */
        prev = rel;

        char pb[4096], po[4096], pt[4096], pout[4096];
        snprintf(pb,   sizeof(pb),   "%s/%s", base_dir,   rel);
        snprintf(po,   sizeof(po),   "%s/%s", ours_dir,   rel);
        snprintf(pt,   sizeof(pt),   "%s/%s", theirs_dir, rel);
        snprintf(pout, sizeof(pout), "%s/%s", out_dir,    rel);

        int has_b = file_exists(pb);
        int has_o = file_exists(po);
        int has_t = file_exists(pt);

        /* Deleted on both sides vs base — omit */
        if (has_b && !has_o && !has_t) continue;

        /* Ensure output directory exists */
        {
            char pout_copy[4096];
            strncpy(pout_copy, pout, sizeof(pout_copy) - 1);
            char *dir = dirname(pout_copy);
            if (mkdir_p(dir) != 0) {
                fprintf(stderr, "merge: cannot create dir for %s\n", pout);
                any_error = 1; continue;
            }
        }

        /* Only in ours — copy */
        if (has_o && !has_t && !has_b) {
            if (copy_file(po, pout) != 0) any_error = 1;
            continue;
        }

        /* Only in theirs — copy */
        if (has_t && !has_o && !has_b) {
            if (copy_file(pt, pout) != 0) any_error = 1;
            continue;
        }

        /* Only in ours (deleted in theirs vs base) */
        if (has_o && !has_t) {
            if (copy_file(po, pout) != 0) any_error = 1;
            continue;
        }

        /* Only in theirs (deleted in ours vs base) */
        if (has_t && !has_o) {
            if (copy_file(pt, pout) != 0) any_error = 1;
            continue;
        }

        /* Both present — do the merge */
        FileLines *fb = read_or_empty(has_b ? pb : NULL);
        FileLines *fo = read_or_empty(has_o ? po : NULL);
        FileLines *ft = read_or_empty(has_t ? pt : NULL);

        if (!fb || !fo || !ft) {
            file_lines_free(fb); file_lines_free(fo); file_lines_free(ft);
            any_error = 1; continue;
        }

        FILE *out = fopen(pout, "w");
        if (!out) {
            perror(pout);
            file_lines_free(fb); file_lines_free(fo); file_lines_free(ft);
            any_error = 1; continue;
        }

        int rc = merge_into(fb, fo, ft, out);
        fclose(out);

        file_lines_free(fb); file_lines_free(fo); file_lines_free(ft);

        if (rc == 1) {
            fprintf(stderr, "merge: conflict in %s\n", rel);
            any_conflict = 1;
        } else if (rc == -1) {
            any_error = 1;
        }
    }

    free(all);
    dir_entries_free(db); dir_entries_free(do_); dir_entries_free(dt);

    if (any_error)    return -1;
    if (any_conflict) return 1;
    return 0;
}