# patches/

Hook patches against the pinned Krita tree, applied in version-sort order with
`git am --3way` by `scripts/prepare-tree.sh` (the Nanquim pattern).

Rules:
- One theme per patch, as small as possible: a hook that calls into code in
  `studio-src/`, never the feature itself.
- Name them `NNNN-short-theme.patch` (`git format-patch` output).
- When `KRITA_REF` moves, re-run the build; a failed `git am` names the patch
  to refresh.

M0 needs no patches: the only change to Krita is the one-line gradle hook in
`hooks/10-gradle-apply-studio.sh`, kept as a script because it is an append.
