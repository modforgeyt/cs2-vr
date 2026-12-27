The updater, tried for real: the finished `cs2vr.exe`, built with `-DCS2VR_UPDATE_TEST=ON`,
against a pretend GitHub on the same PC. `run.py` makes a small installed mod in a folder,
starts the program, and then looks at every file: it has to be the old version whole or the
new one whole, with the player's own files as they were.

    python tests/update/run.py --old <cs2vr.exe 1.0.0> --new <cs2vr.exe 1.0.1> [--run wine64]

Nothing here reaches the real GitHub, and the test build is never put into a release.
