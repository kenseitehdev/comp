#ifndef MERGE_H
#define MERGE_H

/* 3-way merge: base, ours, theirs -> output.
   Returns 0 if clean, 1 if conflicts, -1 on error.
   Use "-" for output to write to stdout. */
int merge_three_way(const char *base_path,
                    const char *ours_path,
                    const char *theirs_path,
                    const char *output_path);

/* 2-way merge: no common ancestor (empty base).
   Returns 0 if clean, 1 if conflicts, -1 on error.
   Use "-" for output to write to stdout. */
int merge_two_way(const char *ours_path,
                  const char *theirs_path,
                  const char *output_path);

/* 3-way merge of two directory trees against a common base.
   Writes results into out_dir (created if needed).
   Returns 0 if all clean, 1 if any conflicts, -1 on error.
   Conflict files are written with conflict markers in place. */
int merge_trees(const char *base_dir,
                const char *ours_dir,
                const char *theirs_dir,
                const char *out_dir);

#endif /* MERGE_H */