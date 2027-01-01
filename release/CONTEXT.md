# release: what a release is made from

## What to read

| Job | Read |
| --- | --- |
| The version number | version |
| What changed in a version | notes/X.Y.Z.md, ../CHANGELOG.md |
| Package name, permissions, settings, menu text | package.args |
| Which SDK commit to build with | sdk.ref |
| Icon and its license | icon.png, ICON-LICENSE.md |

## Skip unless the job is about it

- Older files in notes/: only the newest matters for new work.

## Careful

- A new version needs version, ../CHANGELOG.md and notes/X.Y.Z.md together.
- Every permission in package.args is shown to the owner at install. Add none without need.
- Package sequence numbers only go up.
