#define _POSIX_C_SOURCE 200809L

#include "../include/patch.h"
#include "../include/file_utils.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define LINE_BUF 4096

int patch_apply(const char *input_path,
                const char *patch_path,
                const char *output_path)
{
    FileLines *src = file_lines_read(input_path);
    if (!src) return -1;

    /* "-" means read patch from stdin */
    FILE *pf = (patch_path[0] == '-' && patch_path[1] == '\0')
               ? stdin : fopen(patch_path, "r");
    if (!pf) { perror(patch_path); file_lines_free(src); return -1; }

    int   in_place = 0;
    char  tmp_template[4096];
    int   tmp_fd = -1;

    /* "-" means write result to stdout */
    FILE *out = NULL;
    if (output_path[0] == '-' && output_path[1] == '\0') {
        out = stdout;
    } else if (strcmp(output_path, input_path) == 0) {
        /* in-place: write to temp then rename */
        in_place = 1;
        snprintf(tmp_template, sizeof(tmp_template), "%s.comp_tmp_XXXXXX", input_path);
        tmp_fd = mkstemp(tmp_template);
        if (tmp_fd < 0) {
            perror("mkstemp");
            if (pf != stdin) fclose(pf);
            file_lines_free(src);
            return -1;
        }
        out = fdopen(tmp_fd, "w");
        if (!out) {
            perror("fdopen");
            close(tmp_fd);
            unlink(tmp_template);
            if (pf != stdin) fclose(pf);
            file_lines_free(src);
            return -1;
        }
    } else {
        out = fopen(output_path, "w");
    }
    if (!out) {
        perror(output_path);
        if (pf != stdin) fclose(pf);
        file_lines_free(src);
        return -1;
    }

    int  src_pos = 0;
    char buf[LINE_BUF];
    int  rc = 0;

    while (fgets(buf, sizeof(buf), pf)) {
        size_t len = strlen(buf);
        if (len > 0 && buf[len - 1] == '\n') buf[--len] = '\0';

        if (strncmp(buf, "---", 3) == 0 || strncmp(buf, "+++", 3) == 0)
            continue;

        if (strncmp(buf, "@@", 2) == 0) {
            int old_start, old_len, new_start, new_len;
            if (sscanf(buf, "@@ -%d,%d +%d,%d @@",
                       &old_start, &old_len, &new_start, &new_len) != 4) {
                fprintf(stderr, "patch: malformed hunk header: %s\n", buf);
                rc = -1; break;
            }
            int hunk_src = old_start - 1;
            while (src_pos < hunk_src)
                fprintf(out, "%s\n", src->lines[src_pos++]);
            continue;
        }

        char       sigil = buf[0];
        const char *line = buf + 1;

        if (sigil == ' ') {
            if (src_pos >= src->count || strcmp(src->lines[src_pos], line) != 0) {
                fprintf(stderr, "patch: context mismatch at line %d\n", src_pos + 1);
                rc = -1; break;
            }
            fprintf(out, "%s\n", line);
            src_pos++;
        } else if (sigil == '-') {
            if (src_pos >= src->count || strcmp(src->lines[src_pos], line) != 0) {
                fprintf(stderr, "patch: delete mismatch at line %d\n", src_pos + 1);
                rc = -1; break;
            }
            src_pos++;
        } else if (sigil == '+') {
            fprintf(out, "%s\n", line);
        }
    }

    if (rc == 0)
        while (src_pos < src->count)
            fprintf(out, "%s\n", src->lines[src_pos++]);

    if (pf  != stdin)  fclose(pf);

    if (out != stdout) {
        fclose(out);
    }

    if (in_place && rc == 0) {
        if (rename(tmp_template, input_path) != 0) {
            perror("rename");
            unlink(tmp_template);
            rc = -1;
        }
    } else if (in_place) {
        unlink(tmp_template);
    }

    file_lines_free(src);
    return rc;
}