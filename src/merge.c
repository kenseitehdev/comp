#define _POSIX_C_SOURCE 200809L

#include "../include/merge.h"
#include "../include/file_utils.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Simple 3-way merge:
 *  - line-based, index-aligned (like a very small merge-file subset)
 *  - handles common cases correctly, including:
 *      * ours==theirs
 *      * ours==base => take theirs
 *      * theirs==base => take ours
 *      * both appended after base ended => take ours then theirs (no conflict)
 *  - otherwise emits conflict markers.
 *
 * Return:
 *   0 = clean merge
 *   1 = conflicts
 *  -1 = error
 */

static int streq(const char *a, const char *b)
{
    if (a == b) return 1;
    if (!a || !b) return 0;
    return strcmp(a, b) == 0;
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
        if (base) file_lines_free(base);
        if (ours) file_lines_free(ours);
        if (theirs) file_lines_free(theirs);
        return -1;
    }

    FILE *out = NULL;
    if (out_path && out_path[0] == '-' && out_path[1] == '\0') {
        out = stdout;
    } else {
        out = fopen(out_path, "w");
        if (!out) {
            perror(out_path);
            file_lines_free(base);
            file_lines_free(ours);
            file_lines_free(theirs);
            return -1;
        }
    }

    int conflicts = 0;

    int iB = 0, iO = 0, iT = 0;
    int nB = base->count;
    int nO = ours->count;
    int nT = theirs->count;

    int maxN = nB;
    if (nO > maxN) maxN = nO;
    if (nT > maxN) maxN = nT;

    for (int step = 0; step < maxN; step++) {
        const char *b = (iB < nB) ? base->lines[iB]   : NULL;
        const char *o = (iO < nO) ? ours->lines[iO]   : NULL;
        const char *t = (iT < nT) ? theirs->lines[iT] : NULL;

        /* All ended */
        if (!b && !o && !t) break;

        /*
         * Key special-case:
         * Base ended, but both ours and theirs still have lines.
         * This is almost always "both appended" — should not conflict.
         * Deterministic: ours first, then theirs.
         */
        if (!b && o && t) {
            fprintf(out, "%s\n", o);
            fprintf(out, "%s\n", t);
            iO++; iT++;
            continue;
        }

        /* If only one side has remaining content, take it */
        if (!b && o && !t) { fprintf(out, "%s\n", o); iO++; continue; }
        if (!b && !o && t) { fprintf(out, "%s\n", t); iT++; continue; }

        /* If ours==theirs (including both NULL) take it */
        if (streq(o, t)) {
            if (o) fprintf(out, "%s\n", o);
            iB += (b != NULL);
            iO += (o != NULL);
            iT += (t != NULL);
            continue;
        }

        /* If ours==base, take theirs */
        if (streq(o, b) && t) {
            fprintf(out, "%s\n", t);
            iB += (b != NULL);
            iO += (o != NULL);
            iT += (t != NULL);
            continue;
        }

        /* If theirs==base, take ours */
        if (streq(t, b) && o) {
            fprintf(out, "%s\n", o);
            iB += (b != NULL);
            iO += (o != NULL);
            iT += (t != NULL);
            continue;
        }

        /*
         * Remaining cases are conflicts in this simple aligned model.
         * Emit conflict markers.
         */
        conflicts = 1;
        fprintf(out, "<<<<<<< ours\n");
        if (o) fprintf(out, "%s\n", o);
        fprintf(out, "=======\n");
        if (t) fprintf(out, "%s\n", t);
        fprintf(out, ">>>>>>> theirs\n");

        iB += (b != NULL);
        iO += (o != NULL);
        iT += (t != NULL);
    }

    if (out != stdout) fclose(out);

    file_lines_free(base);
    file_lines_free(ours);
    file_lines_free(theirs);

    return conflicts ? 1 : 0;
}