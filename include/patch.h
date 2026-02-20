#ifndef PATCH_H
#define PATCH_H

/* Apply a unified diff patch to a single file.
   Use "-" for patch_path to read patch from stdin.
   Use "-" for output_path to write to stdout.
   output_path == input_path means in-place (atomic via temp file).
   Returns 0 on success, -1 on failure. */
int patch_apply(const char *input_path,
                const char *patch_path,
                const char *output_path);

/* Apply a multi-file unified diff (as produced by comp diff <dir> <dir>)
   to the directory tree rooted at root.
   Use "-" for patch_path to read from stdin.
   Returns 0 on success, -1 if any file failed. */
int patch_apply_tree(const char *patch_path, const char *root);

#endif /* PATCH_H */