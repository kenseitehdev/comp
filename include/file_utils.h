#ifndef FILE_UTILS_H
#define FILE_UTILS_H

/* Represents file content as an array of lines (without newlines). */
typedef struct {
    char **lines;
    int    count;
} FileLines;

/* Read a file into a FileLines struct. Returns NULL on error.
   Caller must free with file_lines_free(). */
FileLines *file_lines_read(const char *path);

/* Return an empty (zero-line) FileLines. Useful for diffing against /dev/null. */
FileLines *file_lines_empty(void);

/* Free a FileLines struct. */
void file_lines_free(FileLines *fl);

/* -------------------------------------------------------------------------
 * Directory walk
 * ------------------------------------------------------------------------- */

/* Sorted list of relative file paths under a directory. */
typedef struct {
    char **paths;   /* relative paths, e.g. "src/foo.c" */
    int    count;
} DirEntries;

/* Recursively collect all regular files under root, returning relative paths
   sorted lexicographically. Returns NULL on error.
   Caller must free with dir_entries_free(). */
DirEntries *dir_walk(const char *root);

/* Free a DirEntries struct. */
void dir_entries_free(DirEntries *de);

/* Return 1 if path is a directory, 0 if file, -1 on error. */
int path_is_dir(const char *path);

#endif /* FILE_UTILS_H */