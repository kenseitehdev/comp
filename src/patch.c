#define _POSIX_C_SOURCE 200809L

#include "../include/patch.h"
#include "../include/file_utils.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <libgen.h>
#include <errno.h>

#define LINE_BUF 4096

/* --------------------------------------------------------------------------
 * Helpers
 * -------------------------------------------------------------------------- */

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

/*
 * Strip the leading "a/" or "b/" prefix that git/comp puts on paths.
 * Returns a pointer into the original string (no allocation).
 */
static const char *strip_ab(const char *label)
{
    if ((label[0] == 'a' || label[0] == 'b') && label[1] == '/')
        return label + 2;
    if (strcmp(label, "/dev/null") == 0)
        return NULL; /* file doesn't exist on this side */
    return label;
}

/* --------------------------------------------------------------------------
 * Single-file patch (shared logic)
 *
 * Applies hunks from pf (already positioned past the --- / +++ headers)
 * up to the next "diff --comp" or EOF.
 * Writes result to out.
 * Returns 0 on success, -1 on failure.
 * Sets *next_line if a lookahead line was consumed (caller must handle it).
 * -------------------------------------------------------------------------- */
static int apply_hunks(FileLines *src, FILE *pf, FILE *out,
                       char *lookahead, size_t la_size, int *has_lookahead)
{
    int src_pos = 0;
    char buf[LINE_BUF];
    int rc = 0;

    *has_lookahead = 0;

    while (1) {
        char *line;
        if (*has_lookahead) {
            line = lookahead;
            *has_lookahead = 0;
        } else {
            if (!fgets(buf, sizeof(buf), pf)) break;
            line = buf;
        }

        size_t len = strlen(line);
        if (len > 0 && line[len - 1] == '\n') line[--len] = '\0';

        /* Next file section — stop processing hunks */
        if (strncmp(line, "diff --comp", 11) == 0 ||
            strncmp(line, "diff --git",  10) == 0) {
            strncpy(lookahead, line, la_size - 1);
            lookahead[la_size - 1] = '\0';
            *has_lookahead = 1;
            break;
        }

        /* Skip --- / +++ headers between files (shouldn't appear mid-stream
           unless it's a new file header after we already processed ours) */
        if (strncmp(line, "---", 3) == 0 || strncmp(line, "+++", 3) == 0)
            continue;

        if (strncmp(line, "@@", 2) == 0) {
            int old_start, old_len, new_start, new_len;
            if (sscanf(line, "@@ -%d,%d +%d,%d @@",
                       &old_start, &old_len, &new_start, &new_len) != 4) {
                fprintf(stderr, "patch: malformed hunk header: %s\n", line);
                rc = -1; break;
            }
            int hunk_src = old_start - 1;
            /* Flush unchanged source lines before this hunk */
            while (src_pos < hunk_src) {
                if (src_pos >= src->count) {
                    fprintf(stderr, "patch: source shorter than expected\n");
                    rc = -1; break;
                }
                fprintf(out, "%s\n", src->lines[src_pos++]);
            }
            if (rc != 0) break;
            continue;
        }

        char       sigil = line[0];
        const char *text = line + 1;

        if (sigil == ' ') {
            if (src_pos >= src->count || strcmp(src->lines[src_pos], text) != 0) {
                fprintf(stderr, "patch: context mismatch at line %d\n", src_pos + 1);
                rc = -1; break;
            }
            fprintf(out, "%s\n", text);
            src_pos++;
        } else if (sigil == '-') {
            if (src_pos >= src->count || strcmp(src->lines[src_pos], text) != 0) {
                fprintf(stderr, "patch: delete mismatch at line %d\n", src_pos + 1);
                rc = -1; break;
            }
            src_pos++;
        } else if (sigil == '+') {
            fprintf(out, "%s\n", text);
        }
        /* Anything else (blank lines between hunks etc.) — ignore */
    }

    /* Flush remaining source lines */
    if (rc == 0) {
        while (src_pos < src->count)
            fprintf(out, "%s\n", src->lines[src_pos++]);
    }

    return rc;
}

/* --------------------------------------------------------------------------
 * patch_apply — single file (original API, preserved)
 * -------------------------------------------------------------------------- */

int patch_apply(const char *input_path,
                const char *patch_path,
                const char *output_path)
{
    FileLines *src = file_lines_read(input_path);
    if (!src) return -1;

    FILE *pf = (patch_path[0] == '-' && patch_path[1] == '\0')
               ? stdin : fopen(patch_path, "r");
    if (!pf) { perror(patch_path); file_lines_free(src); return -1; }

    int   in_place = 0;
    char  tmp_template[4096];
    int   tmp_fd = -1;

    FILE *out = NULL;
    if (output_path[0] == '-' && output_path[1] == '\0') {
        out = stdout;
    } else if (strcmp(output_path, input_path) == 0) {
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
            close(tmp_fd); unlink(tmp_template);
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

    char lookahead[LINE_BUF];
    int  has_la = 0;
    int  rc = apply_hunks(src, pf, out, lookahead, sizeof(lookahead), &has_la);

    if (pf  != stdin)  fclose(pf);
    if (out != stdout) fclose(out);

    if (in_place) {
        if (rc == 0) {
            if (rename(tmp_template, input_path) != 0) {
                perror("rename"); unlink(tmp_template); rc = -1;
            }
        } else {
            unlink(tmp_template);
        }
    }

    file_lines_free(src);
    return rc;
}

/* --------------------------------------------------------------------------
 * patch_apply_tree — apply a multi-file patch to a directory tree
 *
 * patch_path: path to patch file or "-" for stdin
 * root:       target directory (files are resolved relative to it)
 *
 * Returns 0 on success, -1 if any file failed.
 * -------------------------------------------------------------------------- */

int patch_apply_tree(const char *patch_path, const char *root)
{
    FILE *pf = (patch_path[0] == '-' && patch_path[1] == '\0')
               ? stdin : fopen(patch_path, "r");
    if (!pf) { perror(patch_path); return -1; }

    char buf[LINE_BUF];
    char lookahead[LINE_BUF];
    int  has_la   = 0;
    int  any_fail = 0;

    /* State for current file */
    char cur_src[4096] = {0};  /* resolved source path (or "" if /dev/null) */
    char cur_dst[4096] = {0};  /* resolved dest path */
    int  in_file = 0;          /* 1 once we've seen --- and +++ */
    int  is_new  = 0;          /* source is /dev/null */
    int  is_del  = 0;          /* dest is /dev/null */

    while (1) {
        char *line;
        if (has_la) {
            line = lookahead;
            has_la = 0;
        } else {
            if (!fgets(buf, sizeof(buf), pf)) break;
            buf[strcspn(buf, "\n")] = '\0';
            line = buf;
        }

        /* ---- "diff --comp a/x b/x" line ---- */
        if (strncmp(line, "diff --comp", 11) == 0 ||
            strncmp(line, "diff --git",  10) == 0) {
            in_file = 0;
            cur_src[0] = cur_dst[0] = '\0';
            is_new = is_del = 0;
            continue;
        }

        /* ---- "--- a/path" or "--- /dev/null" ---- */
        if (strncmp(line, "--- ", 4) == 0) {
            const char *rel = strip_ab(line + 4);
            if (!rel) {
                is_new = 1;
                cur_src[0] = '\0';
            } else {
                is_new = 0;
                snprintf(cur_src, sizeof(cur_src), "%s/%s", root, rel);
            }
            continue;
        }

        /* ---- "+++ b/path" or "+++ /dev/null" ---- */
        if (strncmp(line, "+++ ", 4) == 0) {
            const char *rel = strip_ab(line + 4);
            if (!rel) {
                is_del = 1;
                cur_dst[0] = '\0';
            } else {
                is_del = 0;
                snprintf(cur_dst, sizeof(cur_dst), "%s/%s", root, rel);
            }
            in_file = 1;
            continue;
        }

        /* ---- Hunk header — process this file ---- */
        if (strncmp(line, "@@", 2) == 0 && in_file) {
            in_file = 0; /* consume only once */

            /* Deletion: remove the file */
            if (is_del) {
                if (cur_src[0] && unlink(cur_src) != 0 && errno != ENOENT) {
                    perror(cur_src); any_fail = 1;
                }
                /* Skip the rest of this hunk block */
                /* Put the @@ line back as lookahead so apply_hunks drains it */
                strncpy(lookahead, line, sizeof(lookahead) - 1);
                has_la = 1;
                FileLines *empty = file_lines_empty();
                FILE *devnull = fopen("/dev/null", "w");
                if (empty && devnull) {
                    int dummy;
                    apply_hunks(empty, pf, devnull, lookahead, sizeof(lookahead), &dummy);
                    has_la = dummy;
                }
                if (devnull) fclose(devnull);
                file_lines_free(empty);
                continue;
            }

            /* Ensure destination directory exists */
            {
                char dst_copy[4096];
                strncpy(dst_copy, cur_dst, sizeof(dst_copy) - 1);
                char *dir = dirname(dst_copy);
                if (mkdir_p(dir) != 0) {
                    fprintf(stderr, "patch: cannot create directory for %s\n", cur_dst);
                    any_fail = 1;
                    continue;
                }
            }

            /* Read source (empty FileLines for new files) */
            FileLines *src = is_new ? file_lines_empty()
                                    : file_lines_read(cur_src[0] ? cur_src : cur_dst);
            if (!src) { any_fail = 1; continue; }

            /* Write to temp file then rename (atomic in-place) */
            char tmp[4096];
            snprintf(tmp, sizeof(tmp), "%s.comp_tmp_XXXXXX", cur_dst);
            int fd = mkstemp(tmp);
            if (fd < 0) { perror("mkstemp"); file_lines_free(src); any_fail = 1; continue; }
            FILE *out = fdopen(fd, "w");
            if (!out) { perror("fdopen"); close(fd); unlink(tmp); file_lines_free(src); any_fail = 1; continue; }

            /* Put the @@ line back so apply_hunks sees it */
            strncpy(lookahead, line, sizeof(lookahead) - 1);
            has_la = 1;

            int rc = apply_hunks(src, pf, out, lookahead, sizeof(lookahead), &has_la);
            fclose(out);
            file_lines_free(src);

            if (rc == 0) {
                if (rename(tmp, cur_dst) != 0) {
                    perror("rename"); unlink(tmp); any_fail = 1;
                }
            } else {
                unlink(tmp); any_fail = 1;
            }
        }
    }

    if (pf != stdin) fclose(pf);
    return any_fail ? -1 : 0;
}