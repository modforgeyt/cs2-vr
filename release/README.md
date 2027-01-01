What the next release holds. Actions, **Publish the release**, Run workflow makes it: tag, title,
description and all three files. Nothing else in this repository publishes anything.

- `files.txt`: the version, the build that made the mod's zip, the commit it was built from, and the
  SHA-256 of each file. If one is off, nothing is published. A line `kind joke` after the version makes it
  a version beside the others: a prerelease, never the latest, offered by no updater, its code on a branch of its own.
- `description.md`: the text of the release.
- The two server zips, exactly as they are published. One that did not change keeps its own number,
  and is still in every release, because the updaters look only at the newest.
  The mod's zip is taken from its build, which GitHub keeps for 30 days.
- `window-check.ps1`: tries the PC kit's window on GitHub's Windows machine, with its own PowerShell
  and Edge, against a pretend Steam and CS2. It runs with the check and is not published.

For the next version, change all of these in one pull request. It is checked there without publishing.
